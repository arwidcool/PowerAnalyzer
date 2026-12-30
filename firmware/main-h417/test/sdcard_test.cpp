/*
 * sdcard_test.cpp - v3f/SdCard.cpp on a model of the SDMMC controller: does each block sent come from the right buffer?
 * The RM does not say when a DMA_BEG1 write is loaded. The bench did:
 *   - An address the controller already holds is not loaded when a read used it last (FP.36). The bench had one case
 *     of 16 blocks that was right all the same (26.353). The model fails it too: stricter.
 *   - Two DMA_BEG1 writes in a row: the first one's buffer goes out as block 1, the second is taken from block 2 on
 *     (26.353, 480 of 480, any two addresses). Something between them hides it. Here: any other register access.
 * /DOLD_WRITE: the sequence until 12-22. It must FAIL, or this test proves nothing.
 */
#pragma warning(disable : 4311 4302 4505 4324)
#define CH32H417
#define Core_V3F
#include "v3f/SdCard.cpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

Regs          g_sdmmc;
PortStub      g_port;
SharedMailbox g_mailbox;
static uint32_t s_now;
uint32_t millis() { return s_now; }

static uint8_t  s_mem[6 * 65536];                /* four whole pages in it, apart from the driver's own buffers */
static uint8_t (*const s_ram)[65536] = (uint8_t (*)[65536])(((uintptr_t)s_mem + 2u * 65536u - 1u) & ~(uintptr_t)0xFFFFu);
static uint8_t  s_disk[256][512];
static uint32_t s_reg[16], s_held, s_ptr;
static bool     s_lastWr;    /* the last transfer was a write */
static bool     s_row;       /* the last register access was a DMA_BEG1 write */
static uint32_t s_late;      /* address taken one block late, 0 = none */
static int      s_first, s_shift; /* wrong writes with the resting buffer in block 1, and with the data a block late */
static uint32_t s_lbaNow, s_left, s_failNext, s_erase;   /* s_erase: ACMD23 said so many blocks */
static uint16_t s_fg;

static const uint8_t *at(uint32_t a)   /* the PC address behind the 32 bits the driver wrote */
{
    return (const uint8_t *)(((uintptr_t)s_mem & ~(uintptr_t)0xFFFFFFFFu) | a);
}
static void block()
{
    if (s_reg[rMODE] & SDMMC_DMA_DIR) {
        const uint32_t sw = (uint32_t)(uintptr_t)s_switch;
        if (s_ptr - sw < sizeof(s_switch)) memset(s_disk[s_lbaNow], 0xDD, 512); else memcpy(s_disk[s_lbaNow], at(s_ptr), 512);
    } else {
        memcpy((void *)at(s_ptr), s_disk[s_lbaNow], 512);
    }
    s_ptr += 512u; s_lbaNow++; s_left--;
    if (s_late != 0u) { s_ptr = s_late; s_late = 0u; }
    s_fg = (uint16_t)(s_fg | SDMMC_IF_BKGAP | (s_left ? 0u : SDMMC_IF_TRANDONE));
}
static void load(uint32_t a)
{
    const bool wr = (s_reg[rMODE] & SDMMC_DMA_DIR) != 0u;
    const bool row = s_row;
    s_row = true;
    if (a == s_held && !s_lastWr) return;
    s_held = a;
    if (wr && row) s_late = a; else { s_ptr = a; s_late = 0u; }
}
void regWrite(int id, uint32_t v)
{
    if (id != rBEG1) s_row = false;
    switch (id) {
    case rFG:   s_fg = (uint16_t)(s_fg & ~v); return;
    case rBEG1: load(v); return;
    case rCFG:
        s_left = v & 0xFFFFu;
        if (s_left) s_lastWr = (s_reg[rMODE] & SDMMC_DMA_DIR) != 0u;
        if (s_left && !(s_reg[rMODE] & SDMMC_DMA_DIR)) s_ptr = s_held;   /* a read always starts at DMA_BEG1: 0 of 960 wrong, FP.36 */
        if (s_left && (s_reg[rMODE] & SDMMC_DMA_DIR)) block(); return;
    case rCONT: if (s_left) block(); return;
    case rCMD:
        s_lbaNow = s_reg[rARG];
        s_fg = SDMMC_IF_CMDDONE;
        if ((v & 63u) == 23u) s_erase = s_reg[rARG];
        if (s_failNext && (v & 63u) == s_failNext) { s_fg = SDMMC_IF_RECRC_WR; s_failNext = 0; return; }
        if ((v & 63u) == 17u || (v & 63u) == 18u) while (s_left) block();
        return;
    }
    s_reg[id] = v;
}
uint32_t regRead(int id) { s_row = false; return id == rFG ? s_fg : id == rRO ? 0u : id == rRO + 1 ? SDMMC_DAT0STA : s_reg[id]; }

