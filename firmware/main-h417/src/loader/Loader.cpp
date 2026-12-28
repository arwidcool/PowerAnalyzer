/*
 * Loader.cpp - the firmware update loader, USB 2.0 high speed (USBHS on PB8 / PB9). V3F only, run from RAM by start.S.
 *
 * Reset: controls held low, image record and both image CRCs checked, then one of
 *   - put a staged firmware in, or the old one back (Swap.h), with progress on the display (Lcd.h), then start it,
 *   - start the firmware at once (every normal reset, and power-up with the USB-B cable out),
 *   - power-up with the cable in: wait BOOT_WAIT_MS for the PC tool, then start the firmware,
 *   - stay: the firmware asked for an update, or it is missing or damaged.
 * Once USB has been on the firmware is always started through a reset: only a reset gives PB8 / PB9 back to the
 * programmer (RM 11 AFIO_PCFR1 SW_CFG), and the firmware finds the chip as after any reset.
 * Cable out: USB is never switched on, so the programmer works.
 *
 * 480 Mbit/s, and 12 Mbit/s on a full-speed port or hub: the chip settles that with the host (RM 25.2.1.2, MIS_ST
 * HS_MOD). Endpoint 0 is 64 B and the descriptors are the same at both. Link agreed on 480 but the PC gets no address
 * through in BOOT_LINK_MS: the loader reconnects at 12 only, and back.
 *
 * Endpoint 0 only (include/boot_map.h): one 256 B page or one erase per request. The status stage is the answer: held
 * off (NAK) while the flash works, STALL when it failed. No interrupts, no waits: poll() does one step and returns.
 * Sources: RM V1.7 ch. 25 (USBHS), 46 (flash), 3.3.5.6 (USB clock), 5 (CRC); WCH EVT USBHS/DEVICE/CH372Device,
 * IAP/USB_UART, FLASH/FLASH_Program; SDK ch32h417_flash.c, startup_ch32h417_v3f.S (70 MHz clock).
 */
#include <stddef.h>
#include <initializer_list>
#include <stdint.h>

#include "ch32h417.h"
#include "ch32h417_gpio.h"
#include "ch32h417_rcc.h"
#include "ch32h417_usb.h"

#include "boot_map.h"
#include "fw_state.h"
#include "pt.h"

#include "board_config.h"

