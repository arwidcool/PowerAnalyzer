/*
 * calcut_test.cpp - power lost, or a write that fails, in the middle of saving the calibration: the real board/Cal.cpp and board/Store.cpp on
 * a memory of 4 KB, cut at every page of the seven records. After the restart the unit has the old calibration or the new one, never a mix.
 */
#define CALUNIT_EEPROM
#include "calunit.h"

static uint8_t  g_rom[CFG_EEPROM_BYTES];
static uint32_t g_pages, g_cut = 0xFFFFFFFFu;   /* pages written; no write lands from this one on */
static bool     g_half;                         /* the page of the cut lands in part */
static bool     g_fails;                        /* the memory says so: no power cut, a write without an answer */
namespace Eeprom {
static DoneFn s_f; static uint8_t *s_to; static const uint8_t *s_from; static uint16_t s_at, s_n;
bool busy() { return s_f != nullptr; }
bool read(uint16_t a, uint8_t *b, uint16_t n, DoneFn f, void *) { if (s_f) return false; s_f = f; s_to = b; s_from = nullptr; s_at = a; s_n = n; return true; }
bool write(uint16_t a, const uint8_t *b, uint16_t n, DoneFn f, void *) { if (s_f) return false; s_f = f; s_from = b; s_at = a; s_n = n; return true; }
bool probe(DoneFn, void *) { return false; }
void cmd(uint8_t, char **) {}
void task()
{
    if (!s_f) return;
    bool ok = true;
    if (!s_from) memcpy(s_to, g_rom + s_at, s_n);
    else for (uint16_t k = 0u; k < s_n && ok; k = (uint16_t)(k + CFG_EEPROM_PAGE)) {
        const uint16_t n = (uint16_t)(s_n - k < (int)CFG_EEPROM_PAGE ? s_n - k : (int)CFG_EEPROM_PAGE);
        if (g_pages < g_cut) memcpy(g_rom + s_at + k, s_from + k, n);
        else { if (g_half && g_pages == g_cut) memcpy(g_rom + s_at + k, s_from + k, n / 2u); ok = !g_fails; }
        g_pages++;
    }
    const DoneFn f = s_f;
    s_f = nullptr;
    f(ok, nullptr);
}
}

static int g_bad;
static void check(bool ok, const char *f, ...)
{
    va_list a;
    va_start(a, f);
    printf("%s  ", ok ? "PASS" : "FAIL");
    vprintf(f, a);
    puts("");
    fflush(stdout);
    va_end(a);
    g_bad += ok ? 0 : 1;
}
static std::vector<uint8_t> image() { std::vector<uint8_t> v; for (uint32_t k = 0u; const uint8_t *b = Cal::image(k); k++) v.push_back(*b); return v; }
static void boot() { g_cut = 0xFFFFFFFFu; (void)Cal::begin(); wait(300u); if (!s_calDone) { puts("FAIL  the start hangs"); g_bad++; } }
static void change(int k)   /* something in every record */
{
    Cal::gain(1u, 3000 + k);
    s_d.vset.dg += 50000 + k; s_d.ldo.dg += 40000; s_vt.of = s_d.vset; s_lt.of = s_d.ldo;
    s_vt.uv[9]++; s_at.uv[9]++; s_lt.uv[9]++; s_ct.nf[1]++; s_zf.f[3]++; s_za.a[3]++;
    derive();
    s_unsaved = true;
}
static uint32_t save() { const uint32_t p = g_pages; const char *no = Cal::guideSave(0u); wait(300u); if (no) printf("      save: %s\n", no); return g_pages - p; }
static uint16_t tag(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }

