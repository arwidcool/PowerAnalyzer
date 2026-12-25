/*
 * Loader.cpp - the firmware update loader, USB 2.0 high speed (USBHS on PB8 / PB9). V3F only, run from RAM by start.S.
 *
 * Reset: controls held low, image record and both image CRCs checked, then one of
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
#include <stdint.h>

#include "ch32h417.h"
#include "ch32h417_gpio.h"
#include "ch32h417_rcc.h"
#include "ch32h417_usb.h"

#include "boot_map.h"

#include "board_config.h"

namespace {

constexpr uint32_t kFlash = 0x08000000u;   /* erase and program address space; reads too (RM 46.2) */

volatile uint32_t *const s_req = (volatile uint32_t *)BOOT_REQ_ADDR;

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

constexpr uint32_t kPer = 1u << 1, kStrt = 1u << 6, kFtpg = 1u << 16, kPgStrt = 1u << 21;
constexpr uint32_t kBsy = 1u, kWrBsy = 1u << 1, kWrErr = 1u << 4, kEop = 1u << 5;

void startErase(uint32_t addr)
{
    unlock();
    FLASH->STATR = kEop | kWrErr;
    FLASH->CTLR |= kPer;
    FLASH->ADDR = kFlash + addr;
    FLASH->CTLR |= kStrt;
    s_job = kErase;
}

void startWrite(uint32_t addr)
{
    unlock();
    FLASH->STATR = kEop | kWrErr;
    FLASH->CTLR |= kFtpg;
    s_addr = kFlash + addr;
    s_word = 0;
    s_job  = kFill;
}

