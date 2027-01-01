// fwupdate_test.cpp - net/FwUpdate on a pretend card, flash, panel and loader.
//   fwupdate_test <file.pafw> <firmware.pau>            every case; the .pafw is a real one (tools/fw_file.py)
//   fwupdate_test <file.pafw> <firmware.pau> <out>      that flash with an older firmware in it, no test
//   fwupdate_test stage <file.pafw> <flash in> <out>    what the firmware leaves in flash before its restart, for loader_sim boot
//   fwupdate_test after <flash> <what the loader noted> the start after it: prints how it ended
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "board_config.h"
#include "boot_map.h"
#include "fw_file.h"
#include "fw_state.h"
#include "net/FwUpdate.h"
#include "net/WebStore.h"
#include "net/WebUpdate.h"
#include "panel_crc.h"

typedef std::vector<uint8_t> Bytes;
static int g_ok, g_bad;
#define CHECK(c, ...) do { if (c) g_ok++; else { g_bad++; printf("  FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

namespace WebUpdate { bool booting() { return false; } }

// ---------------------------------------------------------------- the unit
static std::map<std::string, Bytes> g_card;
static bool     g_noCard;
static uint8_t  g_buf[CFG_WEB_IO_BYTES];
static WebStore::Req g_req;
static int      g_wait;
static Bytes    g_flash(960 * 1024, 0xFF);
static uint32_t g_ms, g_restart, g_ops, g_cutOp, g_badOp, g_erases;
static bool     g_cut;
static const char *g_blocked, *g_unwell;
static int      g_panel;        // 0 idle, >0 passes left
static uint8_t  g_panelEnd = 1;
static Bytes    g_panelGot;
static bool     g_panelBusy;

static bool pStart(const WebStore::Req &r) { g_req = r; g_wait = 2; return true; }
static WebStore::Res pPoll(uint32_t &size, uint32_t &got)
{
    using WebStore::Op; using WebStore::Res;
    if (g_wait-- > 0) return Res::Busy;
    size = got = 0;
    if (g_noCard) return Res::NoCard;
    const std::string n(g_req.name, 11);
    const auto it = g_card.find(n);
    switch (g_req.op) {
    case Op::Create: g_card[n].clear(); return Res::Ok;
    case Op::Append: { CHECK(it != g_card.end(), "append to nothing"); auto &f = g_card[n]; f.insert(f.end(), g_buf, g_buf + g_req.len); return Res::Ok; }
    case Op::Remove: return g_card.erase(n) ? Res::Ok : Res::NotFound;
    case Op::Read: {
        if (it == g_card.end()) return Res::NotFound;
        CHECK((g_req.off & 511) == 0, "read offset %u", g_req.off);
        size = (uint32_t)it->second.size();
        uint32_t k = g_req.off < size ? size - g_req.off : 0;
        k = k < g_req.len ? k : g_req.len;
        memset(g_buf, 0xA5, sizeof(g_buf));   // the rest of the last block
        memcpy(g_buf, it->second.data() + (k ? g_req.off : 0), k);
        got = (k + 511) & ~511u;
        return Res::Ok;
    }
    default: return Res::Bad;
    }
}
static const WebStore::Port g_port = {pStart, pPoll, g_buf, sizeof(g_buf), nullptr, nullptr, nullptr};

static bool op(uint32_t a)
{
    CHECK(a >= BOOT_STATE_ADDR && a < BOOT_LDR2_ADDR + BOOT_SECTOR, "flash %05x written by the firmware", a);
    g_ops++;
    if (g_ops == g_cutOp) g_cut = true;
    return g_ops != g_badOp;
}
static bool fErase(uint32_t a)
{
    const bool ok = op(a);
    g_erases++;
    for (uint32_t i = 0; i < BOOT_SECTOR / 4; i++) { uint32_t v = g_cut && rand() % 2 ? 0x12345678u : FwState::kBlank; memcpy(&g_flash[a + 4 * i], &v, 4); }
    return ok;
}
static bool fProgram(uint32_t a, const void *p)
{
    CHECK((a & 255) == 0, "page address");
    for (uint32_t i = 0; i < 64; i++) { uint32_t v; memcpy(&v, &g_flash[a + 4 * i], 4); CHECK(v == FwState::kBlank, "page %05x written twice", a); if (v != FwState::kBlank) break; }
    const bool ok = op(a);
    memcpy(&g_flash[a], p, 256);
    if (g_cut) for (uint32_t i = 0; i < 256; i++) if (rand() % 2) g_flash[a + i] = (uint8_t)rand();
    if (!ok) g_flash[a + 5] ^= 1;
    return ok;
}
static int g_cleared;
static void clearRun() { g_cleared++; if (g_blocked && !strcmp(g_blocked, "Calibration running.")) { g_blocked = nullptr; } }
static const char *blocked() { return g_blocked; }
static const char *unwell() { return g_unwell; }
static bool g_still = true;   // the display core is out of the flash
static bool still() { return g_still; }
static bool g_settled = true;   // every setting is saved
static bool settled() { return g_settled; }
static void restart(uint32_t r) { g_restart = r; }
static int      g_starts;       // times the panel got a file
static Bytes    g_badFw;        // firmware the panel does not start
static bool     g_dead;         // it answers nothing at all
static Bytes    g_runs;         // what the panel runs in the end, empty = nothing
static bool panelStart()
{
    if (g_panelBusy) return false;
    g_starts++;
    g_panelGot = g_card[CFG_PANEL_FILE_NAME];
    g_panel = 50;
    return true;
}
static uint8_t panelState(const char *&why, uint8_t &pct)
{
    if (g_panel > 0) { g_panel--; pct = (uint8_t)(100 - 2 * g_panel); return g_panel > 20 ? FwUpdate::kPanelCopy : g_panel > 10 ? FwUpdate::kPanelRestart : FwUpdate::kPanelTrial; }
    why = "no answer";
    if (g_dead || g_panelEnd != 1) { if (g_panelEnd != FwUpdate::kPanelUntouched) g_runs.clear(); return g_panelEnd != 1 ? g_panelEnd : FwUpdate::kPanelFailed; }
    if (g_panelGot == g_badFw) { g_runs.clear(); return FwUpdate::kPanelFailed; }
    g_runs = g_panelGot;
    return FwUpdate::kPanelDone;
}
static void panelVersion(char o[8]) { strcpy(o, "0.1"); }
static uint32_t ms() { return g_ms; }

