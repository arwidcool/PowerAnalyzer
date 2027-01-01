/*
 * spillfile_test.cpp - v3f/SdFile.cpp and v3f/SdSpill.cpp together: a file is asked for (front panel update, BATT.TXT of the battery page) while
 * the sample stream still has chunks in its waiting line on the card. The file waits until the line has given the clip ring back, and the
 * line can only end when it gets its chunks from the card: each must let the other go on. The same for a clip that was asked for.
 */
#pragma warning(disable : 4311 4302 4312 4505)
#include "v3f/SdSpill.cpp"   /* v3f/SdFile.cpp beside it: both have an s_busy of their own */
#include <cstdio>

using S = SdCard::State;
SharedMailbox g_mailbox;

static S    s_card = S::Ready;
static int  s_left;
static bool s_end;
static int  s_spillReads, s_fileReads;
alignas(16) static uint8_t s_ring[245760];

namespace SdCard {
State state() { return s_card; }
bool  again() { return false; }
bool  read(uint32_t lba, uint16_t, uint8_t *) { if (s_card != S::Ready) return false; (lba >= 1000u ? s_spillReads : s_fileReads)++; s_card = S::Reading; s_left = 3; return true; }
bool  write(uint32_t, uint16_t, const uint8_t *, bool, bool) { return false; }
bool  readDone(bool &ok) { if (!s_end) return false; s_end = false; ok = true; return true; }
uint16_t written() { return 0; }
}
namespace Fat32 {   /* a file of two blocks on a card with room for the line */
static int s_step; static bool s_asked;
void begin(const char *, uint8_t *, uint32_t, uint8_t *, uint16_t) { s_step = 2; s_asked = false; }
bool want(Read &r) { if (s_asked || s_step == 0) return false; s_asked = true; r = {5u, 1u, s_ring}; return true; }
void done(bool) { s_asked = false; s_step--; }
Status status() { return s_step ? Status::Busy : Status::Done; }
uint32_t size() { return 1024u; }
bool tail(uint32_t, Tail &t) { t = {1000u, 2000u, 0u, 64u}; return true; }
}
namespace SdTest { bool running() { return false; } }
namespace SdIo { bool busy() { return false; } bool xfer() { return false; } }
static bool s_clip;   /* a clip was asked for: v3f/Play waits while the ring is lent (hold) */
namespace Play { bool active() { return s_clip; } bool waits() { return s_clip; } bool ringFree() { return !s_clip; } uint8_t *ring() { return s_ring; } }
namespace SdFonts { bool finished() { return true; } }

static void v3f()   /* one pass of the display core, in the order of v3f/main.cpp */
{
    SdSpill::lend(!s_clip && !SdFile::held());
    if (s_card == S::Reading && --s_left <= 0) { s_card = S::Ready; s_end = true; }
    SdFile::task();
    SdSpill::task();
}

static int s_bad;
static void is(const char *what, uint32_t got, uint32_t want)
{
    printf("%s %s: %u, expected %u\n", got == want ? "ok  " : "FAIL", what, got, want);
    s_bad += got != want;
}

static void chunk(uint32_t k)   /* net/Spill asks for one chunk */
{
    s_x.write = 0u; s_x.slot = k; s_x.buf = 0u; s_x.n = 1u; s_x.seq = s_x.seq + 1u;
}

int main()
{

    for (int local = 0; local < 3; local++) {
        s_clip = false;
        for (int i = 0; i < 20; i++) v3f();
        is("the card has room for the line", s_x.slots != 0u, 1u);
        is("the ring is lent", s_x.ram != 0u, 1u);
        s_x.used = 1u;                       /* the PC is away: the line is in use, two chunks of it lie on the card only */
        const int r0 = s_spillReads;
        int       left = 2, pass = 0;
        bool      asked = false;
        s_clip = local == 2;
        is("file asked for", local == 2 ? 1u : local ? SdFile::load("BATT    TXT", 1024u) : SdFile::start("PANEL   BIN", 1024u), 1u);
        for (; pass < 500 && (left != 0 || SdFile::busy()); pass++) {
            v3f();
            if (left != 0 && s_x.seq == s_x.ack) {
                left -= asked ? 1 : 0;
                asked = left != 0;
                if (left != 0) chunk((uint32_t)left);
                else s_x.used = 0u;           /* all sent: the ring goes back */
            }
        }
        is("chunks still to come from the card", (uint32_t)left, 0u);
        is("chunk reads", (uint32_t)(s_spillReads - r0), 2u);
        is("file still waiting", SdFile::busy(), 0u);
        if (s_clip) continue;
        const uint8_t *d; uint32_t n = 0;
        if (local) is("file read", SdFile::loaded(d, n), Mbox::kFileReady);
        else { is("file read", g_mailbox.disp.file_state, Mbox::kFileReady); SdFile::release(); }
    }
    printf("%s\n", s_bad ? "SPILLFILE FAIL" : "SPILLFILE PASS");
    return s_bad ? 1 : 0;
}
