// sdwrite_test.cpp - uploads through the real chain net/WebUpdate -> v3f/SdIo (write-behind) -> v3f/FatW on a card image.
//   the update, power cut, card error and clip tests of web_test.cpp again, with SdIo in between
//   a clip or the panel file asked for in mid upload: it gets the card and the ring, the upload goes on after it
//   an error in a page is the answer of the next append and never of another file; the file is not reported stored
//   the RAM of a page never changes while the card reads it
//   time model of a 4 MB upload, before (every append answered from the card) and now
// Build: test/host_tests.bat.
#pragma warning(disable : 4311 4302 4505)
#define WEB_TEST_PARTS
#include "web_test.cpp"
#define CH32H417
#define Core_V3F
#include "v3f/SdIo.cpp"

SharedMailbox g_mailbox;

/* the card: a transfer takes s_len passes, or its time in the time model. The image changes at its end. */
static SdCard::State s_card = SdCard::State::Ready;
static bool     s_timed, s_end, s_endOk, s_clip, s_fileWaits, s_old, s_heldFile;
static uint32_t s_us, s_dataUs, s_doneUs, s_len = 1u, s_left, s_moved, s_singles, s_multis;
static FatW::Io s_tr;
static std::vector<uint8_t> s_copy;
alignas(16) static uint8_t s_ring[245760];

/* 2026-12-22 on the board: 60 KB in one command 1.7 MB/s, reads 14.9 MB/s. One block: fitted so that 'before' takes the
   measured 15.2 ms per 8 KB */
static constexpr uint32_t kUsBlock = 294u, kUsCmd = 200u, kUsSingle = 600u;

static bool transfer(bool wr, uint32_t lba, uint16_t n, uint8_t *b)
{
    if (s_card != SdCard::State::Ready) {
        return false;
    }
    s_tr   = {wr, lba, n, b};
    s_card = SdCard::State::Reading;
    s_left = s_len;
    s_end  = false;
    if (wr) {
        s_copy.assign(b, b + n * 512u);
        (n == 1u ? s_singles : s_multis)++;
    }
    s_dataUs = s_us + kUsCmd + n * 25u;
    s_doneUs = wr ? s_us + (n == 1u ? kUsSingle : kUsCmd + n * kUsBlock) : s_us + kUsCmd + n * 34u;
    return true;
}
static void cardStep()
{
    if (s_card != SdCard::State::Reading || (s_timed ? (int32_t)(s_us - s_doneUs) < 0 : --s_left != 0u)) {
        return;
    }
    if (s_tr.write) {
        s_moved += memcmp(s_copy.data(), s_tr.buf, s_copy.size()) != 0;
    }
    io(s_tr, s_endOk);
    s_end  = true;
    s_card = SdCard::State::Ready;
}

namespace SdCard {
State state() { return s_card; }
bool  again() { return false; }
bool  read(uint32_t a, uint16_t n, uint8_t *b) { return transfer(false, a, n, b); }
bool  write(uint32_t a, uint16_t n, const uint8_t *b, bool, bool) { return transfer(true, a, n, const_cast<uint8_t *>(b)); }
bool  readDone(bool &ok) { if (!s_end) return false; s_end = false; ok = s_endOk; return true; }
}
uint32_t millis() { return s_us / 1000u; }
namespace Play { bool active() { return s_clip; } bool ringFree() { return !s_clip; } uint8_t *ring() { return s_ring; } }
namespace SdFonts { bool finished() { return true; } }
namespace SdFile { bool busy() { return false; } bool held() { return s_heldFile; } }
namespace Panel { bool fileWaiting() { return s_fileWaits; } }
/* the sample stream has the ring now and then, and gives it back some passes after an upload asks (v3f/SdSpill) */
static uint32_t s_lentLeft, s_lentTaken;
static bool     s_lentUse;
namespace SdTest { bool running() { return false; } }
namespace SdSpill {
bool xfer() { return false; }
bool ringMine()
{
    if (!s_lentUse) {
        return true;
    }
    if (s_lentLeft == 0u) {
        s_lentTaken++;
        s_lentLeft = 40u;
    }
    return --s_lentLeft == 0u ? (s_lentUse = false, true) : false;
}
}

/* another card user as v3f/Play and v3f/SdFile: asked for at a pass, starts when SdIo is not busy, uses the ring */
static uint32_t s_pass, s_clipAt, s_clipLeft, s_clipRuns, s_ringLost;
static bool     s_clipOn;
static void other()
{
    if (s_clipAt != 0u && s_pass == s_clipAt) {
        (s_pass & 1u ? s_clip : s_fileWaits) = true;
        s_clipLeft = 40u;
    }
    if ((s_clip || s_fileWaits) && !s_clipOn && !SdIo::busy() && s_card == SdCard::State::Ready) {
        s_clipOn = true;
        s_clipRuns++;
        memset(s_ring, 0xC1, sizeof(s_ring));
    }
    if (s_clipOn && --s_clipLeft == 0u) {
        for (uint8_t b : s_ring) {
            if (b != 0xC1u) {
                s_ringLost++;
                break;
            }
        }
        s_clipOn = s_clip = s_fileWaits = false;
    }
}