static void boot(uint32_t note = 2u << 4, bool dual = true)
{
    WebStore::give(WebStore::kFwWho);
    g_restart = 0; g_cut = false; g_cutOp = g_badOp = 0; g_ops = 0;
    FwUpdate::Port p = {ms, g_flash.data(), dual, fErase, fProgram, blocked, unwell, settled, restart, panelStart, panelState, "0.1.0+test", panelVersion, note};
    p.clear = clearRun; p.still = still;
    FwUpdate::begin(p);
}
// until the job is over, a cut or a restart. Returns the passes
static int run(int max = 400000)
{
    int n = 0;
    while (n < max && FwUpdate::busy() && !g_cut && g_restart == 0) { FwUpdate::task(); g_ms += n % 3 == 0; n++; }
    CHECK(n < max, "never ends, stage %d", (int)FwUpdate::stage());
    return n;
}
static std::string err() { return FwUpdate::now().error; }
static uint32_t crcOf(const uint8_t *p, size_t n) { return PanelCrc::words(PanelCrc::kInit, p, (uint32_t)n / 4); }
static uint32_t checkOf(const uint8_t *p) { uint32_t s = 0; for (uint32_t i = 0; i < BOOT_SECTOR; i += 4) s += *(const uint32_t *)(p + i); return crcOf(p, BOOT_SECTOR) + s; }
static const FwState::Head &head() { return *(const FwState::Head *)&g_flash[BOOT_STATE_ADDR]; }
static FwState::Log logNow() { return FwState::readLog((const uint32_t *)&g_flash[BOOT_STATE_ADDR]); }
static void addLog(uint32_t e) { const uint32_t p = logNow().free; for (int i = 0; i < 64; i++) { uint32_t v = FwState::kLog | e; memcpy(&g_flash[BOOT_STATE_ADDR + p * 256 + 4 * i], &v, 4); } }

static const char kFw[] = "FW      PAF", kFlag[] = "FWPANEL FLG";
static Bytes g_paf, g_oldFlash;
static const FwFile::Part *part(const Bytes &f, uint32_t kind) { auto h = (const FwFile::Head *)f.data(); for (uint32_t i = 0; i < h->parts; i++) if (h->part[i].kind == kind) return &h->part[i]; return nullptr; }
static void fixHead(Bytes &f) { auto h = (FwFile::Head *)f.data(); h->crc = crcOf(f.data(), 508); }

static void fresh() { g_flash = g_oldFlash; g_card.clear(); g_card[kFw] = g_paf; g_blocked = g_unwell = nullptr; g_noCard = false; g_panelEnd = 1; g_panelBusy = false; g_panel = 0; g_panelGot.clear(); boot(); run(); }
static bool ready() { CHECK(FwUpdate::check() == nullptr, "check refused"); run(); return FwUpdate::stage() == FwUpdate::Stage::Ready; }

