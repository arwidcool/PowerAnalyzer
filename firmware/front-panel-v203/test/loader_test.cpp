/*
 * loader_test.cpp - src/loader/Loader.cpp, the real source, on a simulated flash controller, CRC unit and clock.
 * 32-bit build: the loader keeps addresses in uint32_t. test/stub/ch32v20x.h puts every register block in RAM.
 *   1. a page that fails to program is repeated by the sender and the image still ends up right
 *   2. the last, part-filled page: END again after a failure
 *   3. a CRC transfer error is never a match
 *   4. PLL without lock: update mode still starts, console only
 *   6. the POWER key switches the main board on while there is no valid firmware, only then and only held
 *   5. the backlight keeps its duty over the clock change and goes out after BOOT_LIGHT_MS without a frame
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

/* The link as on the board: the main board's sender (PanelLink updStep, updFrame), every byte through the DMA ring. In `hitPct` % of the
 * wraps a pass reads CNTR = 0, before the reload (install of 12-30: one block lost, then BUSY). */
struct LinkRun { int lost, busy, seq, bad; bool ok; uint32_t at; };
static LinkRun linkRun(uint32_t len, int hitPct, uint32_t shift)
{
    static uint32_t img32[0xD000 / 4];
    uint8_t *img = (uint8_t *)img32;
    for (uint32_t i = 0; i < len; i++) { img[i] = (uint8_t)rand(); }
    memset(g_flash, 0x55, sizeof g_flash);
    s_progs = 0; s_failProg = -1; s_op = Op::None; s_started = false; s_valid = false; s_update = true; s_ck = Ck::Run; s_bootPending = false;
    DMA_Channel_TypeDef rxc = {}, txc = {};
    s_dbg.on = false;
    memset(s_link.ring, 0, sizeof s_link.ring);
    portOpen(s_link, UART4, &rxc, &txc, 1u, 50000000u, 1000000u);
    s_link.txOff = false; s_link.in = false; s_link.pos = shift; s_link.outN = 0u; s_link.busy = false;
    LinkRun r = {};
    uint32_t w = shift, off = 0u, sendN = 0u, sendAt = 0u, wait = 0u, tries = 0u, ansAt[8], ansN = 0u, opT = 0u;
    int step = 0;   /* 0 START, 1 DATA, 2 END */
    uint8_t tx[160], ans[8][16];
    bool waiting = false;
    rxc.CNTR = kRing - w;
    for (uint32_t t = 0u; t < 4000000u; t++) {   /* one byte time, 10 us */
        if (sendAt == sendN) {
            if (waiting && t - wait > 3000u) { waiting = false; r.lost++; if (++tries >= 3u) { r.bad = 1; return r; } }
            if (!waiting) {
                uint8_t pl[4 + BOOT_DATA_BYTES]; uint32_t n = 0u; uint8_t type = BOOT_T_END;
                if (step == 0) { le32(pl, len); le32(pl + 4, crcUnit(img32, len / 4u)); n = 8u; type = BOOT_T_START; }
                if (step == 1) { const uint32_t k = len - off < BOOT_DATA_BYTES ? len - off : BOOT_DATA_BYTES; le32(pl, off); memcpy(pl + 4, img + off, k); n = 4u + k; type = BOOT_T_DATA; }
                tx[0] = kSof; tx[1] = (uint8_t)(n + 1u); tx[2] = type; memcpy(tx + 3, pl, n);
                const uint16_t c = crc16(&tx[1], n + 2u); tx[3u + n] = (uint8_t)c; tx[4u + n] = (uint8_t)(c >> 8);
                sendN = n + 5u; sendAt = 0u; waiting = true; wait = t;
            }
        }
        if (sendAt < sendN) {
            s_link.ring[w] = tx[sendAt++]; w++;
            if (w == kRing) { w = 0u; rxc.CNTR = 0u; if (rand() % 100 < hitPct) { rx(s_link, 1u); } }
            rxc.CNTR = kRing - w;
        }
        rx(s_link, 1u);
        if (s_op != Op::None) {
            if (++opT > 500u || s_op == Op::EndCrc) { hw(); flashPoll(); opStep(); }
        } else { opT = 0u; }
        for (uint32_t i = 0u; i < s_link.outN;) {
            const uint32_t n = s_link.out[i + 1u] + 4u;
            if (ansN < 8u) { memcpy(ans[ansN], &s_link.out[i], n < 16u ? n : 16u); ansAt[ansN++] = t + n; }
            i += n;
        }
        s_link.outN = 0u;
        while (ansN != 0u && ansAt[0] <= t) {
            const uint8_t type = ans[0][2] & 0x7Fu, st = ans[0][3]; const uint32_t next = u32(&ans[0][4]);
            memmove(ans[0], ans[1], sizeof ans[0] * 7u); memmove(ansAt, ansAt + 1, sizeof ansAt[0] * 7u); ansN--;
            if (st == BOOT_ST_BUSY && type == BOOT_T_DATA) { r.busy++; r.at = off; return r; }
            if (step == 0 && type == BOOT_T_START) { step = 1; waiting = false; tries = 0u; }
            else if (step == 1 && type == BOOT_T_DATA) { r.seq += st == BOOT_ST_SEQ; off = next; waiting = false; tries = 0u; if (off == len) { step = 2; } }
            else if (step == 2 && type == BOOT_T_END) { r.ok = st == BOOT_ST_OK && memcmp((void *)(size_t)BOOT_APP_ADDR, img, len) == 0; return r; }
        }
    }
    r.bad = 2;
    return r;
}