namespace {

constexpr uint32_t kFlash = 0x08000000u;   /* erase and program address space; reads too (RM 46.2) */

volatile uint32_t *const s_req = (volatile uint32_t *)BOOT_REQ_ADDR;

/* ---------------------------------------------------------------- what happened, for the next start and the console */

/* Kept over a reset, above the stack: the firmware's code goes there later, only the loader's own restarts find it. */
struct Crumb {
    uint32_t magic;
    uint32_t at;      /* 0 ended in order, kAtWork, kAtScreen: stopped there by a trap or the watchdog */
    uint32_t times;   /* in a row; kNoScreen: the display is left alone */
    uint32_t pc;
};
constexpr uint32_t kCrumb = 0x4D555243u, kAtWork = 1u, kAtScreen = 2u, kNoScreen = 0x100u, kNoPll = 3u, kGiveUp = 6u;
volatile Crumb *const s_crumb = (volatile Crumb *)0x20103FF0u;   /* loader.ld: _stack_top */

/* USART7 on PB6 as the firmware's console: 921600 at 25 and at 70 MHz. Only ever waits for its own last byte. */
constexpr uint32_t kBaudSlow = 27u, kBaudFast = 76u;
bool s_talks;

void sent7(uint32_t flag)
{
    for (uint32_t n = 0; n < 1000u && !(USART7->STATR & flag); n++) {   /* fw-rules: allow(spin) one byte, 11 us */
        __asm volatile("");
    }
}

void talk(bool on)
{
    sent7(on ? 0u : USART_FLAG_TC);
    RCC->HB2PCENR |= RCC_HB2Periph_AFIO | RCC_HB2Periph_GPIOB;
    AFIO->GPIOB_AFLR = (AFIO->GPIOB_AFLR & ~(15u << 24)) | (on ? 14u << 24 : 0u);
    GPIOB->CFGLR     = (GPIOB->CFGLR & ~(15u << 24)) | (on ? 9u << 24 : 4u << 24);
    if (on) {
        RCC->HB1PCENR |= RCC_HB1Periph_USART7;
        USART7->BRR   = kBaudSlow;
        USART7->CTLR1 = USART_CTLR1_UE | USART_CTLR1_TE;
    } else {
        USART7->CTLR1 = 0;
        RCC->HB1PCENR &= ~RCC_HB1Periph_USART7;
    }
    s_talks = on;
}

void put7(char c)
{
    sent7(USART_FLAG_TXE);
    USART7->DATAR = (uint8_t)c;
}

/* "LDR S 00000000 ...": what, and four numbers.
 * S start: request, state (0 good, Swap.h Why) and image ok, tries and log, reset cause.  C the start before stopped: where, times, pc.
 * G swap begins: to old, whole, sectors, CRC of the swap sector.  E swap over: ok, to old, image ok, ms.
 * F a flash step failed: address, try and result (sector) or job and word (never ready), STATR, the word there or CTLR.
 * T trap: cause, pc, value, where. */
void say(char what, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    const uint32_t v[4] = {a, b, c, d};
    for (const char *p = "LDR "; *p; p++) {
        put7(*p);
    }
    put7(what);
    for (uint32_t x : v) {
        put7(' ');
        for (uint32_t i = 0; i < 8u; i++, x <<= 4) {
            const uint32_t n = x >> 28;
            put7((char)(n < 10u ? '0' + n : 'W' + n));
        }
    }
    put7('\r');
    put7('\n');
}

void feed() { IWDG->CTLR = 0xAAAAu; }

/* ---------------------------------------------------------------- flash */

enum Job : uint8_t { kIdle, kErase, kFill, kProgram };
Job      s_job;
uint32_t s_addr;   /* flash address of the job */
uint32_t s_word;   /* kFill: next word */

alignas(4) uint8_t s_page[BOOT_PAGE_BYTES];

bool dualFlash() { return (*(volatile uint32_t *)FLASH_CFGR0_BASE & (1u << 28)) != 0u; }   /* DBMODE, RM 46.4.11 */
uint32_t eraseBytes() { return dualFlash() ? 0x2000u : 0x1000u; }
static_assert(BOOT_SINGLE_END < BOOT_APP_END, "appEnd()");
uint32_t appEnd() { return dualFlash() ? BOOT_APP_END : BOOT_SINGLE_END; }


/* RM 46.5.2 and 46.5.5: each lock opens once per reset; a wrong sequence locks it until the next reset. */
void unlock()
{
    if (FLASH->CTLR & (1u << 7)) {
        FLASH->KEYR = 0x45670123u;
        FLASH->KEYR = 0xCDEF89ABu;
    }
    if (FLASH->CTLR & (1u << 15)) {
        FLASH->MODEKEYR = 0x45670123u;
        FLASH->MODEKEYR = 0xCDEF89ABu;
    }
}

void lock() { FLASH->CTLR |= 1u << 7 | 1u << 15; }   /* as after a reset */

constexpr uint32_t kPer = 1u << 1, kStrt = 1u << 6, kFtpg = 1u << 16, kPgStrt = 1u << 21;
constexpr uint32_t kBsy = 1u, kWrBsy = 1u << 1, kWrErr = 1u << 4, kEop = 1u << 5;

/* A step is over when it was not busy for kQuiet looks in a row. Not ready after kLooks, 0.1 to 1 s: a new start, no flash
 * read before it: a read in the middle of a page never comes back (unit, 12-26). */
constexpr uint32_t kQuiet = 16u, kWordQuiet = 3u, kLooks = 300000u;
uint32_t s_quiet, s_looks, s_stat, s_is;   /* s_stat, s_is: STATR and the first wrong word of the last step */

void fence() { __asm volatile("fence" ::: "memory"); }

void startErase(uint32_t addr)
{
    unlock();
    FLASH->STATR = kEop | kWrErr;
    FLASH->CTLR |= kPer;
    FLASH->ADDR = kFlash + addr;
    fence();
    FLASH->CTLR |= kStrt;
    fence();
    s_addr  = kFlash + addr;
    s_quiet = 0;
    s_job   = kErase;
}

void startWrite(uint32_t addr)
{
    unlock();
    FLASH->STATR = kEop | kWrErr;
    FLASH->CTLR |= kFtpg;
    fence();
    s_addr  = kFlash + addr;
    s_word  = 0;
    s_quiet = 0;
    s_job   = kFill;
}

/* One step. 0 = still working (or idle), 1 = done, -1 = failed. */
int flashPoll()
{
    if (s_job == kIdle) {
        return 0;
    }
    const uint32_t st = FLASH->STATR;
    if (++s_looks > kLooks) {
        say('F', s_addr, (uint32_t)s_job << 8 | s_word, st, FLASH->CTLR);
        sent7(USART_FLAG_TC);
        s_crumb->at = kAtWork;   /* counted: kGiveUp starts what there is */
        NVIC_SystemReset();
        return 0;
    }
    /* From the first word of a page until it is programmed BSY stays up: between the words only WRBSY counts, as in WCH's
     * driver. The loader waited for both and stood still after one word (unit 12-26, 26.1002). */
    const bool words = (s_job == kFill && s_word != 0u) || (s_job == kProgram && s_word == 0u);
    s_quiet          = st & (words ? kWrBsy : kBsy | kWrBsy) ? 0u : s_quiet + 1u;
    if (s_quiet < (words ? kWordQuiet : kQuiet)) {
        return 0;
    }
    s_quiet = s_looks = 0;
    if (s_job == kFill) {
        ((volatile uint32_t *)s_addr)[s_word] = ((const uint32_t *)s_page)[s_word];
        fence();
        if (++s_word == BOOT_PAGE_BYTES / 4u) {
            s_job = kProgram;
            s_word = 0;
        }
        return 0;
    }
    if (s_job == kProgram && s_word == 0) {   /* last word taken: program the page */
        s_word = 1;
        FLASH->CTLR |= kPgStrt;
        fence();
        return 0;
    }
    const bool prog = s_job == kProgram;
    FLASH->CTLR &= ~(kPer | kFtpg);
    fence();
    s_job  = kIdle;
    s_stat = st;
    if (st & kWrErr) {
        return -1;
    }
    (void)*(volatile uint32_t *)kFlash;   /* another line first: the one read last could still be the old one */
    for (uint32_t i = 0; prog && i < BOOT_PAGE_BYTES / 4u; i++) {   /* RM 46.5.6 step 10 */
        s_is = ((volatile uint32_t *)s_addr)[i];
        if (s_is != ((const uint32_t *)s_page)[i]) {
            return -1;
        }
    }
    return 1;
}

/* ---------------------------------------------------------------- image check */

uint32_t crc(uint32_t addr, uint32_t bytes)
{
    const volatile uint32_t *p = (const volatile uint32_t *)(kFlash + addr);
    CRC->CTLR = 1u;
    for (uint32_t n = bytes / 4u; n; n--) {
        CRC->DATAR = *p++;   /* the unit holds the bus until it is ready (RM 5.2) */
    }
    return CRC->DATAR;
}

bool recordOk()
{
    const volatile uint32_t *r = (const volatile uint32_t *)(kFlash + BOOT_REC_ADDR);
    return r[0] == BOOT_REC_MAGIC && r[BOOT_REC_WORDS - 1u] == crc(BOOT_REC_ADDR, 4u * (BOOT_REC_WORDS - 1u));
}

bool imageOk()
{
    const volatile uint32_t *r = (const volatile uint32_t *)(kFlash + BOOT_REC_ADDR);
    return recordOk() && r[1] <= BOOT_V5F_ADDR - BOOT_V3F_ADDR && r[3] <= appEnd() - BOOT_V5F_ADDR &&
           r[2] == crc(BOOT_V3F_ADDR, r[1]) && r[4] == crc(BOOT_V5F_ADDR, r[3]);
}

/* ---------------------------------------------------------------- pins */

void output0(GPIO_TypeDef *p, uint32_t pin)
{
    volatile uint32_t &cfg = pin < 8u ? p->CFGLR : p->CFGHR;
    p->BCR = 1u << pin;   /* level first: no glitch */
    cfg = (cfg & ~(0xFu << ((pin & 7u) * 4u))) | (0x1u << ((pin & 7u) * 4u));   /* push-pull output */
}

/* The same seven controls and levels as board/Pins.cpp: output LDO, relays, discharge, range and pump FETs off. */
void pinsSafe()
{
    RCC->HB1PCENR |= RCC_HB1Periph_PWR;
    PWR->CTLR = (PWR->CTLR & ~(uint32_t)(PWR_CTLR_VIO_SWCR | PWR_CTLR_VSEL_VIO18)) | PWR_CTLR_VIO_SWCR |
                CFG_VIO_VSEL;   /* board/Vio: I/O LDO off before any pin */
    RCC->HB2PCENR |= RCC_HB2Periph_GPIOA | RCC_HB2Periph_GPIOD | RCC_HB2Periph_GPIOE | RCC_HB2Periph_GPIOF;
    output0(GPIOA, 12);   /* MOS_CTR1 */
    output0(GPIOA, 10);   /* MOS_CTR2 */
    output0(GPIOE, 0);    /* CHRG_PWM */
    output0(GPIOF, 3);    /* EN_COS */
    output0(GPIOD, 9);    /* RELAY_CTRL */
    output0(GPIOA, 8);    /* RELAY_CTRL_FET */
    output0(GPIOD, 11);   /* RLY_FET */
}

void copy(uint8_t *d, const uint8_t *s, uint32_t n)
{
    while (n--) {
        *d++ = *s++;
    }
}

uint32_t s_msNow;   /* ms since msStart() */
#include "loader/Lcd.h"
#include "loader/Swap.h"

bool cableIn() { return (GPIOE->INDR & (1u << 2)) != 0u; }   /* USB_DET, floating input from reset */

void reset(uint32_t request)
{
    s_crumb->at = s_crumb->times = 0;   /* in order */
    s_req[0] = request;
    s_req[1] = ~request;
    __asm volatile("fence");
    NVIC_SystemReset();   /* takes effect a few cycles later: every caller does nothing more */
}

/* ---------------------------------------------------------------- USB */

const uint8_t kDevice[18] = {
    18, 1, 0x01, 0x02, 0, 0, 0, 64,   /* USB 2.01: Windows reads the BOS descriptor */
    CFG_USB_VID & 0xFFu, CFG_USB_VID >> 8, BOOT_USB_PID & 0xFFu, BOOT_USB_PID >> 8, 0x00, 0x01, 0, 1, 0, 1,
};
const uint8_t kQualifier[10] = {10, 6, 0x01, 0x02, 0, 0, 0, 64, 1, 0};
/* One vendor interface, no endpoints: endpoint 0 does everything. Self-powered, 0 mA from VBUS. */
const uint8_t kConfig[18] = {9, 2, 18, 0, 1, 1, 0, 0xC0, 0, 9, 4, 0, 0, 0, 0xFF, 0, 0, 0};
const uint8_t kLang[4]    = {4, 3, 0x09, 0x04};

constexpr uint16_t kMsSetBytes = 162;
const uint8_t kBos[33] = {
    5, 15, 33, 0, 1,
    28, 16, 5, 0,
    0xDF, 0x60, 0xDD, 0xD8, 0x89, 0x45, 0xC7, 0x4C, 0x9C, 0xD2, 0x65, 0x9D, 0x9E, 0x64, 0x8A, 0x9F,
    0x00, 0x00, 0x03, 0x06, kMsSetBytes, 0, BOOT_USB_MS_VENDOR, 0,
};

struct __attribute__((packed)) Product {
    uint8_t  len = sizeof(Product), type = 3;
    char16_t text[19] = {'P', 'o', 'w', 'e', 'r', 'A', 'n', 'a', 'l', 'y', 'z', 'e', 'r', ' ', 'l', 'o', 'a', 'd', 'e'};
    char16_t last = 'r';
};
const Product kProduct;

/* MS OS 2.0 set: WinUSB for the whole device, its own interface GUID (tools/usb_update.py). */
struct __attribute__((packed)) MsSet {
    uint16_t hLen = 10, hType = 0;
    uint32_t hWin = 0x06030000u;
    uint16_t hTotal = kMsSetBytes;
    uint16_t cLen = 20, cType = 3;
    char     cId[16] = {'W', 'I', 'N', 'U', 'S', 'B'};
    uint16_t pLen = 132, pType = 4, pData = 7, pName = 42;
    char16_t name[21] = u"DeviceInterfaceGUIDs";
    uint16_t pValue = 80;
    char16_t guid[40] = u"{B0260B3B-04A1-48AE-B911-2C41ABCFE3C2}\0";   /* a list: two terminators */
};
static_assert(sizeof(MsSet) == kMsSetBytes, "MS OS 2.0 set length");
const MsSet kMsSet;

struct Info {   /* BOOT_USB_INFO */
    uint32_t magic, proto, imageOk, eraseBytes, firstAddr, endAddr, pageBytes, resetFlags;
    char     version[24];   /* of the image in flash, empty when not ok */
    uint32_t loader, second;   /* version of the loader that runs, 1 = it is the second one */
};
static_assert(sizeof(Info) == 64, "one packet");

alignas(4) uint8_t s_ep0[64];
bool           s_valid, s_stay, s_usb;
bool           s_wasOn;    /* USB has been on: the debug port is off until a reset */
bool           s_full;     /* 12 Mbit/s only */
uint32_t       s_linkMs;   /* last time the PC had given an address, or USB went on or off */
const uint8_t *s_in;       /* IN data left */
uint16_t       s_inLen;
uint16_t       s_outLen;   /* OUT bytes still to come, into s_page */
uint8_t        s_newAddr;
uint8_t        s_tog;
uint8_t        s_code;     /* the vendor request in progress, 0 = a standard one */
uint16_t       s_value;
uint32_t       s_then;     /* the sector to erase after the update state */
uint32_t       s_second;   /* this is the second loader */
uint32_t       s_lastMs;   /* last request of the PC tool */
Info           s_info;

/* Every endpoint 0 write clears DONE in the same write as the new answer. */
void tx(uint32_t len, uint8_t answer)
{
    USBHSD->UEP0_TX_LEN  = (uint16_t)len;
    USBHSD->UEP0_TX_CTRL = (uint8_t)(s_tog | answer);
}

void sendNext()
{
    const uint16_t n = s_inLen > 64u ? 64u : s_inLen;
    copy(s_ep0, s_in, n);
    s_in += n;
    s_inLen = (uint16_t)(s_inLen - n);
    tx(n, USBHS_UEP_T_RES_ACK);
}

void ack()
{
    s_tog = USBHS_UEP_T_TOG_DATA1;
    tx(0, USBHS_UEP_T_RES_ACK);
}

void stall()
{
    USBHSD->UEP0_TX_CTRL = USBHS_UEP_T_TOG_DATA1 | USBHS_UEP_T_RES_STALL;
    USBHSD->UEP0_RX_CTRL = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_STALL;
}

bool inApp(uint32_t addr) { return addr >= BOOT_REC_ADDR && addr < appEnd(); }
bool writable(uint32_t addr) { return inApp(addr) || (dualFlash() && addr - BOOT_LDR2_ADDR < BOOT_SECTOR); }

void setup()
{
    USBHSD->UEP0_TX_CTRL = USBHS_UEP_T_RES_NAK;   /* first: an old STALL must not answer this request */
    const uint8_t  type = s_ep0[0], req = s_ep0[1];
    const uint16_t value = (uint16_t)(s_ep0[2] | (s_ep0[3] << 8)), index = (uint16_t)(s_ep0[4] | (s_ep0[5] << 8));
    const uint16_t len = (uint16_t)(s_ep0[6] | (s_ep0[7] << 8));
    /* Open again before the answer goes out, for page data, for a read the PC ends early and for its next SETUP: that can come 1 us
     * after the answer, and a write to UEP0_RX_CTRL then takes it away. A write stood still for that on 12-28 (loader 6, and 7 in 0.1 us) */
    USBHSD->UEP0_RX_CTRL = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_ACK;
    const uint8_t *d = nullptr;
    uint16_t       n = 0;
    bool           ok = false;

    s_inLen = s_outLen = 0;
    s_newAddr = 0;
    s_code = 0;
    s_value = value;

    if (s_job != kIdle) {                          /* a new request while the flash still works: refused */
    } else if (type == 0xC0u) {
        if (req == BOOT_USB_MS_VENDOR && index == 7u) {
            d = (const uint8_t *)&kMsSet;
            n = sizeof(kMsSet);
        } else if (req == BOOT_USB_INFO) {
            s_stay   = true;                       /* the PC tool is here: no automatic start */
            s_valid  = imageOk();
            for (uint32_t i = 0; i < sizeof(s_info); i++) {
                ((uint8_t *)&s_info)[i] = 0;
            }
            s_info.magic = BOOT_REC_MAGIC;
            s_info.proto = BOOT_USB_PROTO;
            s_info.imageOk = s_valid;
            s_info.eraseBytes = eraseBytes();
            s_info.firstAddr = BOOT_REC_ADDR;
            s_info.endAddr = appEnd();
            s_info.pageBytes = BOOT_PAGE_BYTES;
            s_info.resetFlags = RCC->RSTSCKR;
            s_info.loader = BOOT_LDR_VERSION;
            s_info.second = s_second;
            if (s_valid) {
                copy((uint8_t *)s_info.version, (const uint8_t *)(kFlash + BOOT_REC_ADDR + 4u * BOOT_REC_VER_WORD), 23);
            }
            d = (const uint8_t *)&s_info;
            n = sizeof(s_info);
        }
    } else if (type == 0x40u) {
        const uint32_t addr = (uint32_t)value * BOOT_PAGE_BYTES;
        s_code = req;
        if (req == BOOT_USB_ERASE) {
            ok = len == 0u && writable(addr) && (addr & (eraseBytes() - 1u)) == 0u;
        } else if (req == BOOT_USB_WRITE) {
            ok = len == BOOT_PAGE_BYTES && writable(addr);
        } else {
            ok = (req == BOOT_USB_START || req == BOOT_USB_TRY || (req == BOOT_USB_SHOW && value <= 100u)) && len == 0u;
        }
    } else if (type & 0x60u) {
        /* class requests: none */
    } else if (req == 6u) {                        /* GET_DESCRIPTOR */
        switch (value >> 8) {
        case 1: d = kDevice; n = sizeof(kDevice); break;
        case 2:                                    /* configuration, the same at both speeds */
        case 7:                                    /* other speed */
            copy(s_page, kConfig, sizeof(kConfig));
            s_page[1] = (uint8_t)(value >> 8);
            d = s_page;
            n = sizeof(kConfig);
            break;
        case 3:
            if ((value & 0xFFu) == 0u) {
                d = kLang;
                n = sizeof(kLang);
            } else if ((value & 0xFFu) == 1u) {
                d = (const uint8_t *)&kProduct;
                n = sizeof(kProduct);
            }
            break;
        case 6: d = kQualifier; n = sizeof(kQualifier); break;
        case 15: d = kBos; n = sizeof(kBos); break;
        default: break;
        }
    } else if (req == 0u || req == 8u || req == 10u) {   /* GET_STATUS, GET_CONFIGURATION, GET_INTERFACE */
        s_page[0] = req == 0u ? (type == 0x80u ? 1u : 0u) : (uint8_t)(req == 8u);   /* self-powered; configuration 1 */
        s_page[1] = 0;
        d = s_page;
        n = req == 0u ? 2u : 1u;
    } else if (req == 5u) {                        /* SET_ADDRESS: after the status stage */
        s_newAddr = (uint8_t)(value | 0x80u);
        ok = true;
    } else {                                       /* CLEAR_FEATURE, SET_CONFIGURATION, SET_INTERFACE: nothing to do */
        ok = req == 1u || (req == 9u && value <= 1u) || (req == 11u && value == 0u);
    }

    s_tog = USBHS_UEP_T_TOG_DATA1;
    if (d) {
        s_in = d;
        s_inLen = len < n ? len : n;
        sendNext();
    } else if (!ok) {
        stall();
    } else if (len) {                              /* page data first */
        s_outLen = len;
    } else {
        if (s_code == BOOT_USB_ERASE) {
            const uint32_t addr = (uint32_t)value * BOOT_PAGE_BYTES;   /* answered when flashPoll() is done */
            const bool     old  = inApp(addr) && dualFlash() && head().magic == FwState::kMagic;
            s_then              = old ? addr : 0u;   /* a staged or kept firmware ends here: its state goes first */
            startErase(old ? BOOT_STATE_ADDR : addr);
        } else {
            if (s_code == BOOT_USB_SHOW) {
                Lcd::s_pct = (uint8_t)value;
            }
            ack();
        }
    }
}

void out()
{
    if (!s_outLen) {                               /* status stage of an IN request */
        USBHSD->UEP0_RX_CTRL = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_ACK;   /* as the EVT leaves it between requests */
        return;
    }
    const uint8_t ctrl = USBHSD->UEP0_RX_CTRL;
    if (!(ctrl & USBHS_UEP_R_TOG_MATCH)) {         /* the PC repeated a packet we have */
        USBHSD->UEP0_RX_CTRL = (uint8_t)(ctrl & (USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_MASK));
        return;
    }
    uint16_t n = USBHSD->UEP0_RX_LEN;
    n = n > s_outLen ? s_outLen : n;
    copy(s_page + (BOOT_PAGE_BYTES - s_outLen), s_ep0, n);
    s_outLen = (uint16_t)(s_outLen - n);
    if (s_outLen) {
        USBHSD->UEP0_RX_CTRL = (uint8_t)(((ctrl ^ USBHS_UEP_R_TOG_DATA1) & USBHS_UEP_R_TOG_DATA1) | USBHS_UEP_R_RES_ACK);
    } else {
        USBHSD->UEP0_RX_CTRL = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_ACK;   /* a repeat of the last packet is taken and dropped */
        startWrite((uint32_t)s_value * BOOT_PAGE_BYTES);
    }
}

void sent()
{
    if (s_code == BOOT_USB_START) {
        reset(BOOT_REQ_START);
        return;
    }
    if (s_code == BOOT_USB_TRY) {
        reset(BOOT_REQ_LDR2_STAY);
        return;
    }
    if (s_newAddr) {
        USBHSD->DEV_AD = s_newAddr & 0x7Fu;
        s_newAddr = 0;
    }
    if (s_inLen && !(USBHSD->UEP0_RX_CTRL & USBHS_UEP_R_DONE)) {
        s_tog ^= USBHS_UEP_T_TOG_DATA1;
        sendNext();
    } else {                                       /* all sent, or the PC ended the read: what waits in s_ep0 stays */
        USBHSD->UEP0_TX_CTRL = USBHS_UEP_T_RES_NAK;   /* clears DONE. UEP0_RX_CTRL is not written here: it is open since setup() */
    }
}

void endpoint0()   /* EVT USBHS_Device_Endp_Init, endpoint 0 alone */
{
    USBHSD->UEP_TX_EN    = USBHS_UEP0_T_EN;
    USBHSD->UEP_RX_EN    = USBHS_UEP0_R_EN;
    USBHSD->UEP0_MAX_LEN = 64u;
    USBHSD->UEP0_DMA     = (uint32_t)(uintptr_t)s_ep0;
    USBHSD->UEP0_TX_LEN  = 0;
    USBHSD->UEP0_TX_CTRL = USBHS_UEP_T_RES_NAK;
    USBHSD->UEP0_RX_CTRL = USBHS_UEP_R_RES_ACK;
    s_inLen = s_outLen = 0;
    s_newAddr = 0;
    s_code = 0;
}

void usbOn()
{
    /* Debug port off PB8 / PB9 (EVT Hardware(): GPIO_Remap_SWJ_Disable). SW_CFG 100; only a reset brings it back. */
    RCC->HB2PCENR |= RCC_HB2Periph_AFIO | RCC_HB2Periph_GPIOB;
    AFIO->PCFR1 = (AFIO->PCFR1 & ~(7u << 24)) | (4u << 24);

    RCC->CFGR0   |= RCC_UTMION;
    RCC->HBPCENR |= RCC_HBPeriph_USBHS;
    USBHSD->CONTROL = USBHS_UD_RST_LINK | USBHS_UD_PHY_SUSPENDM;   /* EVT USBHS_Device_Init */
    USBHSD->INT_EN  = USBHS_UDIE_BUS_RST | USBHS_UDIE_SUSPEND | USBHS_UDIE_TRANSFER | USBHS_UDIE_LINK_RDY;   /* flags only: polled */
    endpoint0();
    USBHSD->BASE_MODE = s_full ? USBHS_UD_SPEED_FULL : USBHS_UD_SPEED_HIGH;
    USBHSD->CONTROL   = USBHS_UD_DEV_EN | USBHS_UD_DMA_EN | USBHS_UD_PHY_SUSPENDM;
    s_usb = s_wasOn = true;
}

void usbOff()
{
    USBHSD->CONTROL = USBHS_UD_CLR_ALL | USBHS_UD_RST_SIE | USBHS_UD_RST_LINK;   /* as after reset: off the bus */
    USBHSD->DEV_AD  = 0;
    s_usb = false;
}

void usbPoll()
{
    const uint8_t rx = USBHSD->UEP0_RX_CTRL, fg = USBHSD->INT_FG;
    if (fg & USBHS_UDIF_BUS_RST) {
        USBHSD->DEV_AD = 0;
        endpoint0();
        USBHSD->INT_FG = USBHS_UDIF_BUS_RST;
    } else if (USBHSD->UEP0_TX_CTRL & USBHS_UEP_T_DONE) {   /* each side's own DONE. INT_ST names the last one only: with both done,
                                                              * out() ran again and again, over the next SETUP */
        sent();
    } else if (rx & USBHS_UEP_R_DONE) {
        if (rx & USBHS_UEP_R_SETUP_IS) {
            setup();
        } else {
            out();
        }
    } else if (fg) {
        USBHSD->INT_FG = fg;
    }
    const int r = flashPoll();
    if (r > 0 && s_then) {
        startErase(s_then);
        s_then = 0;
    } else if (r > 0 && s_code) {
        ack();
    } else if (r < 0 && s_code) {
        stall();
    }
}

/* ---------------------------------------------------------------- clock */

/* One step per pass: V3F and bus 70 MHz from HSI (the SDK startup's own setting), flash clock HCLK / 2 = 35 MHz (RM
 * 46.4.1: at most /1 to 60 MHz, /2 to 120), and the USB PLL 480 MHz from the 25 MHz crystal. True when all run. */
bool clockFast() { return (RCC->CFGR0 & 3u) == 2u; }

bool clockReady()
{
    const uint32_t ctlr = RCC->CTLR;
    if (!(ctlr & (1u << 24))) {                    /* PLLON */
        FLASH->ACTLR = (FLASH->ACTLR & ~3u) | 1u;
        RCC->PLLCFGR = 0x40Eu;
        RCC->CTLR    = ctlr | (1u << 24) | (1u << 16);   /* PLL and crystal */
        return false;
    }
    if (!clockFast()) {
        if (ctlr & (1u << 25)) {                         /* PLLRDY */
            RCC->PLLCFGR |= 1u << 31;
            sent7(USART_FLAG_TC);
            RCC->CFGR0    = (RCC->CFGR0 & ~3u) | 2u;     /* SYSCLK = PLL */
            USART7->BRR   = kBaudFast;
        }
        return false;
    }
    if (!(ctlr & RCC_USBHS_PLLON)) {
        if (ctlr & (1u << 17)) {                         /* HSERDY */
            RCC->PLLCFGR2 &= ~(0x1F00u | 0x000Fu);       /* HSE, 25 MHz, no divider (RM RCC_PLLCFGR2) */
            RCC->CTLR      = ctlr | RCC_USBHS_PLLON;
        }
        return false;
    }
    return (ctlr & RCC_USBHS_PLLRDY) != 0u;
}

uint32_t s_msLast;

void msStart()
{
    SysTick0->CMP  = 0xFFFFFFFFu;
    SysTick0->CTLR = 0xDu;   /* up, reload, HCLK (RM 4.6.1.1): wraps every 61 s */
    s_msLast       = SysTick0->CNT;
}

void msPoll()
{
    feed();
    while (SysTick0->CNT - s_msLast >= 70000u) {   /* all that passed: a check of the whole flash takes some 60 */
        s_msLast += 70000u;
        s_msNow++;
    }
}

void logNow(uint8_t e)
{
    s_n = e;
    for (s_lgPt.pc = 0; !addLog();) {   /* one page, 3 ms */
        (void)clockFast();
    }
}

/* RM 7.2.1. LSI 25 to 60 kHz (DS Table 3-14): 10 to 25 s. The firmware's own watchdog takes over at its start. */
__attribute__((always_inline)) inline void watchdogOn(uint32_t reload = 2500u)
{
    IWDG->CTLR = 0x5555u;
    IWDG->PSCR = 6u;      /* LSI / 256 */
    IWDG->RLDR = reload;
    IWDG->CTLR = 0xAAAAu;
    IWDG->CTLR = 0xCCCCu;
}

/* From here on nothing may stop the loader for good: a trap and the watchdog, 1.3 to 3.2 s, both end in another start. */
void begins(uint32_t at)
{
    s_crumb->at = at;
    watchdogOn(312u);
}

/* What the update state asks for before anything starts. True: the start is a trial. */
bool update(uint32_t req)
{
    const uint32_t       why = stateWhy();
    const FwState::Log   l   = dualFlash() ? log() : FwState::Log{0u, 0u, 0u};
    const bool           img = imageOk();
    say('S', req, why << 4 | img, l.tries << 24 | l.bits, RCC->RSTSCKR);
    if (why != 0u) {
        if (why == kOther) {
            logNow(FwState::kDrop);
        }
        return false;
    }
    const bool back = l.back(), done = l.has(FwState::kDone);
    if (img && (back ? l.has(FwState::kBackDone) : l.has(FwState::kGood))) {
        return false;
    }
    if (!back && done) {
        if (img && l.tries < FwState::kTries && l.free != 0u) {
            return true;
        }
        logNow(FwState::kBackNoStart);
    }
    s_toOld = back ? !l.has(FwState::kBackDone) : done;   /* back, done, and still no good image: the other one, if it is whole */
    if (back && !whole(s_toOld) && whole(!s_toOld)) {
        s_toOld = !s_toOld;   /* the way back is gone, the new one is whole: better than nothing */
    }
    bool in = true;   /* it is in already, only its log entry is missing: no screen, no restart */
    for (uint32_t k = 0; k < sectors() && in; k++) {
        in = crcSector(fwAt(k)) == crcOf(s_toOld, k);
    }
    if (in) {
        const FwState::Entry e = s_toOld ? FwState::kBackDone : FwState::kDone;
        if (!l.has(e)) {
            logNow(e);
        }
        return !s_toOld && !back && l.free != 0u;   /* no room to count the starts: no trial */
    }
    const bool screen = !(s_crumb->times & kNoScreen);
    begins(screen ? kAtScreen : kAtWork);
    if (screen) {
        Lcd::show(s_toOld ? Lcd::kRestoring : Lcd::kUpdating, Lcd::kKeepOn, true);
    }
    msStart();
    while (!clockFast() && (s_crumb->times & 0xFFu) < kNoPll) {   /* three starts lost: on the reset clock, slower */
        (void)clockReady();
    }
    const auto look = [] {
        msPoll();
        Lcd::poll();
    };
    while (screen && Lcd::s_line < 2u) {   /* 0.3 s: the screen is on first, or a fifth of the swap is over by then */
        look();
    }
    for (s_swPt.pc = 0; !swapFirmware();) {   /* Swap.h draws, between two pages */
        msPoll();
    }
    while (screen && Lcd::s_shown != Lcd::s_pct) {   /* the last percent: it stays there until the firmware draws */
        look();
    }
    say('E', s_ok, s_toOld, imageOk(), s_msNow);
    if (s_ok) {
        reset(BOOT_REQ_START);
        for (;;) {   /* the reset takes a few cycles */
            msPoll();
        }
    }
    return false;
}

}  // namespace