// what the loader finds: the area it would swap to, checked against the file
static bool staged(bool say)
{
    const FwState::Head &h = head();
    if (h.magic != FwState::kMagic || h.crc != crcOf((const uint8_t *)&h, 252)) return false;
    const uint32_t *t = (const uint32_t *)&g_flash[BOOT_STATE_ADDR + 256];
    bool ok = h.tableCrc == crcOf((const uint8_t *)t, 512);
    const FwFile::Part *v3 = part(g_paf, FwFile::kV3f), *v5 = part(g_paf, FwFile::kV5f);
    for (uint32_t k = 0; k < h.v3Sectors + h.v5Sectors; k++) {
        const uint8_t *s = &g_flash[BOOT_STAGE_ADDR + k * BOOT_SECTOR];
        ok = ok && t[k] == checkOf(s) && t[BOOT_STAGE_SECTORS + k] == checkOf(&g_flash[FwState::sectorAddr(h.v3Sectors, k)]);
        ok = ok && (t[k] == t[BOOT_STAGE_SECTORS + k]) == (memcmp(s, &g_flash[FwState::sectorAddr(h.v3Sectors, k)], BOOT_SECTOR) == 0);
        const FwFile::Part *p = k < h.v3Sectors ? v3 : v5;
        const uint32_t o = (k < h.v3Sectors ? k : k - h.v3Sectors) * BOOT_SECTOR;
        for (uint32_t i = 0; i < BOOT_SECTOR; i++) ok = ok && s[i] == (o + i < p->bytes ? g_paf[p->off + o + i] : 0xFF);
    }
    const FwFile::Part *pc = part(g_paf, FwFile::kPics);
    ok = ok && memcmp(&g_flash[BOOT_STATE_ADDR + FwState::kPicsAt], &g_paf[pc->off], pc->bytes) == 0 && logNow().bits == 0 && logNow().free == FwState::kLogFirst;
    if (say) CHECK(ok, "staging area");
    return ok;
}

static void files()
{
    printf("damaged files\n");
    fresh();
    CHECK(ready(), "a good file: %s", err().c_str());
    const auto refuse = [](const Bytes &f, const char *want, const char *what) {
        g_card[kFw] = f;
        const uint32_t e = g_erases, o = g_ops;
        const bool r = ready();
        CHECK(!r && g_erases == e && g_ops == o, "%s: taken", what);
        CHECK(want == nullptr || err() == want, "%s: '%s'", what, err().c_str());
        CHECK(FwUpdate::start(3) != nullptr, "%s: started", what);
    };
    Bytes f = g_paf; f[0] = 'X'; refuse(f, "Not a firmware file.", "magic");
    f = g_paf; strcpy(((FwFile::Head *)f.data())->board, "OTHER"); fixHead(f); refuse(f, "File is for another board.", "board");
    f = g_paf; ((FwFile::Head *)f.data())->format = 2; fixHead(f); refuse(f, "File too new for this firmware.", "format");
    f = g_paf; f.push_back(0); refuse(f, "File cut short.", "too long");
    f = Bytes(300, 'P'); refuse(f, "Not a firmware file.", "300 bytes");
    f.clear(); refuse(f, "Not a firmware file.", "empty");
    g_card.erase(kFw); CHECK(!ready() && err() == "File not on the card.", "no file: %s", err().c_str());
    g_noCard = true; CHECK(!ready() && err() == "No SD card.", "no card: %s", err().c_str()); g_noCard = false;
    srand(1);
    for (int i = 0; i < 60; i++) { f = g_paf; f.resize(1 + ((size_t)rand() << 12 ^ rand()) % (g_paf.size() - 1)); refuse(f, nullptr, "cut"); }
    for (int i = 0; i < 1500; i++) { f = g_paf; f[rand() % 512] ^= 1 << rand() % 8; refuse(f, nullptr, "one bit of the head"); }
    // the head's own fields wrong with a right CRC: made by a bad tool or by hand
    for (int i = 0; i < 4000; i++) {
        f = g_paf;
        auto h = (FwFile::Head *)f.data();
        FwFile::Part &p = h->part[rand() % h->parts];
        const uint32_t v[] = {0u, 1u, 0xFFFFFFFFu, 0x80000000u, (uint32_t)rand(), 0xFFFFFE00u, 512u};
        uint32_t *w[] = {&p.kind, &p.off, &p.bytes, &p.crc, &h->parts, &h->fileBytes};
        uint32_t *at = w[rand() % 6]; const uint32_t was = *at;
        *at = v[rand() % 7];
        if (*at == was) continue;
        fixHead(f);
        g_card[kFw] = f;
        const uint32_t e = g_erases;
        const bool r = ready();
        // fewer parts can still be a whole file: then it lists only what is there
        CHECK(g_erases == e && (!r || at == w[4]), "a wrong field was taken");
    }
    for (int i = 0; i < 100; i++) {   // one bit of the data
        const FwFile::Part *p = &((FwFile::Head *)g_paf.data())->part[i % 5];
        f = g_paf; f[p->off + ((size_t)rand() << 12 ^ rand()) % p->bytes] ^= 1 << rand() % 8;
        refuse(f, "File damaged.", "one bit of a part");
    }
    const FwFile::Part *p3 = part(g_paf, FwFile::kV5f);
    f = g_paf; ((FwFile::Head *)f.data())->part[p3 - ((FwFile::Head *)g_paf.data())->part].kind = 9; fixHead(f); refuse(f, "File damaged.", "unknown part");
}