int main()
{
    /* the loader reads SysTick at its real address */
    if (!VirtualAlloc((void *)0xE0000000u, 0x10000u, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) {
        printf("loader_test: no memory at the SysTick address\n");
        return 1;
    }
    const int kPct[] = {0, 1, 5, 100};
    for (int pct : kPct) {
        int good = 0, busy = 0, lost = 0, bad = 0; uint32_t at = 0u;
        for (uint32_t k = 0u; k < 64u; k++) { const LinkRun r = linkRun(50620u, pct, (k * 37u) % kRing); good += r.ok; busy += r.busy; lost += r.lost; bad += r.bad != 0; if (r.busy) { at = r.at; } }
        printf("  link, CNTR read as 0 in %d %% of the wraps: %d of 64 good, %d stopped with BUSY (last at %u), %d stopped else, %d blocks lost\n", pct, good, busy, at, bad, lost);
        CHECK(good == 64 && lost == 0, "the ring read twice");
    }
    CHECK(update(4096u, -1, 1), "plain update");
    for (int f = 0; f < 16; f++) {
        CHECK(update(4096u, f, 1), "page %d failed once", f);
    }
    CHECK(update(4096u + 132u, 16, 2), "part-filled last page failed once");
    CHECK(update(4096u + 132u, -1, 1), "part-filled last page");
    {   /* the clock runs on while a frame is handled: a stamp newer than the pass's own time is not 49 days old */
        static volatile LONG stop = 0;
        HANDLE th = CreateThread(nullptr, 0, [](void *) -> DWORD { while (!stop) { InterlockedIncrement((volatile LONG *)0xE000F008u); } return 0; }, nullptr, 0, nullptr);
        DMA_Channel_TypeDef rxc = {}, txc = {};
        s_perMs = 20u; s_ck = Ck::Run; s_update = true; s_valid = false; s_bootPending = false; s_link.on = false;
        portOpen(s_dbg, UART4, &rxc, &txc, 1u, 50000000u, 115200u);
        s_lastFrameMs = ms();
        lightOn(65u);
        const uint8_t info[5] = {0xA5u, 1u, BOOT_T_INFO, (uint8_t)crc16((const uint8_t *)"\x01\x45", 2u), (uint8_t)(crc16((const uint8_t *)"\x01\x45", 2u) >> 8)};
        int n = 0;
        for (uint32_t w = 0u; n < 200000 && s_light != 0u; n++) {
            for (int k = 0; k < 5; k++) { s_dbg.ring[w] = info[k]; w = (w + 1u) % kRing; }
            rxc.CNTR = kRing - w;
            s_dbg.outN = 0u; s_dbg.busy = false;
            poll();
        }
        stop = 1; WaitForSingleObject(th, 1000);
        CHECK(s_light == 65u && n == 200000, "the light went out after %d frames", n);
        lightOff(); s_dbg.on = false; s_update = false; s_perMs = 1000u;
    }
    for (int k = 0; k < 4; k++) {   /* power gone in an update: POWER held switches the main board on, a touch, a wrong level or whole firmware do not */
        s_valid = k == 3; s_perMs = 1000u; GPIOA->BSHR = 0u; s_powered = false; BKP->DATAR1 = 0u; RCC->RSTSCKR = 0u;
        for (int i = 0; i < 300; i++) {
            GPIOA->INDR = k == 0 || (k == 1 && i % 90 == 89) ? 0u : 1u;
            *(uint32_t *)0xE000F008u += s_perMs;
            powerKey();
        }
        CHECK((GPIOA->BSHR == (1u << kPwrHold)) == (k == 2) && (BKP->DATAR1 == 0xA501u) == (k == 2) && (RCC->RSTSCKR != 0u) == (k == 2), "POWER in the loader, case %d", k);
        s_valid = false; GPIOA->INDR = 0u; powerKey();
    }
    for (int len = 1; len < 140; len++) {   /* a tap from every start: 100 ms and more switch on, less does not. 61 of 64 did [M, emulator] 12-28 */
        s_powered = false; GPIOA->BSHR = 0u;
        for (int i = 0; i < len; i++) {
            GPIOA->INDR = 1u;
            powerKey();
            *(uint32_t *)0xE000F008u += s_perMs;
        }
        GPIOA->INDR = 0u; powerKey();
        *(uint32_t *)0xE000F008u += s_perMs * (uint32_t)(7 + len % 2);
        CHECK((GPIOA->BSHR != 0u) == (len > 102) || len == 102, "POWER for %d ms in the loader", len);
    }
    {   /* boot_map.h, Trial */
        const uint32_t soft = ResetRule::kSoft, wdg = ResetRule::kIwdg, por = ResetRule::kPor;
        const auto     go   = [](uint32_t flags) { RCC->RSTSCKR = flags; IWDG->CTLR = 0u; return trialStart(); };
        BKP->DATAR3 = 0u;
        CHECK(update(4096u, -1, 1) && BKP->DATAR3 == BOOT_TRIAL_NEW, "END: on trial, %04x", (unsigned)BKP->DATAR3);
        CHECK(go(soft) && IWDG->CTLR == 0u && BKP->DATAR3 == BOOT_TRIAL_NEW, "firmware from before the trial starts as ever");
        uint32_t *const last = (uint32_t *)(size_t)(BOOT_APP_ADDR + record()->len - 4u);
        *last = BOOT_TRIAL_MARK;
        for (uint32_t n = 1u; n <= BOOT_TRIAL_STARTS; n++) {
            CHECK(go(n == 1u ? soft : wdg) && IWDG->CTLR == 0xCCCCu && BKP->DATAR3 == (BOOT_TRIAL_NEW | n), "start %u: %04x", n, (unsigned)BKP->DATAR3);
        }
        CHECK(!go(wdg) && !go(soft) && !go(por), "a fourth start");
        BKP->DATAR3 = BOOT_TRIAL_OK; CHECK(go(wdg) && IWDG->CTLR == 0u && BKP->DATAR3 == BOOT_TRIAL_OK, "good firmware: nothing changes");
        BKP->DATAR3 = 0u;   /* no battery: power cuts never count, a hang does */
        for (int i = 0; i < 20; i++) { CHECK(go(por) && BKP->DATAR3 == (BOOT_TRIAL_ANY | 1u), "power-on %d", i); }
        CHECK(go(wdg) && go(wdg) && !go(wdg), "hangs after it");
        BKP->DATAR3 = 0u; CHECK(go(por) && go(por | wdg) && go(por | wdg) && !go(por | wdg), "hangs from the power-on, its flag never cleared"); CHECK(go(por), "a power cut: again");
    }
    s_crcTe = true;
    CHECK(!update(512u, -1, 1), "CRC transfer error taken as good");
    s_crcTe = false;

    for (int lock = 0; lock < 2; lock++) {
        s_dbg.on = s_link.on = s_hse = false;
        s_dbg.outN = 0u;
        RCC->CFGR0 = 0u;
        lightOn(65u);
        CHECK(TIM4->ATRLR == 319u && TIM4->CH1CVR == 135u && ((GPIOB->CFGLR >> 24) & 15u) == kAfPp, "light at 8 MHz: %u of %u", (unsigned)TIM4->CH1CVR, (unsigned)TIM4->ATRLR);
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
        CHECK(TIM4->ATRLR == (lock ? 3999u : 319u) && TIM4->CH1CVR == (lock ? 1690u : 135u), "light after the clock: %u of %u", (unsigned)TIM4->CH1CVR, (unsigned)TIM4->ATRLR);
        for (i = 0; i < 70 && s_light != 0u; i++) {
            *(uint32_t *)0xE000F008u += s_perMs * 1000u;   /* 1 s */
            poll();
        }
        CHECK(s_light == 0u && i > 58 && i < 63 && ((GPIOB->CFGLR >> 24) & 15u) == kOutPp, "light out after %d s", i);
        s_bootPending = false;
        RCC->CTLR = 0u;
        s_perMs   = 1000u;
    }
    printf(s_fail ? "loader_test: %d FAILED\n" : "loader_test: ok\n", s_fail);
    return s_fail != 0;
}