extern "C" __attribute__((aligned(4))) void loaderTrap()   /* any exception: say where, start over */
{
    uint32_t cause, pc, val;
    __asm volatile("csrr %0, mcause\n csrr %1, mepc\n csrr %2, mtval" : "=r"(cause), "=r"(pc), "=r"(val));
    s_crumb->pc = pc;
    if (s_talks) {
        say('T', cause, pc, val, s_crumb->at);
        sent7(USART_FLAG_TC);
    }
    NVIC_SystemReset();
}

/* Runs from flash before anything is in RAM: no data, no other function. The second loader's head, or 0 for this one. */
extern "C" __attribute__((section(".start.pick"), noinline)) const uint32_t *loaderPick()
{
    const volatile uint32_t *const h   = (const volatile uint32_t *)(0x08000000u + BOOT_LDR2_ADDR);
    const volatile uint32_t *const req = (const volatile uint32_t *)BOOT_REQ_ADDR;
    if ((*(volatile uint32_t *)FLASH_CFGR0_BASE & (1u << 28)) == 0u || h[1] != BOOT_LDR_MAGIC || h[2] > BOOT_LDR2_CODE) {
        return nullptr;
    }
    RCC->HBPCENR |= RCC_HBPeriph_CRC;
    CRC->CTLR = 1u;
    for (uint32_t i = 1; i < 64u + h[2] / 4u; i++) {
        CRC->DATAR = h[i];
    }
    const uint32_t c = CRC->DATAR;
    RCC->HBPCENR &= ~RCC_HBPeriph_CRC;
    if (c != h[0]) {
        return nullptr;
    }
    if (req[0] == ~req[1] && (req[0] == BOOT_REQ_LDR2 || req[0] == BOOT_REQ_LDR2_STAY)) {
        watchdogOn();   /* here, not in the code on trial */
        return (const uint32_t *)h;
    }
    const volatile uint32_t *const ok = (const volatile uint32_t *)(0x08000000u + BOOT_LDR2_OK_ADDR);
    return ok[0] == c && ok[63] == c && h[5] > BOOT_LDR_VERSION ? (const uint32_t *)h : nullptr;
}