static void refusals()
{
    printf("refusals\n");
    fresh();
    CHECK(FwUpdate::start(1) != nullptr, "start without a check");
    CHECK(ready(), "ready");
    g_blocked = "Output is on.";
    CHECK(FwUpdate::start(3) != nullptr && g_ops == 0 && FwUpdate::back() != nullptr, "started with the output on");
    g_blocked = nullptr;
    // a calibration ends for the update (owner 12-28)
    fresh(); CHECK(ready(), "ready");
    g_blocked = "Calibration running."; g_cleared = 0;
    CHECK(FwUpdate::start(1) == nullptr && g_cleared == 1, "a calibration holds the update up");
    fresh(); CHECK(ready(), "ready");
    for (int w : {0, 5, 6, 7, 200}) CHECK(FwUpdate::start((uint8_t)w) != nullptr, "what %u", w);
    boot(0x20, false); run(); CHECK(ready(), "ready"); CHECK(std::string(FwUpdate::start(1)) == "Flash too small." && g_ops == 0, "480 KB");
    fresh(); CHECK(ready(), "ready");
    CHECK(FwUpdate::start(1) == nullptr, "start"); CHECK(FwUpdate::start(1) != nullptr && FwUpdate::check() != nullptr, "two at once");
    CHECK(FwUpdate::holds() != nullptr, "the output may go on during an update");
    // the output came on between the start and the end: no restart
    while (FwUpdate::stage() != FwUpdate::Stage::Restart) { FwUpdate::task(); g_ms++; }
    g_blocked = "Output is on."; run();
    CHECK(g_restart == 0 && FwUpdate::stage() == FwUpdate::Stage::Failed && !staged(false), "restart with the output on");
}