static bool wait()
{
    bool ok = false;
    for (int i = 0; i < 200; i++) {
        SdCard::task();
        if (s_fg) SDMMC_IRQHandler();
        s_now++;
        if (SdCard::readDone(ok)) return ok;
    }
    return false;
}
static int s_bad, s_runs, s_big;
static void put(uint32_t lba, uint16_t n, uint8_t *src)
{
    static uint8_t want[16 * 512];
    for (int i = 0; i < n * 512; i++) src[i] = (uint8_t)rand();
    memcpy(want, src, n * 512u);
    const bool ok = SdCard::write(lba, n, src) && wait();
    s_runs++;
    s_big += n > 1u;
    const bool bad = !ok || memcmp(s_disk[lba], want, n * 512u) != 0;
    s_bad += bad;
    if (bad && s_disk[lba][0] == 0xDD && s_disk[lba][511] == 0xDD) s_first++;
    if (bad && n > 1u && memcmp(s_disk[lba + 1u], want, (n - 1u) * 512u) == 0) s_shift++;
}
static int all()
{
    s_bad = s_runs = 0; s_held = s_ptr = 0u; s_step = Step::Ready; s_hc = true;
    srand(7);
    for (int k = 0; k < 20000; k++) {
        const int      pg  = rand() & 3;
        uint8_t       *buf = s_ram[pg] + (rand() % 64) * 512;
        const uint16_t n   = rand() & 1 ? 1 : 16;
        s_fast  = true;
        if (rand() % 50 == 0) s_failNext = n > 1 ? 25u : 24u;   /* a bad answer: written again at 25 MHz */
        const uint32_t lba = (uint32_t)rand() % 48u;
        switch (rand() % 4) {
        case 0: put(lba, n, buf); break;
        case 1: put(lba, n, buf); put(lba, n, buf); break;                                     /* one buffer twice */
        case 2: s_bad += !(SdCard::read(lba, n, buf) && wait()); put(lba, n, buf); break;      /* read, changed, written back */
        case 3: s_bad += !(SdCard::read(lba, n, s_ram[pg ^ 1]) && wait()); put(lba, n, buf); break;
        }
    }
    printf("%d of %d writes sent another buffer or failed\n", s_bad, s_runs);
    if (s_bad) printf("resting buffer in block 1: %d, data one block late: %d of %d long writes\n", s_first, s_shift, s_big);
    return s_bad;
}
/* The waiting line's writes: 176 blocks, what the card has is told while it goes, a failed one is not sent again once a block is out */
static int line()
{
    int bad = 0;
    s_step = Step::Ready; s_hc = true;
    uint8_t *const b = s_ram[1];
    for (uint32_t i = 0u; i < 176u * 512u && i < 65536u * 2u; i++) b[i] = (uint8_t)rand();
    for (int how = 0; how < 4; how++) {   /* right, right with ACMD23, a bad answer, a bad block 100 */
        memset(s_disk, 0, sizeof(s_disk));
        s_erase = 0u; s_fast = true;
        s_failNext = how == 2 ? 25u : 0u;
        bad += !SdCard::write(8u, 176u, b, true, how == 1);
        uint32_t was = 0u;
        bool ok = false, end = false;
        for (int i = 0; i < 2000 && !end; i++) {
            SdCard::task();
            if (how == 3 && s_left == 76u) { s_fg = (uint16_t)(s_fg | SDMMC_IF_TRANERR); s_left = 0u; }
            if (s_fg) SDMMC_IRQHandler();
            const uint32_t w = SdCard::written();
            bad += w > 176u || (w < was && how != 3) || memcmp(s_disk[8], b, w * 512u) != 0;   /* only what is on the card */
            was = w;
            s_now++;
            end = SdCard::readDone(ok);
        }
        bad += !end || ok != (how != 3) || s_erase != (how == 1 ? 176u : 0u) || (how != 3 && (was != 176u || memcmp(s_disk[8], b, 176u * 512u) != 0));
        if (bad) { printf("line, case %d: %d bad, %u told\n", how, bad, was); return bad; }
    }
    return 0;
}
int main()
{
    const int bad = all() + line();
    s_step = Step::Ready;
    const bool near = SdCard::write(0u, 1u, s_away);   /* a buffer in the page of the resting address: refused */
    if (near) printf("a buffer in the resting page was taken\n");
#ifdef OLD_WRITE
    (void)bad;
    const bool pass = s_first == s_runs && s_shift == s_big;   /* the picture on the card, every time */
    printf(pass ? "sdcard_test old sequence fails, as on the board: PASS\n" : "sdcard_test FAIL: the model does not show the fault\n");
#else
    const bool pass = bad == 0 && !near;
    printf(pass ? "sdcard_test PASS\n" : "sdcard_test FAIL\n");
#endif
    return pass ? 0 : 1;
}
