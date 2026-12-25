/*
 * loader_test.cpp - src/loader/Loader.cpp, the real source, on a simulated flash controller, CRC unit and clock.
 * 32-bit build: the loader keeps addresses in uint32_t. test/stub/ch32v20x.h puts every register block in RAM.
 *   1. a page that fails to program is repeated by the sender and the image still ends up right
 *   2. the last, part-filled page: END again after a failure
 *   3. a CRC transfer error is never a match
 *   4. PLL without lock: update mode still starts, console only
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <windows.h>
#undef min
#undef max

#include "boot_map.h"

static unsigned char g_flash[0x10000 + 256];
static unsigned      flashBase() { return ((unsigned)(size_t)g_flash + 255u) & ~255u; }
#undef BOOT_FLASH_BUS
#undef BOOT_RECORD_ADDR
#undef BOOT_APP_ADDR
#define BOOT_FLASH_BUS   0u
#define BOOT_RECORD_ADDR (flashBase() + 0x1F00u)
#define BOOT_APP_ADDR    (flashBase() + 0x2000u)

#include "../src/loader/Loader.cpp"

void loaderTrap() {}

static int s_fail;
#define CHECK(c, ...) do { if (!(c)) { s_fail++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int  s_progs, s_failProg = -1;   /* the n-th page program goes wrong */
static bool s_crcTe;

static uint32_t crcUnit(const uint32_t *w, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *w++;
        for (int b = 0; b < 32; b++) {
            c = (c & 0x80000000u) ? (c << 1) ^ 0x04C11DB7u : c << 1;
        }
    }
    return c;
}

static void hw()   /* what the chip does between two passes */
{
    if (FLASH->CTLR & kStrt) {
        FLASH->CTLR &= ~kStrt;
        memset((void *)(size_t)FLASH->ADDR, 0x39, 256);
    }
    if (FLASH->CTLR & kPgStrt) {
        FLASH->CTLR &= ~kPgStrt;
        if (s_progs++ == s_failProg) {
            *(unsigned char *)(size_t)(s_flAddr + 17u) ^= 0x40u;
        }
    }
    FLASH->STATR = 0u;
    if (DMA1_Channel2->CFGR & kDmaEn) {
        DMA1_Channel2->CFGR &= ~kDmaEn;
        CRC->DATAR  = crcUnit((const uint32_t *)(size_t)DMA1_Channel2->MADDR, DMA1_Channel2->CNTR);
        DMA1->INTFR = s_crcTe ? 8u << 4 : 2u << 4;
    }
}

static uint8_t ask(uint8_t type, const uint8_t *d, uint32_t n, uint32_t &next)
{
    s_dbg.on   = true;
    s_dbg.outN = 0u;
    handle(s_dbg, type, d, n);
    for (int i = 0; i < 2000 && s_op != Op::None; i++) {
        hw();
        flashPoll();
        opStep();
    }
    CHECK(s_op == Op::None && s_dbg.outN != 0u, "type %02x: no answer", type);
    next = u32(&s_dbg.out[4]);
    return s_dbg.out[3];
}

static bool update(uint32_t len, int failProg, int endTries)
{
    static uint32_t img32[0x3000 / 4];
    uint8_t        *img = (uint8_t *)img32;
    for (uint32_t i = 0; i < len; i++) {
        img[i] = (uint8_t)rand();
    }
    memset(g_flash, 0x55, sizeof g_flash);
    s_progs    = 0;
    s_failProg = failProg;
    uint8_t  p[4 + BOOT_DATA_BYTES];
    uint32_t next;
    le32(p, len);
    le32(p + 4, crcUnit(img32, len / 4u));
    CHECK(ask(BOOT_T_START, p, 8u, next) == BOOT_ST_OK, "START");
    int errors = 0;
    for (uint32_t off = 0u; off < len;) {
        const uint32_t k = len - off < BOOT_DATA_BYTES ? len - off : BOOT_DATA_BYTES;
        le32(p, off);
        memcpy(p + 4, img + off, k);
        const uint8_t st = ask(BOOT_T_DATA, p, 4u + k, next);
        errors += st != BOOT_ST_OK;
        if (errors > 3 || (st != BOOT_ST_OK && st != BOOT_ST_FLASH)) {
            return false;
        }
        off = next;
    }
    uint8_t st = 0xFFu;
    for (int i = 0; i < endTries && st != BOOT_ST_OK; i++) {
        st = ask(BOOT_T_END, nullptr, 0u, next);
    }
    return st == BOOT_ST_OK && s_valid && memcmp((void *)(size_t)BOOT_APP_ADDR, img, len) == 0;
}

int main()
{
    /* the loader reads SysTick at its real address */
    if (!VirtualAlloc((void *)0xE0000000u, 0x10000u, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) {
        printf("loader_test: no memory at the SysTick address\n");
        return 1;
    }
    CHECK(update(4096u, -1, 1), "plain update");
    for (int f = 0; f < 16; f++) {
        CHECK(update(4096u, f, 1), "page %d failed once", f);
    }
    CHECK(update(4096u + 132u, 16, 2), "part-filled last page failed once");
    CHECK(update(4096u + 132u, -1, 1), "part-filled last page");
    s_crcTe = true;
    CHECK(!update(512u, -1, 1), "CRC transfer error taken as good");
    s_crcTe = false;

    for (int lock = 0; lock < 2; lock++) {
        s_dbg.on = s_link.on = s_hse = false;
        s_dbg.outN = 0u;
        RCC->CFGR0 = 0u;
        enterUpdate();
        RCC->CTLR |= RCC_HSERDY;
        int i = 0;
        for (; i < 1000 && s_ck != Ck::Run; i++) {
            *(uint32_t *)0xE000F008u += s_perMs;   /* 1 ms */
            if (lock && (RCC->CTLR & RCC_PLLON)) {
                RCC->CTLR |= RCC_PLLRDY;
            }
            poll();
        }
        CHECK(s_ck == Ck::Run && s_dbg.on && s_link.on == (lock != 0) && s_hse == (lock != 0), "PLL lock %d: ck %d after %d ms", lock, (int)s_ck, i);
        RCC->CTLR = 0u;
        s_perMs   = 1000u;
    }
    printf(s_fail ? "loader_test: %d FAILED\n" : "loader_test: ok\n", s_fail);
    return s_fail != 0;
}