static void mainUpdate()
{
    printf("main board\n");
    fresh(); CHECK(ready(), "ready");
    CHECK(FwUpdate::start(3) == nullptr, "start");
    const int passes = run();
    CHECK(g_restart == BOOT_REQ_START, "no restart: %s", err().c_str());
    staged(true);
    CHECK(memcmp(g_flash.data(), g_oldFlash.data(), BOOT_STATE_ADDR) == 0 && memcmp(&g_flash[BOOT_LDR2_ADDR], &g_oldFlash[BOOT_LDR2_ADDR], BOOT_SECTOR) == 0, "running firmware touched");
    CHECK(g_card.count(kFlag) == 1, "no panel flag");
    CHECK(std::string(head().newVer).size() > 5 && std::string(head().oldVer).size() > 5, "versions '%s' '%s'", head().newVer, head().oldVer);
    const uint32_t ops = g_ops;
    printf("  %u flash operations, %d passes\n", ops, passes);
    const Bytes good = g_flash;
    const auto flag = g_card[kFlag];

    // a cut at any flash operation: the next start is a normal one, or the staging is whole
    int whole = 0, none = 0;
    for (int k = 0; k < 260; k++) {
        srand(100 + k);
        fresh(); CHECK(ready(), "ready"); CHECK(FwUpdate::start(3) == nullptr, "start");
        g_ops = 0; g_cutOp = k < 40 ? k + 1 : k < 80 ? ops - (k - 40) : 1 + ((uint32_t)rand() * 7919u) % ops;
        run();
        CHECK(g_cut, "no cut at %u", g_cutOp);
        CHECK(memcmp(g_flash.data(), g_oldFlash.data(), BOOT_STATE_ADDR) == 0, "running firmware touched");
        if (staged(false)) { whole++; continue; }
        CHECK(!(head().magic == FwState::kMagic && head().crc == crcOf((const uint8_t *)&head(), 252)), "a half staging looks whole");
        none++;
        boot(); run();
        CHECK(FwUpdate::stage() == FwUpdate::Stage::Idle && g_card.count(kFlag) == 0 && g_panelGot.empty(), "after a cut: %s, stage %d", err().c_str(), (int)FwUpdate::stage());
        CHECK(ready() && FwUpdate::start(3) == nullptr, "again after a cut"); run(); CHECK(g_restart == BOOT_REQ_START && staged(false), "again after a cut: %s", err().c_str());
    }
    printf("  260 cuts: %d before the end (old firmware, the next try works), %d after it\n", none, whole);
    for (int k = 0; k < 40; k++) {   // the flash does not take a page
        fresh(); CHECK(ready(), "ready"); CHECK(FwUpdate::start(1) == nullptr, "start");
        g_ops = 0; g_badOp = 1 + rand() % ops; run();
        CHECK(g_restart == 0 && FwUpdate::stage() == FwUpdate::Stage::Failed && err().find("Flash error") == 0 && !staged(false), "bad flash: %s", err().c_str());
        CHECK(FwUpdate::holds() == nullptr, "output held after a failure");
    }
    // the card pulled, or another file in its place
    for (int k = 0; k < 30; k++) {
        fresh(); CHECK(ready(), "ready"); CHECK(FwUpdate::start(3) == nullptr, "start");
        const uint32_t at = 1 + rand() % (ops - 60);
        while (g_ops < at) FwUpdate::task();
        if (k & 1) g_noCard = true; else for (size_t i = 512; i < g_card[kFw].size(); i++) g_card[kFw][i] ^= 0x20;
        run();
        CHECK(g_restart == 0 && FwUpdate::stage() == FwUpdate::Stage::Failed && !staged(false), "card %s: %s", k & 1 ? "pulled" : "changed", err().c_str());
    }

    printf("after the restart\n");
    const auto started = [&](std::initializer_list<uint32_t> log, uint32_t note = 2u << 4) {
        fresh(); g_flash = good; g_card[kFlag] = flag;
        if (log.size() && *(log.end() - 1) < FwState::kBackDone) { const FwFile::Part *a = part(g_paf, FwFile::kV3f), *b = part(g_paf, FwFile::kV5f); memcpy(&g_flash[BOOT_REC_ADDR], &g_paf[a->off], a->bytes); memcpy(&g_flash[BOOT_V5F_ADDR], &g_paf[b->off], b->bytes); }
        for (uint32_t e : log) addLog(e);
        boot(note);
    };
    using FwUpdate::Stage;
    started({FwState::kDone, FwState::kTry});
    const uint32_t t = g_ms;
    for (int i = 0; i < 100; i++) { FwUpdate::task(); }
    CHECK(FwUpdate::stage() == Stage::Trial && FwUpdate::holds() != nullptr && !logNow().has(FwState::kGood), "no trial");
    while (FwUpdate::stage() == Stage::Trial) { FwUpdate::task(); g_ms++; }
    CHECK(g_ms - t >= CFG_FW_TRIAL_MS && logNow().has(FwState::kGood), "confirmed too early");
    run();
    CHECK(FwUpdate::stage() == Stage::Done && g_card.count(kFlag) == 0, "panel: %s", err().c_str());
    const FwFile::Part *pp = part(g_paf, FwFile::kPanel);
    CHECK(g_panelGot.size() == pp->bytes && memcmp(g_panelGot.data(), &g_paf[pp->off], pp->bytes) == 0, "the panel got something else");
    CHECK(std::string(FwUpdate::status()).find("\"back\":\"0") != std::string::npos, "no way back: %s", FwUpdate::status());
    FwUpdate::seen(); CHECK(FwUpdate::stage() == Stage::Idle, "seen");
    // the way back: not one write while the display core still reads flash, and no restart before the settings are saved
    g_still = g_settled = false; g_ops = 0;
    CHECK(FwUpdate::back() == nullptr, "back");
    for (int i = 0; i < 3000; i++) { FwUpdate::task(); g_ms++; }
    CHECK(g_ops == 0 && g_restart == 0 && FwUpdate::holds() != nullptr && FwUpdate::busy(), "back: %u flash writes beside the display core, restart %x", g_ops, g_restart);
    g_still = true;
    for (int i = 0; i < 1000; i++) { FwUpdate::task(); g_ms++; }
    CHECK(g_restart == 0, "back: restart before the settings are saved");
    g_settled = true; run();
    CHECK(g_restart == BOOT_REQ_START && logNow().has(FwState::kBackAsked), "back: %s", err().c_str());

    started({FwState::kDone, FwState::kTry}); g_unwell = "Display core silent.";
    while (FwUpdate::busy()) { FwUpdate::task(); g_ms++; }
    CHECK(FwUpdate::stage() == Stage::Failed && !logNow().has(FwState::kGood) && g_panelGot.empty() && g_card.count(kFlag), "unwell but confirmed: %s", err().c_str());
    {   // "Try again" on the page: the firmware before stays kept, or the failing one would be in both places
        const FwState::Head was = head();
        CHECK(FwUpdate::check() == nullptr, "check after a failed trial"); run();
        CHECK(FwUpdate::stage() == Stage::Ready && FwUpdate::start(FwUpdate::kMain | FwUpdate::kPanel) != nullptr, "another update while the new firmware is not confirmed");
        run();
        CHECK(memcmp(&was, &g_flash[BOOT_STATE_ADDR], sizeof(was)) == 0 && g_restart == 0, "the firmware before is gone");
    }

    for (uint32_t why : {FwState::kBackNoStart, FwState::kBackFlash, FwState::kBackDamaged, FwState::kBackAsked}) {
        started({FwState::kDone, FwState::kTry, why, FwState::kBackDone}); run();
        CHECK(FwUpdate::stage() == (why == FwState::kBackAsked ? Stage::Done : Stage::Failed) && g_panelGot.empty() && g_card.count(kFlag) == 0, "back %u: %s", why, err().c_str());
        printf("  %s\n", err().empty() ? "(asked)" : err().c_str());
        boot(); run(); CHECK(FwUpdate::stage() == Stage::Idle, "told twice");
        CHECK(FwUpdate::back() != nullptr, "back twice");
    }
    // the card is not there at the start, and comes never: nothing hangs
    started({FwState::kDone, FwState::kTry}); g_noCard = true; run(); CHECK(FwUpdate::stage() == Stage::Done && logNow().has(FwState::kGood), "no card: %s", err().c_str());
}

