/*
 * sdgone_test.cpp - v3f/SdCard.cpp when the card is taken out, put back, swapped or gives one bad answer while the unit
 * runs. The model answers as a card does (SD spec 4.2, 4.7): out of its socket, or in it but not set up, it answers
 * nothing (RE_TMOUT). SdCard has no card switch to read (none on the board): it can only learn it from a transfer.
 */
#pragma warning(disable : 4311 4302 4505 4324)
#define CH32H417
#define Core_V3F
#include "v3f/SdCard.cpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

Regs            g_sdmmc;
PortStub        g_port;
SharedMailbox   g_mailbox;
static uint32_t s_now;
uint32_t        millis() { return s_now; }

using S = SdCard::State;

static uint8_t  s_mem[6 * 65536];
static uint8_t *const s_buf = (uint8_t *)(((uintptr_t)s_mem + 2u * 65536u - 1u) & ~(uintptr_t)0xFFFFu);
static uint8_t  s_disk[2][64][512];   /* two cards */
static int      s_card;               /* which one is in, -1 = none */
static uint32_t s_rcaOf;              /* its address; 0 = not set up */
static bool     s_sel, s_app;
static uint32_t s_reg[16], s_resp, s_ptr, s_lbaNow, s_left, s_busyN;
static bool     s_data;               /* a transfer runs */
static uint16_t s_fg;
static int      s_cmds, s_badCmd, s_badKind, s_badN;   /* commands sent; the next s_badN answers to s_badCmd: 1 none, 2 broken */
static bool     s_mute;               /* the card stays in and answers nothing any more */

static const uint8_t *at(uint32_t a) { return (const uint8_t *)(((uintptr_t)s_mem & ~(uintptr_t)0xFFFFFFFFu) | a); }

static void pull() { s_card = -1; s_rcaOf = 0; s_sel = s_app = s_data = false; }
static void plug(int c) { pull(); s_card = c; s_busyN = 2; s_mute = false; }

static void block()
{
    if (!s_data || s_card < 0) return;   /* no card: no block, no flag */
    if (s_reg[rMODE] & SDMMC_DMA_DIR) memcpy(s_disk[s_card][s_lbaNow], at(s_ptr), 512);
    else memcpy((void *)at(s_ptr), s_disk[s_card][s_lbaNow], 512);
    s_ptr += 512u; s_lbaNow++; s_left--;
    s_fg = (uint16_t)(s_fg | SDMMC_IF_BKGAP | (s_left ? 0u : SDMMC_IF_TRANDONE));
    s_data = s_left != 0u;
}

static void command(uint32_t v)
{
    const uint32_t c = v & 63u, a = s_reg[rARG];
    s_cmds++;
    const bool app = s_app;
    s_app = false;
    s_fg  = 0u;
    if ((v & 0x300u) == 0u) { s_fg = SDMMC_IF_CMDDONE; if (s_card >= 0) { s_rcaOf = 0; s_sel = s_data = false; } return; }   /* CMD0 */
    bool answers = s_card >= 0 && !s_mute;
    switch (c) {
    case 8: s_resp = 0x1AAu; break;
    case 55: answers = answers && a == s_rcaOf; s_app = answers; s_resp = 0x120u; break;
    case 41: answers = answers && app; s_resp = s_busyN ? 0x00FF8000u : 0xC0FF8000u; if (s_busyN) s_busyN--; break;
    case 2: break;
    case 3: if (answers) s_rcaOf = 0x12340000u + ((uint32_t)rand() << 17); s_resp = s_rcaOf | 0x500u; break;
    case 7: answers = answers && s_rcaOf != 0u && a == s_rcaOf; s_sel = answers; s_resp = 0x700u; break;
    case 13: answers = answers && s_rcaOf != 0u && a == s_rcaOf; s_resp = 0x900u; break;
    case 6:
        answers = answers && s_sel; s_resp = 0x900u;
        if (answers && !app) { memset(s_switch, 0, 64); s_switch[16] = 1; s_fg = SDMMC_IF_TRANDONE; s_left = 0; }
        break;
    case 12: s_data = false; answers = answers && s_sel; s_resp = 0x900u; break;
    default: answers = answers && s_sel; s_resp = 0x900u; s_lbaNow = a; s_data = answers; break;   /* 17, 18, 24, 25 */
    }
    if (s_badN > 0 && (int)c == s_badCmd) {
        s_badN--;
        s_data = false;
        s_fg   = s_badKind == 1 ? SDMMC_IF_RE_TMOUT : SDMMC_IF_RECRC_WR;
        return;
    }
    s_fg = (uint16_t)(answers ? s_fg | SDMMC_IF_CMDDONE : SDMMC_IF_RE_TMOUT);
}

