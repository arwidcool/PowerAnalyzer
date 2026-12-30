/*
 * sdio_test.cpp - v3f/SdIo.cpp: when a card counts as new (s_io.cards) and when the volume is let go.
 * V5F runs the update boot check at each count (net/Http.cpp) and that check reads the card: a count per transfer is
 * an endless loop (on the board 12-22: 394 of 400 page reads answered 503). Letting the volume go while a clip reads
 * the card drops the file an upload is writing.
 */
#pragma warning(disable : 4311 4302 4505)
#define CH32H417
#define Core_V3F
#include "v3f/SdIo.cpp"
#include <cstdio>

using S = SdCard::State;
SharedMailbox g_mailbox;
static S    s_card;
static int  s_len = 1, s_left;      /* passes one transfer takes; still to go */
static bool s_end, s_okRead = true, s_clip, s_open;
static int  s_opReads, s_unmounts;
static uint8_t s_disk[512];          /* the one block of this card */
static bool s_wantWr, s_lost;        /* the operation writes; the card keeps something else */

static int  s_setups;                /* SdCard::again() calls */

namespace SdCard {
State state() { return s_card; }
bool  again() { if (s_card != S::NoCard && s_card != S::Failed) return false; s_setups++; s_card = S::Init; return true; }
bool  read(uint32_t, uint16_t, uint8_t *b) { if (s_card != S::Ready) return false; if (b) memcpy(b, s_disk, 512); s_card = S::Reading; s_left = s_len; s_end = false; return true; }
bool  write(uint32_t a, uint16_t n, const uint8_t *b, bool, bool) { memcpy(s_disk, b, 512); if (s_lost) memset(s_disk, 0xA5, 16); return read(a, n, nullptr); }
bool  readDone(bool &ok) { if (!s_end) return false; s_end = false; ok = s_okRead; return true; }
}
namespace FatW {   /* every operation reads two blocks; append needs the file create() opened, as the real one */
static Res s_res;
static bool op() { s_opReads = 2; s_res = Res::NotFound; return true; }
void init(uint8_t *, uint16_t) {}
void unmount() { s_unmounts++; s_open = false; }
bool stat(const char *, const char *) { return op(); }
bool read(const char *, const char *, uint32_t, uint8_t *, uint32_t) { return op(); }
bool create(const char *, const char *) { op(); s_open = true; s_res = Res::Ok; return true; }
bool append(const uint8_t *, uint32_t) { op(); s_res = Res::Ok; if (!s_open) { s_opReads = 0; s_res = Res::Bad; } return true; }
bool remove(const char *, const char *) { return op(); }
bool move(const char *, const char *, const char *) { return op(); }
bool mkdir(const char *) { return op(); }
bool rmdir(const char *) { return op(); }
bool list(uint32_t, uint8_t *, uint32_t) { return op(); }
bool want(Io &io) { if (s_opReads == 0) return false; io = Io{s_wantWr, 0u, 1u, s_work}; if (s_wantWr) memset(s_work, 0x30 + s_opReads, 512); return true; }
void done(bool ok) { s_opReads = ok ? s_opReads - 1 : 0; if (!ok) { s_res = Res::IoError; s_open = false; } }
Res  result() { return s_opReads ? Res::Busy : s_res; }
uint32_t size() { return 0; }
uint32_t got() { return 0; }
uint8_t  dirMiss() { return 0; }
}
alignas(16) static uint8_t s_ring[245760];
namespace SdTest { bool running() { return false; } }
namespace SdSpill { bool xfer() { return false; } bool ringMine() { return true; } }
uint32_t millis() { return 0u; }
namespace Play { bool active() { return s_clip; } bool ringFree() { return !s_clip; } uint8_t *ring() { return s_ring; } }
namespace SdFonts { bool finished() { return true; } }
namespace SdFile { bool busy() { return false; } bool held() { return false; } }
namespace Panel { bool fileWaiting() { return false; } }

static void v3f()   /* one pass of the display core */
{
    if (s_card == S::Reading && --s_left <= 0) { s_card = S::Ready; s_end = true; }
    SdIo::task();
}

static uint32_t s_seen, s_rounds;   /* V5F's boot check: three card operations for each count */
static int      s_todo;
static void run(int n)
{
    while (n-- > 0) {
        v3f();
        if (s_io.seq != s_io.ack) continue;
        if (s_todo == 0 && s_io.cards != s_seen) { s_seen = s_io.cards; s_rounds++; s_todo = 3; }
        if (s_todo > 0) { s_todo--; s_io.op = 1u; s_io.seq = s_io.seq + 1u; }
    }
}

static uint8_t op(uint8_t o)   /* one request of an upload, to its answer */
{
    s_io.op = o; s_io.len = 512u; s_io.seq = s_io.seq + 1u;
    for (int i = 0; i < 200 && s_io.ack != s_io.seq; i++) v3f();
    return s_io.res;
}