static void v3f()
{
    s_pass++;
    cardStep();
    other();
    SdIo::task();
}

/* v5f/WebCard */
static uint32_t s_mySeq;
static bool ioStart(const WebStore::Req &r)
{
    if (s_io.ack != s_io.seq) {
        return false;
    }
    s_io.op   = (uint8_t)r.op;
    s_io.dir  = r.dir;
    s_io.dir2 = r.dir2;
    for (int i = 0; i < 11; i++) {
        s_io.name[i] = r.name[i];
    }
    s_io.off = s_old && r.op == WebStore::Op::Append ? 0u : r.off;
    s_io.len = r.len;
    s_io.seq = s_mySeq = s_io.seq + 1u;
    return true;
}
static WebStore::Res ioPoll(uint32_t &size, uint32_t &got)
{
    if (!s_timed) {
        v3f();
    }
    if (s_io.ack != s_mySeq) {
        return WebStore::Res::Busy;
    }
    size = s_io.size;
    got  = s_io.got;
    return (WebStore::Res)s_io.res;
}

static void reset()   /* V3F starts again */
{
    s_run = s_behind = s_xfer = s_mounted = s_ready = s_checking = s_differs = false;
    s_pageLen[0] = s_pageLen[1] = 0u;
    s_late = s_fill = 0u;
    s_card = SdCard::State::Ready;
    s_end  = false;
    s_clip = s_clipOn = s_fileWaits = false;
    SdIo::begin();
}

static void testOther()
{
    printf("a clip or the panel file in mid upload\n");
    const std::vector<uint8_t> clip = pattern(300000, 5);
    int bad = 0, runs = 0;
    for (uint32_t at = 20u; at < 420u; at += 3u) {
        Disk dk = format(2, 4000, true);
        g_disk  = &dk;
        boot();
        s_pass     = 0u;
        s_clipAt   = at;
        s_clipRuns = 0u;
        const uint16_t st = request(WebUpdate::Kind::Put, "INTRO.PAV", clip, 1460);
        s_clipAt = 0u;
        runs += (int)s_clipRuns;
        bad += st != 200u || !rootIs("INTRO   PAV", clip) || !fsck(dk).ok;
    }
    CHECK(bad == 0 && runs > 50, "%d uploads bad, the other user ran %d times", bad, runs);
    CHECK(s_ringLost == 0u, "the ring changed under its user %u times", s_ringLost);
    /* the panel firmware lies in the ring, V5F reads it: nothing goes there */
    Disk dk = format(2, 4000, true);
    g_disk  = &dk;
    boot();
    memset(s_ring, 0xC1, sizeof(s_ring));
    s_heldFile = true;
    CHECK(request(WebUpdate::Kind::Put, "INTRO.PAV", clip, 1460) == 200 && rootIs("INTRO   PAV", clip), "upload while the panel file is held");
    s_heldFile = false;
    bool same = true;
    for (uint8_t b : s_ring) {
        same = same && b == 0xC1u;
    }
    CHECK(same, "the held panel file is whole");
}

static WebStore::Res one(WebStore::Op op, const char *name, uint32_t off = 0u, uint32_t len = 0u)
{
    WebStore::Req r = {op, WebStore::kRoot, WebStore::kRoot, {}, off, len};
    memcpy(r.name, name, 11);
    ioStart(r);
    uint32_t s, g;
    WebStore::Res x = WebStore::Res::Busy;
    for (int k = 0; k < 100000 && x == WebStore::Res::Busy; k++) {
        x = ioPoll(s, g);
    }
    return x;
}