/* One step. 0 = still working (or idle), 1 = done, -1 = failed. */
int flashPoll()
{
    const uint32_t st = FLASH->STATR;
    if (s_job == kIdle || (st & (kBsy | kWrBsy))) {
        return 0;
    }
    if (s_job == kFill) {
        ((volatile uint32_t *)s_addr)[s_word] = ((const uint32_t *)s_page)[s_word];
        if (++s_word == BOOT_PAGE_BYTES / 4u) {
            s_job = kProgram;
            s_word = 0;
        }
        return 0;
    }
    if (s_job == kProgram && s_word == 0) {   /* last word taken: program the page */
        s_word = 1;
        FLASH->CTLR |= kPgStrt;
        return 0;
    }
    const bool prog = s_job == kProgram;
    FLASH->CTLR &= ~(kPer | kFtpg);
    s_job = kIdle;
    if (st & kWrErr) {
        return -1;
    }
    for (uint32_t i = 0; prog && i < BOOT_PAGE_BYTES / 4u; i++) {   /* RM 46.5.6 step 10 */
        if (((volatile uint32_t *)s_addr)[i] != ((const uint32_t *)s_page)[i]) {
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

bool imageOk()
{
    const volatile uint32_t *r = (const volatile uint32_t *)(kFlash + BOOT_REC_ADDR);
    RCC->HBPCENR |= RCC_HBPeriph_CRC;
    return r[0] == BOOT_REC_MAGIC && r[BOOT_REC_WORDS - 1u] == crc(BOOT_REC_ADDR, 4u * (BOOT_REC_WORDS - 1u)) &&
           r[1] <= BOOT_V5F_ADDR - BOOT_V3F_ADDR && r[3] <= appEnd() - BOOT_V5F_ADDR &&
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

bool cableIn() { return (GPIOE->INDR & (1u << 2)) != 0u; }   /* USB_DET, floating input from reset */

void reset(uint32_t request)
{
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
    char     version[32];   /* of the image in flash, empty when not ok */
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
uint32_t       s_lastMs;   /* last request of the PC tool */
Info           s_info;

void copy(uint8_t *d, const uint8_t *s, uint32_t n)
{
    while (n--) {
        *d++ = *s++;
    }
}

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

bool writable(uint32_t addr) { return addr >= BOOT_REC_ADDR && addr < appEnd(); }

void setup()
{
    USBHSD->UEP0_TX_CTRL = USBHS_UEP_T_RES_NAK;   /* first: an old STALL must not answer this request */
    const uint8_t  type = s_ep0[0], req = s_ep0[1];
    const uint16_t value = (uint16_t)(s_ep0[2] | (s_ep0[3] << 8)), index = (uint16_t)(s_ep0[4] | (s_ep0[5] << 8));
    const uint16_t len = (uint16_t)(s_ep0[6] | (s_ep0[7] << 8));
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
            if (s_valid) {
                copy((uint8_t *)s_info.version, (const uint8_t *)(kFlash + BOOT_REC_ADDR + 4u * BOOT_REC_VER_WORD), 31);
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
            ok = req == BOOT_USB_START && len == 0u;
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
        USBHSD->UEP0_RX_CTRL = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_ACK;   /* the host may end the read early */
    } else if (!ok) {
        stall();
    } else if (len) {                              /* page data first */
        s_outLen = len;
        USBHSD->UEP0_RX_CTRL = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_ACK;
    } else {
        USBHSD->UEP0_RX_CTRL = USBHS_UEP_R_RES_NAK;
        if (s_code == BOOT_USB_ERASE) {
            startErase((uint32_t)value * BOOT_PAGE_BYTES);   /* answered when flashPoll() is done */
        } else {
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
    if (s_newAddr) {
        USBHSD->DEV_AD = s_newAddr & 0x7Fu;
        s_newAddr = 0;
    }
    if (s_inLen) {
        s_tog ^= USBHS_UEP_T_TOG_DATA1;
        sendNext();
    } else {
        USBHSD->UEP0_TX_CTRL = USBHS_UEP_T_RES_NAK;
        USBHSD->UEP0_RX_CTRL = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_ACK;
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
    const uint8_t fg = USBHSD->INT_FG;
    if (fg & USBHS_UDIF_BUS_RST) {
        USBHSD->DEV_AD = 0;
        endpoint0();
        USBHSD->INT_FG = USBHS_UDIF_BUS_RST;
    } else if (fg & USBHS_UDIF_TRANSFER) {
        if (USBHSD->INT_ST & USBHS_UDIS_EP_DIR) {
            sent();
        } else if (USBHSD->UEP0_RX_CTRL & USBHS_UEP_R_SETUP_IS) {
            setup();
        } else {
            out();
        }
    } else if (fg) {
        USBHSD->INT_FG = fg;
    }
    const int r = flashPoll();
    if (r > 0 && s_code) {
        ack();
    } else if (r < 0 && s_code) {
        stall();
    }
}

/* ---------------------------------------------------------------- clock */

/* One step per pass: V3F and bus 70 MHz from HSI (the SDK startup's own setting), flash clock HCLK / 2 = 35 MHz (RM
 * 46.4.1: at most /1 to 60 MHz, /2 to 120), and the USB PLL 480 MHz from the 25 MHz crystal. True when all run. */
bool clockReady()
{
    const uint32_t ctlr = RCC->CTLR;
    if (!(ctlr & (1u << 24))) {                    /* PLLON */
        FLASH->ACTLR = (FLASH->ACTLR & ~3u) | 1u;
        RCC->PLLCFGR = 0x40Eu;
        RCC->CTLR    = ctlr | (1u << 24) | (1u << 16);   /* PLL and crystal */
        return false;
    }
    if (!(ctlr & (1u << 25)) || !(ctlr & (1u << 17))) {  /* PLLRDY, HSERDY */
        return false;
    }
    if (!(ctlr & RCC_USBHS_PLLON)) {
        RCC->PLLCFGR |= 1u << 31;
        RCC->CFGR0    = (RCC->CFGR0 & ~3u) | 2u;         /* SYSCLK = PLL */
        RCC->PLLCFGR2 &= ~(0x1F00u | 0x000Fu);           /* HSE, 25 MHz, no divider (RM RCC_PLLCFGR2) */
        RCC->CTLR     = ctlr | RCC_USBHS_PLLON;
        return false;
    }
    return (ctlr & RCC_USBHS_PLLRDY) != 0u;
}

}  // namespace

extern "C" __attribute__((aligned(4))) void loaderTrap()   /* any exception: start over */
{
    NVIC_SystemReset();
}

extern "C" void loaderMain()
{
    pinsSafe();

    const uint32_t req = s_req[0] == ~s_req[1] ? s_req[0] : 0u;
    s_req[0] = s_req[1] = 0;
    s_valid = imageOk();
    s_stay  = req == BOOT_REQ_UPDATE || !s_valid;
    const bool wait = req != BOOT_REQ_START && (RCC->RSTSCKR & RCC_PORRSTF) && cableIn();
    if (!s_stay && !wait) {
        RCC->HBPCENR &= ~RCC_HBPeriph_CRC;
        ((void (*)())BOOT_V3F_ADDR)();
    }

    SysTick0->CMP  = 0xFFFFFFFFu;
    SysTick0->CTLR = 0xDu;   /* up, reload, HCLK (RM 4.6.1.1): wraps every 61 s */
    uint32_t last = SysTick0->CNT, ms = 0;
    for (;;) {
        if (SysTick0->CNT - last >= 70000u) {
            last += 70000u;
            ms++;
        }
        if (s_job == kIdle && !cableIn()) {
            if (s_wasOn) {
                reset(0);                          /* cable out: the debug port back, then decide again */
            }
        } else if (!s_usb) {
            if ((!s_wasOn || ms - s_linkMs >= BOOT_DETACH_MS) && clockReady()) {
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
                s_full = !s_full;
                usbOff();
                s_linkMs = ms;
            }
        }
        if (s_valid && s_job == kIdle && ms - s_lastMs >= (s_stay ? BOOT_IDLE_MS : BOOT_WAIT_MS)) {
            reset(BOOT_REQ_START);
        }
    }
}