static void panel()
{
    printf("front panel alone\n");
    using FwUpdate::Stage;
    fresh(); CHECK(ready() && FwUpdate::start(2) == nullptr, "start"); run();
    CHECK(FwUpdate::stage() == Stage::Done && g_ops == 0 && g_panelGot.size() == part(g_paf, FwFile::kPanel)->bytes && !g_card.count(kFlag), "%s", err().c_str());
    fresh(); g_panelEnd = 2; CHECK(ready() && FwUpdate::start(2) == nullptr, "start"); run();
    CHECK(FwUpdate::stage() == Stage::Failed && err() == "Front panel: no answer" && !g_card.count(kFlag), "%s", err().c_str());
    fresh(); g_panelBusy = true; CHECK(ready() && FwUpdate::start(2) == nullptr, "start"); run(); CHECK(FwUpdate::stage() == Stage::Failed, "busy panel link");
    CHECK(err() == "Front panel busy." && !g_card.count(kFlag), "busy: '%s', flag left %d", err().c_str(), (int)g_card.count(kFlag));
    g_panelBusy = false; boot(); run(); CHECK(FwUpdate::stage() == Stage::Idle && g_panelGot.empty(), "told as failed, and the next start installs it unasked");
    // a power cut while the main update writes the flag: an empty one, nothing kept, the panel untouched
    fresh(); g_card[kFlag] = Bytes(); boot(); run();
    CHECK(FwUpdate::stage() == Stage::Idle && err().empty() && !g_card.count(kFlag) && g_panelGot.empty(), "an empty flag and nothing kept: '%s', stage %d", err().c_str(), (int)FwUpdate::stage());
    // a power cut at any pass: the next start goes on
    fresh(); CHECK(ready() && FwUpdate::start(2) == nullptr, "start"); const int all = run();
    int on = 0;
    for (int k = 0; k < 200; k++) {
        fresh(); CHECK(ready() && FwUpdate::start(2) == nullptr, "start");
        for (int i = rand() % all; i > 0; i--) { FwUpdate::task(); g_ms++; }
        const bool flag = g_card.count(kFlag) && g_card[kFlag].size() == sizeof(FwFile::Part) + 8;
        if (g_card.count(kFlag) && !flag) continue;   // cut in the flag itself: below
        g_panelGot.clear(); g_panel = 0;
        boot(); run();
        CHECK(FwUpdate::stage() == (flag ? Stage::Done : Stage::Idle) && !g_card.count(kFlag) && g_panelGot.empty() == !flag, "cut: %s, stage %d", err().c_str(), (int)FwUpdate::stage());
        on += flag;
    }
    printf("  200 cuts: %d went on by themselves, the others had not begun\n", on);
    // as the main board: bad firmware, and the one before comes back
    const FwFile::Part *np = part(g_paf, FwFile::kPanel);
    const Bytes nu(&g_paf[np->off], &g_paf[np->off] + np->bytes); Bytes old(41236); for (auto &x : old) x = (uint8_t)rand();
    const char *kBack = "New firmware did not start. The old one is back.";
    const auto set = [&](bool bad, bool kept) { fresh(); g_badFw = bad ? nu : Bytes{1}; g_dead = false; g_starts = 0; g_runs = old; g_card.erase("PANELOLDBIN"); if (kept) g_card[CFG_PANEL_FILE_NAME] = old; CHECK(ready() && FwUpdate::start(2) == nullptr, "start"); };
    set(false, true); int seen = 0;
    while (FwUpdate::busy()) { FwUpdate::task(); g_ms++; if (!strcmp(FwUpdate::now().what, "panel")) seen |= 1 << (int)FwUpdate::stage(); }
    CHECK((seen & (1 << (int)Stage::Panel | 1 << (int)Stage::Restart | 1 << (int)Stage::Trial)) == (1 << (int)Stage::Panel | 1 << (int)Stage::Restart | 1 << (int)Stage::Trial), "steps shown %x", seen);
    CHECK(FwUpdate::stage() == Stage::Done && g_runs == nu && g_card["PANELOLDBIN"] == old && g_starts == 1 && !g_card.count(kFlag), "good: %s", err().c_str());
    set(true, true); const int allBad = run();
    CHECK(FwUpdate::stage() == Stage::Failed && err() == kBack && g_runs == old && g_card[CFG_PANEL_FILE_NAME] == old && g_starts == 2 && !g_card.count(kFlag), "bad: %s", err().c_str());
    set(true, false); run(); CHECK(FwUpdate::stage() == Stage::Failed && err() == "Front panel: no answer" && g_starts == 1 && !g_card.count(kFlag), "bad, nothing kept: %s", err().c_str());
    set(true, true); g_dead = true; run(); CHECK(FwUpdate::stage() == Stage::Failed && g_card.count(kFlag) && g_card["PANELOLDBIN"] == old, "the panel says nothing: %s", err().c_str());
    g_dead = false; boot(); run(); CHECK(FwUpdate::stage() == Stage::Failed && err() == kBack && g_runs == old && !g_card.count(kFlag), "the next start puts it back: %s", err().c_str());
    set(true, true); g_panelEnd = FwUpdate::kPanelUntouched; run(); CHECK(FwUpdate::stage() == Stage::Failed && g_runs == old && g_starts == 1, "not begun: nothing goes back");
    CHECK(g_card[CFG_PANEL_FILE_NAME] == old && !g_card.count(kFlag), "not begun: PANEL.BIN is not what the panel runs");
    g_panelEnd = 1; CHECK(ready() && FwUpdate::start(2) == nullptr, "start"); run(); CHECK(err() == kBack && g_runs == old, "not begun, tried again with bad firmware: %s", err().c_str());
    set(true, true); g_panelBusy = true; run(); g_panelBusy = false; CHECK(ready() && FwUpdate::start(2) == nullptr, "start"); run(); CHECK(err() == kBack && g_runs == old, "busy, tried again with bad firmware: %s", err().c_str());
    set(true, true); g_dead = true; run(); g_dead = false; g_panelBusy = true; for (int k = 0; k < 6; k++) { boot(); run(); CHECK(err() == "Front panel busy." && g_card.count(kFlag), "busy on the way back: given up after %d", k); }
    g_panelBusy = false; boot(); run(); CHECK(err() == kBack && g_runs == old && !g_card.count(kFlag), "busy on the way back, then not: %s", err().c_str());
    for (int k = 0; k < 400; k++) {   // power cuts at any pass, bad and good firmware: never a panel without firmware in the end
        const bool bad = k & 1; set(bad, true);
        for (int i = rand() % allBad; i > 0; i--) { FwUpdate::task(); g_ms++; }
        const bool half = g_card.count(kFlag) && g_card[kFlag].empty(), flag = g_card.count(kFlag) && !half, touched = g_starts != 0;
        g_panel = 0; g_panelGot.clear(); if (touched && g_card.count(kFlag)) g_runs.clear();
        boot(); run();
        CHECK(g_runs == (bad || half ? old : flag || touched ? nu : old), "cut %d: runs %zu B, %s, flag %d touched %d", k, g_runs.size(), err().c_str(), flag, touched);
        CHECK(!g_card.count(kFlag) || !flag, "cut %d: flag left", k);
    }
    Bytes shortFlag; fresh(); g_badFw = Bytes{1}; g_runs = old; g_starts = 0; g_card[CFG_PANEL_FILE_NAME] = old;
    CHECK(ready() && FwUpdate::start(2) == nullptr, "start"); while (!g_card.count(kFlag) || g_card[kFlag].size() < 12) { FwUpdate::task(); g_ms++; }
    g_card[kFlag].resize(sizeof(FwFile::Part) + 4); boot(); run(); CHECK(FwUpdate::stage() == Stage::Done && g_runs == nu, "a flag of 0.1.102: %s", err().c_str());
    printf("  new front panel firmware: good, bad, dead, 400 cuts: the panel always has one that runs\n");
}