void regWrite(int id, uint32_t v)
{
    switch (id) {
    case rFG:   s_fg = (uint16_t)(s_fg & ~v); return;
    case rBEG1: s_ptr = v; s_reg[id] = v; return;
    case rCFG:  s_left = v & 0xFFFFu; if (s_left && (s_reg[rMODE] & SDMMC_DMA_DIR)) block(); return;
    case rCONT: if (s_left) block(); return;
    case rCMD:  command(v); return;
    }
    s_reg[id] = v;
}
uint32_t regRead(int id) { return id == rFG ? s_fg : id == rRO ? s_resp : id == rRO + 1 ? SDMMC_DAT0STA : s_reg[id]; }

static int  s_bad, s_ends;
static bool s_ok;
static void pass()   /* one pass of the display core: 1 ms */
{
    if (s_data && s_left && !(s_reg[rMODE] & SDMMC_DMA_DIR)) block();   /* a read: one block a pass */
    if (s_fg) SDMMC_IRQHandler();
    SdCard::task();
    if (s_fg) SDMMC_IRQHandler();
    s_now++;
    bool ok;
    if (SdCard::readDone(ok)) { s_ends++; s_ok = ok; }
}
static void run(int n) { while (n-- > 0) pass(); }
static void is(bool good, const char *what, int a = 0, int b = 0)
{
    if (!good) { s_bad++; if (s_bad < 40) printf("FAIL %s (%d, %d)\n", what, a, b); }
}
static void start(int c)
{
    pull();
    s_badN = 0;
    if (c >= 0) plug(c);
    SdCard::begin();
    run(100);
    s_ends = 0;
}
static bool put(bool wr, uint32_t lba, uint16_t n) { return wr ? SdCard::write(lba, n, s_buf) : SdCard::read(lba, n, s_buf); }
static int  settle(int most) { int k = 0; while (k < most && (SdCard::state() == S::Reading || SdCard::state() == S::Init)) { pass(); k++; } return k; }