int main()
{
    memset(g_rom, 0xFF, sizeof(g_rom));
    boot();
    g_u.dac = {0.003, 4e-3, 6e-3, 0.3}; g_u.slow = {0.002, 1e-3, 3e-3, 1.1}; g_u.fast = {-0.004, -3e-3, 4e-3, 2.0};
    benchTables();
    s_ct.n = CapLogic::kNf; s_za.n = s_d.zlN; derive();
    s_unsaved = true;
    (void)save(); change(0); (void)save();
    const std::vector<uint8_t> a = image();
    boot();
    check(image() == a && s_vtOn && s_ltOn && s_atOn && s_ctOn && s_zaOn, "saved and read again, every table on");
    std::vector<uint8_t> rom(g_rom, g_rom + sizeof(g_rom));
    change(1);
    const uint32_t n = save();
    const std::vector<uint8_t> b = image();
    boot();
    check(image() == b && a != b, "a save is %u pages", n);

    /* at every page, whole and half, as a power cut and as a write that fails */
    uint32_t mix[3] = {}, off[3] = {}, olds = 0u, news = 0u, after = 0u, twice = 0u;
    for (int how = 0; how < 3; how++) for (uint32_t cut = 0u; cut <= n; cut++) {
        memcpy(g_rom, rom.data(), sizeof(g_rom));
        boot();
        change(1);
        g_half = how == 1; g_fails = how == 2;
        g_cut = g_pages + cut;
        (void)save();
        if (how == 2) { g_cut = 0xFFFFFFFFu; if (Cal::saveFailed()) { (void)Cal::guideAbort(); wait(300u); } }
        else boot();
        std::vector<uint8_t> is = image();
        mix[how] += is != a && is != b;
        off[how] += !(s_vtOn && s_ltOn && s_atOn && s_ctOn && s_zfOn && s_zaOn);
        olds += is == a; news += is == b;
        /* cut once more in the next save, then a whole one */
        change(2);
        g_cut = g_pages + cut / 2u; (void)save(); boot();
        twice += image() != is;
        change(3); (void)save();
        is = image(); boot();
        after += image() != is;
    }
    check(mix[0] == 0u && off[0] == 0u, "power cut between two pages: %u of %u left a mix, %u a table that is off", mix[0], n + 1u, off[0]);
    check(mix[1] == 0u && off[1] == 0u, "power cut in a page: %u of %u a mix, %u a table that is off", mix[1], n + 1u, off[1]);
    check(mix[2] == 0u && off[2] == 0u, "a write that fails: %u of %u a mix, %u a table that is off", mix[2], n + 1u, off[2]);
    uint32_t again = 0u;   /* a write that fails, then the next try cut */
    for (uint32_t cut = 0u; cut < n; cut += 3u) for (uint32_t cut2 = 0u; cut2 <= n; cut2 += 2u) {
        memcpy(g_rom, rom.data(), sizeof(g_rom)); boot(); change(1);
        g_half = false; g_fails = true; g_cut = g_pages + cut; (void)save();
        g_fails = false; g_cut = g_pages + cut2; (void)save(); boot();
        const std::vector<uint8_t> is = image();
        again += is != a && is != b;
    }
    check(again == 0u, "a write that fails and the next try cut: %u a mix", again);
    check(twice == 0u && after == 0u, "cut in the save after it too: %u not as before; the whole save after that: %u not read back", twice, after);
    check(olds != 0u && news != 0u, "%u times the old one, %u times the new one", olds, news);

    /* a unit without the owner's tables: capacitor and arches never measured, saved as not in use */
    memcpy(g_rom, rom.data(), sizeof(g_rom)); boot();
    s_ct.n = 0u; s_za.n = 0u; derive(); s_unsaved = true; (void)save(); boot();
    const std::vector<uint8_t> e = image(), rom2(g_rom, g_rom + sizeof(g_rom));
    uint32_t bare = 0u;
    for (uint32_t cut = 0u; cut < n; cut++) {
        memcpy(g_rom, rom2.data(), sizeof(g_rom)); boot(); change(1);
        const std::vector<uint8_t> f = image();
        g_half = g_fails = false; g_cut = g_pages + cut; (void)save(); boot();
        bare += image() != e && image() != f;
    }
    check(bare == 0u, "the same with two tables not in use: %u of %u a mix", bare, n);

    /* firmware without the mark: it writes the main record first and keeps what it finds in `pad`. Its saves are never taken back */
    memcpy(g_rom, rom.data(), sizeof(g_rom));
    boot();
    uint32_t wrong = 0u;
    for (int k = 0; k < 600; k++) {
        const uint16_t at = s_rec.addr[s_rec.next ^ 1u];
        const uint16_t pad = tag(g_rom + at + 16u + offsetof(Data, pad));
        change(k);
        s_d.pad = k % 2 ? pad : 0u;
        const auto plain = [](Store::Rec &r) { (void)Store::save(r, nullptr); while (Store::busy()) { Eeprom::task(); Store::task(); } };
        plain(s_rec);
        for (const Tab &t : kTab) plain(*t.rec);
        s_d.pad = 0u;
        const std::vector<uint8_t> is = image();
        boot();
        s_d.pad = 0u;
        wrong += image() != is;
    }
    check(wrong == 0u, "600 saves of an older firmware: %u taken back", wrong);
    /* the newest main record gone bad later: the whole old calibration */
    memcpy(g_rom, rom.data(), sizeof(g_rom)); boot(); change(1); (void)save();
    g_rom[s_rec.addr[s_rec.next ^ 1u] + 40u] ^= 1u;
    boot();
    check(image() == a, "the newest main record damaged: the whole calibration before it");
    puts(g_bad ? "CALCUT FAIL" : "CALCUT PASS");
    return g_bad != 0;
}