static void loader()
{
    printf("loader\n");
    using FwUpdate::Stage;
    fresh(); CHECK(ready() && FwUpdate::start(4) == nullptr, "start"); run();
    const FwFile::Part *l = part(g_paf, FwFile::kLoader);
    CHECK(g_restart == BOOT_REQ_LDR2 && memcmp(&g_flash[BOOT_LDR2_ADDR], &g_paf[l->off], l->bytes) == 0, "%s", err().c_str());
    CHECK(memcmp(g_flash.data(), g_oldFlash.data(), BOOT_LDR2_ADDR) == 0, "something else written");
    const uint32_t ops = g_ops;
    const Bytes in = g_flash;
    boot(2u << 4 | 3u); run();
    uint32_t w; memcpy(&w, &g_flash[BOOT_LDR2_OK_ADDR], 4);
    CHECK(FwUpdate::stage() == Stage::Done && w == *(uint32_t *)&g_flash[BOOT_LDR2_ADDR], "confirm: %s", err().c_str());
    g_flash = in; g_unwell = "x"; boot(2u << 4 | 3u); while (FwUpdate::busy()) { FwUpdate::task(); g_ms++; }
    CHECK(FwUpdate::stage() == Stage::Failed && *(uint32_t *)&g_flash[BOOT_LDR2_OK_ADDR] == FwState::kBlank, "confirmed though unwell");
    g_unwell = nullptr; g_flash = in; g_still = false; boot(2u << 4 | 3u); for (int i = 0; i < 20000; i++) { FwUpdate::task(); g_ms++; }   // the display core still reads flash: not one write
    CHECK(FwUpdate::busy() && *(uint32_t *)&g_flash[BOOT_LDR2_OK_ADDR] == FwState::kBlank, "confirmed beside the display core");
    g_still = true; run(); CHECK(FwUpdate::stage() == Stage::Done && *(uint32_t *)&g_flash[BOOT_LDR2_OK_ADDR] == w, "not confirmed after it");
    for (uint32_t k = 1; k <= ops; k++) {
        fresh(); CHECK(ready() && FwUpdate::start(4) == nullptr, "start"); g_ops = 0; g_cutOp = k; run();
        const uint8_t *h = &g_flash[BOOT_LDR2_ADDR];
        const uint32_t n = *(const uint32_t *)(h + 8);
        const bool whole = *(const uint32_t *)(h + 4) == BOOT_LDR_MAGIC && n <= BOOT_LDR2_CODE && *(const uint32_t *)h == crcOf(h + 4, 252 + n);
        CHECK(!whole || memcmp(h, &g_paf[l->off], l->bytes) == 0, "cut at %u: a half loader looks whole", k);
    }
    printf("  a cut at each of its %u flash operations\n", ops);
}