extern "C" void loaderMain(const uint32_t *second)
{
    __asm volatile("csrw mtvec, %0" ::"r"((uint32_t)&loaderTrap));
    pinsSafe();
    RCC->HBPCENR |= RCC_HBPeriph_CRC;
    talk(true);

    if (s_crumb->magic != kCrumb) {
        s_crumb->magic = kCrumb;
        s_crumb->at = s_crumb->times = s_crumb->pc = 0;
    }
    if (s_crumb->at != 0u) {   /* the start before this one ended in a trap or by the watchdog */
        s_crumb->times = (s_crumb->times + 1u) | (s_crumb->at == kAtScreen ? kNoScreen : 0u);
        say('C', s_crumb->at, s_crumb->times, s_crumb->pc, RCC->RSTSCKR);
        s_crumb->at = 0;
    }
    const bool gaveUp = (s_crumb->times & 0xFFu) >= kGiveUp;   /* start what there is, or rest and try again later */

    const uint32_t req   = s_req[0] == ~s_req[1] ? s_req[0] : 0u;
    const bool     trial = req == BOOT_REQ_LDR2 || req == BOOT_REQ_LDR2_STAY, asked = req == BOOT_REQ_UPDATE || req == BOOT_REQ_LDR2_STAY;
    s_second = second != nullptr;
    s_req[0] = s_req[1] = 0;
    s_req[2] = BOOT_NOTE_MAGIC | BOOT_LDR_VERSION << 4 | (s_second && trial ? 2u : 0u) | s_second;
    s_req[3] = ~s_req[2];

    const bool first = !asked && !gaveUp && update(req);   /* a firmware on trial */
    s_valid = imageOk();
    s_stay  = asked || !s_valid;
    const bool wait = req != BOOT_REQ_START && (RCC->RSTSCKR & RCC_PORRSTF) && cableIn();   /* USB-B only: USB-C power is another net */
    if (!s_stay && !wait) {
        if (first) {
            logNow(FwState::kTry);
        }
        if (first || s_crumb->at != 0u) {
            watchdogOn();   /* running already after a swap that failed: the firmware gets its full time */
        }
        if (!(FLASH->CTLR & 1u << 7)) {
            lock();   /* a log entry was written */
        }
        s_crumb->at = s_crumb->times = 0;
        talk(false);
        RCC->HBPCENR &= ~RCC_HBPeriph_CRC;
        ((void (*)())BOOT_V3F_ADDR)();
    }
    const bool screen = s_stay && !(s_crumb->times & kNoScreen);
    begins(screen ? kAtScreen : kAtWork);
    if (screen) {
        Lcd::show(s_valid ? Lcd::kUpdating : Lcd::kNo, s_valid ? Lcd::kKeepOn : Lcd::kConnect, s_valid);
    }

    msStart();
    for (;;) {
        msPoll();
        const uint32_t ms = s_msNow;
        const bool     clocks = clockReady();
        if (clockFast() && s_job == kIdle) {   /* as in Swap.h: never beside a flash step */
            Lcd::poll();
        }
        if (s_job == kIdle && !cableIn()) {
            if (s_wasOn) {
                reset(0);                          /* cable out: the debug port back, then decide again */
            }
        } else if (!s_usb) {
            /* USB takes the programmer's pins until the next reset: after BOOT_FREE_MS without it, unless a PC tool was announced */
            if (ms - s_linkMs >= (s_wasOn ? BOOT_DETACH_MS : asked || !s_stay ? 0u : BOOT_FREE_MS) && clocks) {
                usbOn();
                s_linkMs = ms;
            }
        } else {
            const bool said = (USBHSD->INT_FG & USBHS_UDIF_TRANSFER) != 0u;
            usbPoll();
            if (said && s_stay) {
                s_lastMs = ms;
            }
            if (USBHSD->DEV_AD) {
                s_linkMs = ms;
            } else if (s_job == kIdle && ms - s_linkMs >= BOOT_LINK_MS) {
                if (s_full && !s_valid) {
                    reset(0);                      /* no PC at either speed: the pins back, everything tried again */
                }
                s_full = !s_full;
                usbOff();
                s_linkMs = ms;
            }
        }
        if (!s_valid && !s_usb && ms >= BOOT_AGAIN_MS) {
            reset(0);                              /* never a dead end: the staged or the old firmware is tried again */
        }
        if (s_valid && s_job == kIdle && ms - s_lastMs >= (!s_stay ? BOOT_WAIT_MS : s_lastMs != 0u ? BOOT_IDLE_MS : BOOT_ALONE_MS)) {
            reset(BOOT_REQ_START);
        }
    }
}
