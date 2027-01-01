// BATT.TXT from the card as V3F reads it: the real v3f/SdFile.cpp, v3f/Fat32.cpp and display/BattFile.h on a model card.
// No card, a card without the file, a damaged file, a read error, a card put back, and the panel update's own use.
//   cl /I test\stub\battcard /I include /I src test\battcard_test.cpp
#pragma warning(disable : 4311 4302 4505)
#define CH32H417
#define Core_V3F
#include "v3f/Fat32.cpp"
#include "v3f/SdFile.cpp"

#include <cstdio>
#include <vector>

#include "battfile_make.h"
#include "display/BattFile.h"

SharedMailbox g_mailbox;

// ---- the card ----
static std::vector<uint8_t> g_disk;   // the whole card
static bool g_in = true, g_bad_read, g_play, g_web, g_fonts = true;
static SdCard::State g_state = SdCard::State::Ready;
static bool g_done, g_ok, g_line;     // g_line: the sample stream has the ring (v3f/SdSpill)
alignas(16) static uint8_t g_ring[240u * 1024u];

SdCard::State SdCard::state() { return g_state; }
bool SdCard::again()
{
    g_state = g_in ? SdCard::State::Ready : SdCard::State::NoCard;
    return g_in;
}
bool SdCard::read(uint32_t lba, uint16_t n, uint8_t *dst)
{
    if (g_state != SdCard::State::Ready) return false;
    g_ok = g_in && !g_bad_read && (size_t)(lba + n) * 512u <= g_disk.size();
    if (g_ok) memcpy(dst, &g_disk[(size_t)lba * 512u], (size_t)n * 512u);
    g_done = true;
    return true;
}
bool SdCard::readDone(bool &ok)
{
    if (!g_done) return false;
    g_done = false;
    ok = g_ok;
    return true;
}
bool     Play::active() { return g_play; }
bool     Play::ringFree() { return !g_play; }
uint8_t *Play::ring() { return g_ring; }
bool     SdFonts::finished() { return g_fonts; }
bool     SdIo::busy() { return g_web; }
bool     SdSpill::ringMine() { return !g_line; }

// A whole-card FAT32 volume with one file (or none) in its root
static void p16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void p32(uint8_t *p, uint32_t v) { p16(p, v); p16(p + 2, v >> 16); }
static void card(const char *name, const std::vector<uint8_t> &file)
{
    const uint32_t clusters = 200u, fatSz = 4u, rsvd = 32u, data = rsvd + 2u * fatSz;
    g_disk.assign((size_t)(data + clusters) * 512u, 0);
    uint8_t *v = g_disk.data();
    v[0] = 0xEB; v[1] = 0x58; v[2] = 0x90;
    p16(v + 11, 512); v[13] = 1; p16(v + 14, rsvd); v[16] = 2; p32(v + 32, data + clusters); p32(v + 36, fatSz);
    p32(v + 44, 2); memcpy(v + 82, "FAT32   ", 8); v[510] = 0x55; v[511] = 0xAA;
    uint8_t *fat = &g_disk[rsvd * 512u];
    p32(fat, 0x0FFFFFF8u); p32(fat + 4, 0x0FFFFFFFu); p32(fat + 8, 0x0FFFFFFFu);
    if (name == nullptr) return;
    uint8_t *e = &g_disk[data * 512u];
    memcpy(e, name, 11); e[11] = 0x20; p16(e + 26, 10); p32(e + 28, (uint32_t)file.size());
    const uint32_t n = ((uint32_t)file.size() + 511u) / 512u;
    for (uint32_t i = 0; i < n; i++) {
        p32(fat + (10u + i) * 4u, i + 1u < n ? 11u + i : 0x0FFFFFFFu);
        const uint32_t len = (uint32_t)file.size() - i * 512u < 512u ? (uint32_t)file.size() - i * 512u : 512u;
        memcpy(&g_disk[(data + 8u + i) * 512u], &file[i * 512u], len);
    }
}

static int g_fail;
#define CHECK(x) do { if (!(x)) { g_fail++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