static void json()
{
    fresh(); CHECK(ready(), "ready");
    g_blocked = "Front panel update running.";
    const std::string s = FwUpdate::status();
    int q = 0; for (char c : s) q += c == '"';
    CHECK(s.front() == '{' && s.back() == '}' && q % 2 == 0 && s.size() < CFG_FW_STATUS - 60, "%zu B: %s", s.size(), s.c_str());
    printf("status, %zu B: %s\n", s.size(), s.c_str());
}

static Bytes slurp(const char *p) { Bytes b; if (FILE *f = fopen(p, "rb")) { fseek(f, 0, SEEK_END); b.resize(ftell(f)); fseek(f, 0, SEEK_SET); (void)!fread(b.data(), 1, b.size(), f); fclose(f); } else { printf("no %s\n", p); exit(2); } return b; }

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    WebStore::attach(&g_port);
    if (argc >= 5 && !strcmp(argv[1], "stage")) {
        g_paf = slurp(argv[2]); g_oldFlash = slurp(argv[3]); fresh();
        CHECK(ready() && FwUpdate::start(1) == nullptr, "start: %s", err().c_str()); run();
        CHECK(g_restart == BOOT_REQ_START, "%s", err().c_str());
        FILE *f = fopen(argv[4], "wb"); fwrite(g_flash.data(), 1, g_flash.size(), f); fclose(f);
        printf("staged %s over %s\n", head().newVer, head().oldVer);
        return g_bad != 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "after")) {
        g_flash = slurp(argv[2]); boot((uint32_t)strtoul(argv[3], nullptr, 0)); run();
        printf("stage %s, error '%s', back '%s'\n", FwUpdate::now().stage, err().c_str(), FwUpdate::status());
        return 0;
    }
    if (argc < 3) return 2;
    g_paf = slurp(argv[1]);
    const Bytes pau = slurp(argv[2]);
    g_oldFlash.assign(960 * 1024, 0);
    for (size_t i = 0; i < g_oldFlash.size() / 4; i++) memcpy(&g_oldFlash[4 * i], &FwState::kBlank, 4);
    const uint32_t n3 = 256 + *(const uint32_t *)&pau[4];
    memcpy(&g_oldFlash[BOOT_REC_ADDR], pau.data(), n3);
    memcpy(&g_oldFlash[BOOT_V5F_ADDR], &pau[n3], pau.size() - n3);
    {   // the firmware that runs is another one than the file's
        uint32_t *const r = (uint32_t *)&g_oldFlash[BOOT_REC_ADDR];
        g_oldFlash[BOOT_V5F_ADDR + 4000] ^= 0x55;
        r[4] = crcOf(&g_oldFlash[BOOT_V5F_ADDR], r[3]);
        r[BOOT_REC_WORDS - 1] = crcOf((const uint8_t *)r, 4 * (BOOT_REC_WORDS - 1));
    }
    if (argc >= 4) { FILE *f = fopen(argv[3], "wb"); fwrite(g_oldFlash.data(), 1, g_oldFlash.size(), f); fclose(f); return 0; }   // for 'stage'
    json(); files(); refusals(); mainUpdate(); panel(); loader();
    printf("%s: %d checks, %d failed\n", g_bad ? "FWUPDATE TEST FAIL" : "FWUPDATE TEST PASS", g_ok, g_bad);
    return g_bad != 0;
}