static void testLate()
{
    printf("an error after the answer\n");
    using O = WebStore::Op;
    using R = WebStore::Res;
    static const char A[] = "A       PAV", B[] = "B       PAV";
    Disk dk = format(2, 4000, true);
    g_disk  = &dk;
    boot();
    CHECK(one(O::Create, A) == R::Ok && one(O::Append, A, 8192u, 8192u) == R::Ok, "first piece taken");
    dk.budget = 0;   /* the card fails now */
    while (pending()) {
        v3f();
    }
    dk.cut    = false;
    dk.budget = -1;
    CHECK(one(O::Append, A, 8192u, 8192u) == R::IoError, "the next append says so");
    CHECK(one(O::Append, A, 0u, 100u) == R::IoError, "and the last one: never a file with a hole");
    CHECK(one(O::Create, B) == R::Ok && one(O::Append, B, 0u, 100u) == R::Ok, "another file is not told");
    /* the card goes while a page waits */
    CHECK(one(O::Create, A) == R::Ok && one(O::Append, A, 8192u, 8192u) == R::Ok, "taken");
    s_card  = SdCard::State::NoCard;   /* as SdCard: the transfer that runs ends with an error */
    s_end   = true;
    s_endOk = false;
    v3f();
    v3f();
    CHECK(!SdIo::busy(), "card out: nothing kept");
    s_card = SdCard::State::Ready;
    v3f();
    CHECK(one(O::Append, A, 0u, 100u) != R::Ok, "card back: the file is not reported stored");
    /* the order: a remove right behind a piece finds the file */
    CHECK(one(O::Create, A) == R::Ok && one(O::Append, A, 8192u, 8192u) == R::Ok && one(O::Remove, A) == R::Ok, "remove after a piece");
    const Check c = fsck(dk);
    CHECK(c.ok, "fsck: %s", c.why.c_str());
}

/* network: the client keeps the 2 KB receive ring full, rttUs after room was made. V5F pass 0.8 ms, V3F pass at each
   card interrupt and each 1 ms tick; the panel's interrupts wake V3F too: every 0.5 ms here */
static uint32_t timeModel(bool old, uint32_t rttUs, uint32_t bytes)
{
    Disk dk = format(2, 20000, true);
    g_disk  = &dk;
    boot();
    s_old     = old;
    s_timed   = true;
    s_singles = s_multis = 0u;
    const std::vector<uint8_t> f = pattern(bytes, 6);
    char nm[11];
    n83("INTRO.PAV", nm);
    WebUpdate::start(WebUpdate::Kind::Put, nm, bytes);
    std::vector<std::pair<uint32_t, uint32_t>> wire = {{s_us, CFG_WEB_RX}};
    uint32_t ring = 0u, sent = 0u, used = 0u, t0 = s_us, tEnd = 0u;
    for (; !WebUpdate::answered() && s_us - t0 < 200000000u; s_us += 100u) {
        g_ms = s_us / 1000u;
        const bool wasData = (int32_t)(s_us - s_dataUs) >= 0 && (int32_t)(s_us - s_dataUs) < 100;
        if (wasData || s_us % 500u == 0u) {
            v3f();
        }
        if (s_us % 800u != 0u) {
            continue;
        }
        while (!wire.empty() && (int32_t)(s_us - wire[0].first) >= 0) {
            const uint32_t k = bytes - sent < wire[0].second ? bytes - sent : wire[0].second;
            ring += k;
            sent += k;
            wire.erase(wire.begin());
        }
        const uint32_t k = ring != 0u ? WebUpdate::body(f.data() + used, ring) : 0u;
        if (k != 0u) {
            t0 = used == 0u ? s_us : t0;
            used += k;
            ring -= k;
            wire.push_back({s_us + rttUs, k});
        }
        if (used == bytes && tEnd == 0u && s_io.ack == s_io.seq) {
            tEnd = s_us;
        }
        WebUpdate::task();
    }
    const uint16_t st = WebUpdate::status();
    WebUpdate::taken();
    s_timed = s_old = false;
    const uint32_t ups = (tEnd - t0) / 1000u;
    CHECK(st == 200u && rootIs("INTRO   PAV", f) && fsck(dk).ok, "timed upload: answer %u", st);
    printf("  %s, network answer %4u us: %u KB in %u ms = %u KB/s, %.1f ms per 8 KB; %u single blocks, %u data commands\n",
           old ? "before" : "now   ", rttUs, bytes / 1024u, ups, (uint32_t)((uint64_t)bytes * 1000u / 1024u / ups),
           ups * 8192.0 / bytes, s_singles, s_multis);
    return ups;
}

int main()
{
    g_port   = {ioStart, ioPoll, s_io.buf, CFG_WEB_IO_BYTES};
    g_onBoot = reset;
    for (s_len = 1u; s_len <= 3u; s_len += 2u) {
        testUpdate();
        testPowerCut();
        testSwapStopped();
        testIdle();
        testPutClip();
        testOther();
        testLate();
    }
    printf("time model, 4 MB\n");
    for (uint32_t rtt : {300u, 1000u, 2000u}) {
        const uint32_t a = timeModel(true, rtt, 4u << 20), b = timeModel(false, rtt, 4u << 20);
        CHECK(b * 17u < a * 10u, "at least 1.7 times as fast: %u and %u ms", a, b);
    }
    CHECK(s_moved == 0u, "a buffer changed while the card read it: %u times", s_moved);
    printf("sdwrite_test: %d checks, %d failed\n%s\n", g_ok + g_bad, g_bad, g_bad ? "SDWRITE TEST FAIL" : "SDWRITE TEST PASS");
    return g_bad ? 1 : 0;
}