static void clip(int blocks)   /* a clip reads the card between two requests */
{
    s_clip = true;
    for (int i = 0; i < blocks; i++) {
        bool ok;
        (void)SdCard::read(0u, 1u, nullptr);
        while (s_card == S::Reading) v3f();
        (void)SdCard::readDone(ok);
    }
    s_clip = false;
}

static int s_bad;
static void is(const char *what, uint32_t got, uint32_t want)
{
    printf("%s transfer %d passes, %s: %u, expected %u\n", got == want ? "ok  " : "FAIL", s_len, what, got, want);
    s_bad += got != want;
}

int main()
{
    for (s_len = 1; s_len <= 7; s_len += 3) {
        const uint32_t c0 = s_io.cards, r0 = s_rounds;
        s_card = S::Init;                    run(20);
        is("card still starting, new cards", s_io.cards - c0, 0u);
        s_card = S::Ready;                   run(5000);
        is("card ready, new cards", s_io.cards - c0, 1u);
        is("boot checks", s_rounds - r0, 1u);
        clip(100);                           run(50);
        is("after 100 clip reads, new cards", s_io.cards - c0, 1u);
        s_card = S::NoCard;                  run(20);
        s_card = S::Init;                    run(20);
        s_card = S::Ready;                   run(5000);
        is("card out and in, new cards", s_io.cards - c0, 2u);
        is("boot checks", s_rounds - r0, 2u);
        (void)SdCard::read(0u, 1u, nullptr); v3f();   /* card pulled during a read, back after its setup */
        s_card = S::NoCard; s_end = true; s_okRead = false; run(5);
        s_card = S::Init;                    run(20);
        s_card = S::Ready; s_okRead = true; s_end = false;  run(5000);
        is("out during a read, back, new cards", s_io.cards - c0, 3u);
        s_io.op = 1u; s_io.seq = s_io.seq + 1u; v3f(); /* the same during the web server's own read */
        s_card = S::Failed; s_end = true; s_okRead = false; run(5);
        s_card = S::Init;                    run(20);
        s_card = S::Ready; s_okRead = true; s_end = false;  run(5000);
        is("failed in an own read, back, new cards", s_io.cards - c0, 4u);

        is("upload: create", op(3u), 1u);
        is("upload: append", op(4u), 1u);
        const int u0 = s_unmounts;
        clip(20);
        is("volume let go by a clip", (uint32_t)(s_unmounts - u0), 0u);
        is("upload: append after the clip", op(4u), 1u);
        s_card = S::NoCard;                  for (int i = 0; i < 5; i++) v3f();
        is("volume let go when the card is out", (uint32_t)(s_unmounts - u0), 1u);

        s_card = S::Ready;                   run(50);
        s_wantWr = true;
        is("block written and read back", op(3u), 1u);
        is("  not counted as a failure", s_io.failMiss, 0u);
        s_lost = true;
        const uint32_t f0 = s_io.fails, e0 = s_io.ioErrors;
        is("card kept another block: append", op(4u), 5u);
        is("  counted as a failure", s_io.fails - f0, 1u);
        is("  counted as a transfer error", s_io.ioErrors - e0, 1u);
        is("  reason: read back differs", s_io.failMiss, 3u);
        s_lost = s_wantWr = false;

        /* the card is out: a request has it set up once, waits for that, and is told the truth */
        for (int k = 0; k < 3; k++) {
            const S end = k == 0 ? S::NoCard : k == 1 ? S::Failed : S::Ready;
            s_card = k == 1 ? S::Failed : S::NoCard;
            for (int i = 0; i < 5; i++) v3f();
            const int n0 = s_setups;
            s_io.op = 1u; s_io.seq = s_io.seq + 1u;
            for (int i = 0; i < 30; i++) v3f();
            is("card out, asked: setups", (uint32_t)(s_setups - n0), 1u);
            is("  waits for the setup", s_io.ack != s_io.seq && s_io.state == Mbox::kSdIoQueued && s_io.why == Mbox::kSdWaitCard, 1u);
            s_card = end;
            for (int i = 0; i < 100; i++) v3f();
            is("  answered", s_io.ack == s_io.seq, 1u);
            is("  no card / transfer error / the file's own answer", s_io.res, k == 0 ? 7u : k == 1 ? 5u : 2u);
            is("  no more setups", (uint32_t)(s_setups - n0), 1u);
        }
        s_seen = s_io.cards; s_todo = 0;
        s_io.failMiss = 0u;
    }
    printf("%s\n", s_bad ? "sdio_test FAIL" : "sdio_test PASS");
    return s_bad ? 1 : 0;
}