// V3F's loop: ask until accepted, then until done (v3f/Panel.cpp battCard)
static uint8_t fetch(uint8_t &types, int *passes = nullptr)
{
    static BattFile::Type t[BattFile::kMax];
    types = 0;
    if (!SdFile::load("BATT    TXT", BattFile::kBytes)) return 255;
    const uint8_t *d = nullptr;
    uint32_t n = 0;
    for (int i = 0; i < 1000; i++) {
        SdFile::task();
        const uint8_t st = SdFile::loaded(d, n);
        if (st != Mbox::kFileLoading) {
            if (st == Mbox::kFileReady) types = BattFile::parse(d, n, t, BattFile::kMax);
            if (passes) *passes = i + 1;
            return st;
        }
        CHECK(SdFile::held() && SdFile::busy());
    }
    return 254;
}

int main()
{
    const std::vector<uint8_t> good = battMake();
    uint8_t types = 0;
    int passes = 0;

    card("BATT    TXT", good);
    CHECK(fetch(types, &passes) == Mbox::kFileReady && types == 9);
    printf("good card: %u types, %d loop passes, %zu B\n", types, passes, good.size());
    CHECK(!SdFile::held() && !SdFile::busy() && g_mailbox.disp.file_state == Mbox::kFileNone);   // nothing told to V5F

    card("FONTS   BIN", good);
    CHECK(fetch(types) == Mbox::kFileNoFile);                       // an old card
    card(nullptr, good);
    CHECK(fetch(types) == Mbox::kFileNoFile);
    std::vector<uint8_t> bad = good; bad[200] ^= 4;
    card("BATT    TXT", bad);
    CHECK(fetch(types) == Mbox::kFileReady && types == 0);          // damaged: read, refused by the parser
    card("BATT    TXT", std::vector<uint8_t>(good.begin(), good.begin() + 700));
    CHECK(fetch(types) == Mbox::kFileReady && types == 0);          // cut short
    card("BATT    TXT", std::vector<uint8_t>(5000, ' '));
    CHECK(fetch(types) == Mbox::kFileTooBig);

    card("BATT    TXT", good);
    g_bad_read = true;
    CHECK(fetch(types) == Mbox::kFileReadError);
    g_bad_read = false;
    CHECK(fetch(types) == Mbox::kFileReady && types == 9);

    g_in = false; g_state = SdCard::State::NoCard;
    CHECK(fetch(types) == Mbox::kFileNoCard);
    g_in = true;                                                    // put back: set up again at the next ask
    CHECK(fetch(types) == Mbox::kFileReady && types == 9);
    g_in = false;                                                   // pulled with the card still "ready"
    CHECK(fetch(types) == Mbox::kFileReadError);
    g_in = true; g_state = SdCard::State::Failed;
    CHECK(fetch(types) == Mbox::kFileReady && types == 9);

    g_play = true;  CHECK(fetch(types) == 255); g_play = false;     // a clip, a web write, the fonts: asked again later
    g_web = true;   CHECK(fetch(types) == 255); g_web = false;
    g_fonts = false; CHECK(fetch(types) == 255); g_fonts = true;

    g_line = true;                                                  // the stream has the ring: nothing is written there until it gave it back
    memset(g_ring, 0x5A, sizeof g_ring);
    const uint8_t *d = nullptr;
    uint32_t       n = 0;
    CHECK(SdFile::load("BATT    TXT", BattFile::kBytes));
    for (int i = 0; i < 100; i++) SdFile::task();
    CHECK(SdFile::loaded(d, n) == Mbox::kFileLoading && SdFile::held());
    bool clean = true;
    for (const uint8_t b : g_ring) clean = clean && b == 0x5A;
    CHECK(clean);
    g_line = false;
    for (int i = 0; i < 100 && SdFile::busy(); i++) SdFile::task();
    CHECK(SdFile::loaded(d, n) == Mbox::kFileReady && n >= good.size() && memcmp(d, good.data(), good.size()) == 0);

    // The panel update's file lies in the ring until V5F takes it: not overwritten
    card("PANEL   BIN", good);
    CHECK(SdFile::start("PANEL   BIN", 0xE000u));
    for (int i = 0; i < 100 && SdFile::busy(); i++) SdFile::task();
    CHECK(g_mailbox.disp.file_state == Mbox::kFileReady && SdFile::held());
    CHECK(fetch(types) == 255 && memcmp(g_ring, good.data(), good.size()) == 0);
    SdFile::release();
    CHECK(!SdFile::held() && g_mailbox.disp.file_state == Mbox::kFileNone);
    CHECK(fetch(types) == Mbox::kFileNoFile);

    printf(g_fail ? "battcard_test: %d FAILED\n" : "battcard_test: all pass\n", g_fail);
    return g_fail ? 1 : 0;
}