int main()
{
    for (int c = 0; c < 2; c++) for (int l = 0; l < 64; l++) memset(s_disk[c][l], c * 100 + l, 512);
    start(0);
    is(SdCard::state() == S::Ready && s_fast, "the model's card starts at 50 MHz");
    is(put(false, 5, 4) && settle(100) < 20 && s_ok && s_buf[0] == 5 && s_buf[3 * 512] == 8, "and reads");

    /* out at every pass of a read and a write, one block and many, at both clocks */
    int worst = 0;
    for (int k = 0; k < 24; k++) for (int w = 0; w < 2; w++) for (int n = 1; n <= 16; n += 15) for (int f = 0; f < 2; f++) {
        start(0);
        s_fast = f != 0;
        is(put(w != 0, 10, (uint16_t)n), "transfer starts", k, w);
        run(k);
        pull();
        const int t = settle(20000);
        worst = t > worst ? t : worst;
        if (s_ends && s_ok) {   /* it was done before: the next one finds out */
            s_ends = 0;
            is(put(w != 0, 10, (uint16_t)n), "next transfer starts", k, w);
            settle(20000);
        }
        is(s_ends == 1 && !s_ok, "pulled: the transfer ends once, as failed", s_ends, k);
        is(SdCard::state() == S::NoCard, "pulled: no card", (int)SdCard::state(), k);
        is(!put(false, 0, 1), "no card: a read is refused");
        const int c0 = s_cmds;
        run(10000);
        is(s_cmds == c0 && SdCard::state() == S::NoCard, "nobody asks: not a command in 10 s", s_cmds - c0, k);
    }
    printf("card out: known after %d ms at most, in %s\n", worst, "steps of one pass each");
    is(worst < 2 * CFG_SD_READ_TIMEOUT_MS + 200, "in time", worst);

    /* asked again: one setup each time, and the truth */
    start(0);
    pull();
    (void)put(false, 0, 1);
    settle(20000);
    for (int k = 0; k < 5; k++) {
        const int c0 = s_cmds;
        is(SdCard::again() && SdCard::state() == S::Init, "asked: setup starts", k);
        is(settle(2000) < 60 && SdCard::state() == S::NoCard && s_cmds - c0 <= 4, "still out: one setup, no card", s_cmds - c0, k);
    }
    plug(0);
    is(SdCard::again(), "card back, asked");
    is(settle(2000) < 200 && SdCard::state() == S::Ready && s_fast, "card back: ready", (int)SdCard::state());
    is(!SdCard::again(), "ready: nothing to set up");
    s_ends = 0;
    is(put(false, 7, 1) && settle(100) < 20 && s_ends == 1 && s_ok && s_buf[0] == 7, "and it reads");

    /* another card before anyone looked: the first read fails, the next is of the new card; never old and new mixed */
    for (int w = 0; w < 2; w++) {
        start(0);
        plug(1);
        is(put(w != 0, 9, 1), "swapped: first transfer starts");
        bool gone = false;
        int  k = 0;
        for (; k < 5000 && (SdCard::state() != S::Ready || !gone); k++) { pass(); gone = gone || SdCard::state() == S::Init; }
        is(gone && s_ends == 1 && !s_ok, "swapped: it fails and the driver leaves Ready", s_ends, k);
        is(SdCard::state() == S::Ready, "swapped: new card ready", (int)SdCard::state(), k);
        is(s_disk[1][9][0] == 109, "swapped: nothing was written to the new card");
        s_ends = 0;
        is(put(false, 9, 1) && settle(100) < 20 && s_ok && s_buf[0] == 109, "swapped: reads the new card", s_buf[0]);
    }

    /* the card is in: bad answers are errors, not "no card" */
    static const int kCmd[] = {17, 18, 24, 25, 12, 13};
    for (int c : kCmd) for (int kind = 1; kind <= 2; kind++) for (int m = 1; m <= 3; m++) for (int w = 0; w < 2; w++) {
        start(0);
        s_badCmd = c; s_badKind = kind; s_badN = m;
        is(put(w != 0, 3, c == 17 || c == 24 ? 1u : 4u), "starts");
        for (int k = 0; k < 9000 && SdCard::state() != S::Ready; k++) {
            pass();
            is(SdCard::state() != S::NoCard && SdCard::state() != S::Failed, "bad answers from a card that is in: never no card", c, kind * 10 + m);
        }
        is(s_ends == 1 && SdCard::state() == S::Ready, "ends once, ready again", s_ends, c);
        s_badN = 0; s_ends = 0;
        is(put(false, 4, 1) && settle(9000) < 100 && s_ok && s_buf[0] == 4, "the next read is right", c, m);
        for (int l = 0; l < 64; l++) memset(s_disk[0][l], l, 512);
    }
    /* one failed transfer, the card answers its status: not a new card (V5F would run its start-up check again) */
    start(0);
    s_badCmd = 17; s_badKind = 2; s_badN = 9;
    (void)put(false, 3, 1);
    bool init = false;
    for (int k = 0; k < 200 && s_ends == 0; k++) { pass(); init = init || SdCard::state() == S::Init; }
    run(20);
    is(!init && s_ends == 1 && !s_ok && SdCard::state() == S::Ready, "a read error stays a read error");

    /* setup: silence is no card, a broken answer is a card that failed */
    pull(); plug(0); SdCard::begin(); s_badCmd = 55; s_badKind = 2; s_badN = 1;
    settle(2000);
    is(SdCard::state() == S::Failed, "broken answer to CMD55: failed, not no card", (int)SdCard::state());
    is(SdCard::again() && settle(2000) < 200 && SdCard::state() == S::Ready, "asked again: ready");
    /* the card is in and dead: an end, no loop */
    start(0);
    s_mute = true;
    (void)put(false, 1, 1);
    settle(20000);
    const int c0 = s_cmds;
    run(10000);
    is(s_ends == 1 && !s_ok && s_cmds == c0, "a dead card: failed once, then quiet", s_cmds - c0);

    printf(s_bad ? "sdgone_test FAIL (%d)\n" : "sdgone_test PASS\n", s_bad);
    return s_bad ? 1 : 0;
}
