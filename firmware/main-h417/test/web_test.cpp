// web_test.cpp - host test of the web app side of the firmware:
//   net/Hash        SHA-1, SHA-256 (FIPS 180-4 examples, pieces of every size), base64 (RFC 4648), the RFC 6455 key
//   v3f/FatW        FAT32 create, append, read, move, remove, mkdir, rmdir on images with 1, 8 and 64 blocks per
//                   cluster; read back by FatW and by the read-only v3f/Fat32; folder growth; full card;
//                   every image checked: no cluster in two files, chains match sizes, FAT copies equal, no leaks
//   net/WebUpdate   begin, file, commit, abort and the refusals; then a power cut at every block write of a whole
//                   update, a fresh start, boot(): the card must hold the old app or the new app, never a mix
//   net/WebStore    8.3 names and content types
// Build: test/host_tests.bat.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "net/Hash.h"
#include "net/CardOps.h"
#include "net/Http.h"
#include "net/WebStore.h"
#include "net/WebUpdate.h"
#include "v3f/Fat32.h"
#include "v3f/FatW.h"

#include "board_config.h"

static int g_bad, g_ok;
#define CHECK(c, ...)                         \
    do {                                      \
        if (!(c)) {                           \
            g_bad++;                          \
            printf("  FAIL ");                \
            printf(__VA_ARGS__);              \
            printf("\n");                     \
        } else {                              \
            g_ok++;                           \
        }                                     \
    } while (0)

static std::string hexs(const uint8_t *d, size_t n)
{
    char b[200];
    Hash::hex(d, n, b);
    return b;
}

// ---------------------------------------------------------------- hashes

static std::string sha1s(const std::string &m, size_t piece)
{
    Hash::Sha1 c;
    Hash::sha1Begin(c);
    for (size_t i = 0; i < m.size(); i += piece) {
        Hash::sha1Add(c, m.data() + i, m.size() - i < piece ? m.size() - i : piece);
    }
    uint8_t o[20];
    Hash::sha1End(c, o);
    return hexs(o, 20);
}

static std::string sha256s(const std::string &m, size_t piece)
{
    Hash::Sha256 c;
    Hash::sha256Begin(c);
    for (size_t i = 0; i < m.size(); i += piece) {
        Hash::sha256Add(c, m.data() + i, m.size() - i < piece ? m.size() - i : piece);
    }
    uint8_t o[32];
    Hash::sha256End(c, o);
    return hexs(o, 32);
}

static void testHash()
{
    printf("hashes\n");
    const std::string q448 = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    const std::string mil(1000000, 'a');
    const size_t pieces[] = {1, 3, 55, 56, 63, 64, 65, 127, 1000, 4096};
    struct V { const std::string *m; const char *s1, *s256; };
    const std::string e = "", abc = "abc";
    const V v[] = {
        {&e, "da39a3ee5e6b4b0d3255bfef95601890afd80709", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"},
        {&abc, "a9993e364706816aba3e25717850c26c9cd0d89d", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"},
        {&q448, "84983e441c3bd26ebaae4aa1f95129e5e54670f1", "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"},
        {&mil, "34aa973cd4c4daa4f61eeb2bdbad27316534016f", "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"},
    };
    for (const V &x : v) {
        for (size_t p : pieces) {
            if (x.m->size() > 100000 && p < 55) {
                continue;
            }
            CHECK(sha1s(*x.m, p) == x.s1, "sha1 len %zu piece %zu", x.m->size(), p);
            CHECK(sha256s(*x.m, p) == x.s256, "sha256 len %zu piece %zu", x.m->size(), p);
        }
    }
    const char *b64[][2] = {{"", ""}, {"f", "Zg=="}, {"fo", "Zm8="}, {"foo", "Zm9v"}, {"foob", "Zm9vYg=="},
                            {"fooba", "Zm9vYmE="}, {"foobar", "Zm9vYmFy"}};
    for (auto &b : b64) {
        char o[16];
        Hash::base64((const uint8_t *)b[0], strlen(b[0]), o);
        CHECK(strcmp(o, b[1]) == 0, "base64 %s -> %s", b[0], o);
    }
    // RFC 6455 section 1.3
    Hash::Sha1 c;
    Hash::sha1Begin(c);
    const char *key = "dGhlIHNhbXBsZSBub25jZQ==", *guid = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    Hash::sha1Add(c, key, strlen(key));
    Hash::sha1Add(c, guid, strlen(guid));
    uint8_t d[20];
    Hash::sha1End(c, d);
    char acc[32];
    Hash::base64(d, 20, acc);
    CHECK(strcmp(acc, "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") == 0, "RFC 6455 accept key %s", acc);
    uint8_t u[32];
    CHECK(Hash::unhex32("BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD", u) &&
              hexs(u, 32) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "unhex32");
    CHECK(!Hash::unhex32("zz7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", u), "unhex32 refuses");
}

static void testNames()
{
    printf("8.3 names\n");
    char n[11], t[16];
    CHECK(WebStore::name83("app.js", 6, n) && memcmp(n, "APP     JS ", 11) == 0, "app.js");
    CHECK(WebStore::name83("INDEX.HTM", 9, n) && memcmp(n, "INDEX   HTM", 11) == 0, "INDEX.HTM");
    CHECK(WebStore::name83("PA.VER", 6, n) && strcmp(WebStore::type83(n), "application/json") == 0, "PA.VER type");
    CHECK(WebStore::name83("engine.wsm", 10, n) && strcmp(WebStore::type83(n), "application/wasm") == 0, "wasm type");
    CHECK(WebStore::name83("FONTS.BIN", 9, n) && WebStore::type83(n) == nullptr, "FONTS.BIN is not served");
    CHECK(!WebStore::name83("toolongname.js", 14, n), "9 characters refused");
    CHECK(!WebStore::name83("a.json", 6, n), "4-character extension refused");
    CHECK(!WebStore::name83("UPD/A.JS", 8, n), "folder refused");
    CHECK(!WebStore::name83("..", 2, n) && !WebStore::name83("", 0, n) && !WebStore::name83(".js", 3, n), "empty names refused");
    CHECK(!WebStore::name83("a.b.c", 5, n), "two dots refused");
    CHECK(WebStore::name83("README", 6, n) && memcmp(n, "README     ", 11) == 0, "no extension");
    WebStore::text83("BAR400  WF2", t);
    CHECK(strcmp(t, "BAR400.WF2") == 0, "text83");
}

// ---------------------------------------------------------------- FAT32 image

struct Disk {
    std::vector<uint8_t> d;
    long  writes = 0, budget = -1;   // budget: block writes left before the power cut (-1 = none)
    bool  cut = false;
    long  lose = -1;                  // this block write is lost with no error (-1 = none)
    uint8_t *sec(uint32_t lba) { return &d[(size_t)lba * 512u]; }
};

static void p16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void p32(uint8_t *p, uint32_t v) { p16(p, v); p16(p + 2, v >> 16); }
static uint32_t g32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint32_t g16(const uint8_t *p) { return p[0] | (p[1] << 8); }

static Disk format(uint32_t spc, uint32_t clusters, bool mbr)
{
    Disk dk;
    const uint32_t vol = mbr ? 2048u : 0u, rsvd = 32u, fatSz = (clusters + 2u + 127u) / 128u;
    const uint32_t tot = rsvd + 2u * fatSz + clusters * spc;
    dk.d.assign((size_t)(vol + tot) * 512u, 0xA5);   // never-written blocks are not zero
    for (uint32_t s = vol; s < vol + rsvd + 2u * fatSz + spc; s++) {
        memset(dk.sec(s), 0, 512);
    }
    if (mbr) {
        memset(dk.sec(0), 0, 512);
        uint8_t *m = dk.sec(0);
        m[446 + 4] = 0x0C;
        p32(m + 446 + 8, vol);
        p32(m + 446 + 12, tot);
        m[510] = 0x55; m[511] = 0xAA;
    }
    uint8_t *v = dk.sec(vol);
    v[0] = 0xEB; v[1] = 0x58; v[2] = 0x90;
    p16(v + 11, 512); v[13] = (uint8_t)spc; p16(v + 14, rsvd); v[16] = 2; p32(v + 32, tot); p32(v + 36, fatSz);
    p32(v + 44, 2); p16(v + 48, 1); memcpy(v + 82, "FAT32   ", 8); v[510] = 0x55; v[511] = 0xAA;
    uint8_t *fs = dk.sec(vol + 1);
    p32(fs, 0x41615252u); p32(fs + 484, 0x61417272u); p32(fs + 488, clusters - 1u); p32(fs + 492, 3u);
    fs[510] = 0x55; fs[511] = 0xAA;
    for (uint32_t k = 0; k < 2u; k++) {
        uint8_t *f = dk.sec(vol + rsvd + k * fatSz);
        p32(f, 0x0FFFFFF8u); p32(f + 4, 0x0FFFFFFFu); p32(f + 8, 0x0FFFFFFFu);   // root = cluster 2
    }
    return dk;
}

static Disk *g_disk;
alignas(16) static uint8_t g_work[FatW::kWork];

static void io(FatW::Io &r, bool &ok)
{
    Disk &dk = *g_disk;
    ok = (size_t)(r.lba + r.n) * 512u <= dk.d.size() && r.n != 0u;
    if (!ok) {
        return;
    }
    if (!r.write) {
        memcpy(r.buf, dk.sec(r.lba), r.n * 512u);
        return;
    }
    for (uint32_t k = 0; k < r.n; k++) {   // block by block: a cut may fall inside a multi-block write
        if (dk.budget == 0) {
            dk.cut = true;
        }
        if (dk.cut) {
            ok = false;   // the card is gone: nothing written from here on
            return;
        }
        if (dk.writes != dk.lose) {
            memcpy(dk.sec(r.lba + k), r.buf + k * 512u, 512);
        }
        dk.writes++;
        if (dk.budget > 0) {
            dk.budget--;
        }
    }
}

static FatW::Res runFat()
{
    FatW::Io r;
    for (int guard = 0; guard < 10000000; guard++) {
        const FatW::Res res = FatW::result();
        if (res != FatW::Res::Busy) {
            return res;
        }
        if (FatW::want(r)) {
            bool ok;
            io(r, ok);
            FatW::done(ok);
        }
    }
    return FatW::Res::Bad;
}

static const char *UPD = "UPD        ";

static std::vector<uint8_t> pattern(uint32_t n, uint32_t seed)
{
    std::vector<uint8_t> v(n);
    uint32_t x = seed * 2654435761u + 1u;
    for (uint32_t i = 0; i < n; i++) {
        x = x * 1103515245u + 12345u;
        v[i] = (uint8_t)(x >> 16);
    }
    return v;
}

alignas(16) static uint8_t g_buf[CFG_WEB_IO_BYTES];

static FatW::Res writeFile(const char *dir, const char *name, const std::vector<uint8_t> &data)
{
    FatW::create(dir, name);
    FatW::Res r = runFat();
    for (size_t at = 0; r == FatW::Res::Ok && at < data.size(); at += sizeof(g_buf)) {
        const uint32_t k = (uint32_t)(data.size() - at < sizeof(g_buf) ? data.size() - at : sizeof(g_buf));
        memcpy(g_buf, data.data() + at, k);
        FatW::append(g_buf, k);
        r = runFat();
    }
    return r;
}

static bool readFile(const char *dir, const char *name, std::vector<uint8_t> &out)
{
    out.clear();
    for (uint32_t off = 0;;) {
        FatW::read(dir, name, off, g_buf, sizeof(g_buf));
        if (runFat() != FatW::Res::Ok) {
            return false;
        }
        out.insert(out.end(), g_buf, g_buf + FatW::got());
        off += FatW::got();
        if (FatW::got() == 0u || off >= FatW::size()) {
            return true;
        }
    }
}

/* the read-only reader of the font load, on the same image: a second, independent FAT32 reader */
static bool readFat32(const char *name, std::vector<uint8_t> &out)
{
    static std::vector<uint8_t> dst;
    alignas(16) static uint8_t sec[512];
    dst.assign(4u << 20, 0);
    Fat32::begin(name, dst.data(), (uint32_t)dst.size(), sec, 16);
    Fat32::Read r;
    while (Fat32::status() == Fat32::Status::Busy) {
        if (Fat32::want(r)) {
            memcpy(r.dst, g_disk->sec(r.lba), r.n * 512u);
            Fat32::done(true);
        }
    }
    if (Fat32::status() != Fat32::Status::Done) {
        return false;
    }
    out.assign(dst.begin(), dst.begin() + Fat32::size());
    return true;
}

/* the whole volume: every chain, no cluster used twice, lengths match sizes, FAT copies equal. Returns leaks. */
struct Check { bool ok = true, copies = true; uint32_t leaks = 0, files = 0; std::string why; };

static Check fsck(Disk &dk, bool afterCut = false)
{
    Check c;
    uint8_t *s0 = dk.sec(0);
    uint32_t vol = 0;
    if (memcmp(s0 + 82, "FAT32   ", 8) != 0) {
        vol = g32(s0 + 446 + 8);
    }
    uint8_t *v = dk.sec(vol);
    const uint32_t spc = v[13], rsvd = g16(v + 14), nf = v[16], fatSz = g32(v + 36), tot = g32(v + 32);
    const uint32_t fat = vol + rsvd, data = fat + nf * fatSz, clusters = (tot - rsvd - nf * fatSz) / spc;
    auto F = [&](uint32_t cl) { return g32(dk.sec(fat + cl / 128u) + (cl % 128u) * 4u) & 0x0FFFFFFFu; };
    if (memcmp(dk.sec(fat), dk.sec(fat + fatSz), fatSz * 512u) != 0) {
        c.copies = false;   // a cut between the two copies of a FAT block: every FAT driver has this window
        if (!afterCut) {
            c.ok = false;
            c.why += "FAT copies differ; ";
        }
    }
    std::vector<int> owner(clusters + 2u, 0);
    int id = 0;
    auto chain = [&](uint32_t first, uint32_t *len) -> bool {
        uint32_t n = 0, cl = first;
        ++id;
        while (cl >= 2u && cl < clusters + 2u) {
            if (owner[cl] != 0) {
                c.why += "cluster " + std::to_string(cl) + " in two chains; ";
                return false;
            }
            owner[cl] = id;
            n++;
            const uint32_t nx = F(cl);
            if (nx >= 0x0FFFFFF8u) {
                break;
            }
            if (nx < 2u || nx >= clusters + 2u) {
                c.why += "chain into a free or bad cluster; ";
                return false;
            }
            cl = nx;
        }
        *len = n;
        return true;
    };
    std::vector<uint32_t> dirs = {g32(v + 44)};
    for (size_t di = 0; di < dirs.size(); di++) {
        uint32_t len;
        if (!chain(dirs[di], &len)) {
            c.ok = false;
            return c;
        }
        for (uint32_t cl = dirs[di];;) {
            bool end = false;
            for (uint32_t s = 0; s < spc && !end; s++) {
                for (uint32_t o = 0; o < 512u; o += 32u) {
                    uint8_t *e = dk.sec(data + (cl - 2u) * spc + s) + o;
                    if (e[0] == 0) {
                        end = true;
                        break;
                    }
                    if (e[0] == 0xE5 || e[11] == 0x0F || (e[11] & 0x08) || e[0] == '.') {
                        continue;
                    }
                    const uint32_t first = (g16(e + 20) << 16) | g16(e + 26), size = g32(e + 28);
                    if (e[11] & 0x10) {
                        dirs.push_back(first);
                        continue;
                    }
                    c.files++;
                    uint32_t n = 0;
                    if (first != 0 && !chain(first, &n)) {
                        c.ok = false;
                        return c;
                    }
                    const uint32_t need = (size + spc * 512u - 1u) / (spc * 512u);
                    if (n < need || (first == 0) != (size == 0)) {
                        c.ok = false;
                        c.why += std::string((char *)e, 11) + " chain shorter than its size; ";
                    }
                }
            }
            const uint32_t nx = F(cl);
            if (end || nx >= 0x0FFFFFF8u) {
                break;
            }
            cl = nx;
        }
    }
    for (uint32_t cl = 2; cl < clusters + 2u; cl++) {
        if (F(cl) != 0 && owner[cl] == 0) {
            c.leaks++;
        }
    }
    return c;
}

static void testFatW(uint32_t spc, bool mbr)
{
    printf("FatW: %u blocks a cluster%s\n", spc, mbr ? ", partition table" : "");
    Disk dk = format(spc, 3000u, mbr);
    g_disk = &dk;
    FatW::init(g_work, 16);
    const uint32_t sizes[] = {0, 1, 511, 512, 513, 4096, 8192, 8193, 40000, 70001};
    char nm[12];
    for (uint32_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        snprintf(nm, sizeof nm, "F%-7uBIN", i);
        CHECK(writeFile(nullptr, nm, pattern(sizes[i], i)) == FatW::Res::Ok, "write %u B", sizes[i]);
    }
    for (uint32_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        snprintf(nm, sizeof nm, "F%-7uBIN", i);
        std::vector<uint8_t> a, b;
        CHECK(readFile(nullptr, nm, a) && a == pattern(sizes[i], i), "FatW reads back %u B", sizes[i]);
        CHECK(readFat32(nm, b) && b == pattern(sizes[i], i), "Fat32 reads back %u B", sizes[i]);
    }
    Check c = fsck(dk);
    CHECK(c.ok && c.leaks == 0, "fsck after writes: %s leaks %u", c.why.c_str(), c.leaks);
    // a read in the middle, offset not from the start
    FatW::read(nullptr, "F9      BIN", 16384, g_buf, 8192);
    CHECK(runFat() == FatW::Res::Ok && FatW::got() == 8192 && memcmp(g_buf, pattern(70001, 9).data() + 16384, 8192) == 0, "read at 16384");
    FatW::read(nullptr, "F9      BIN", 512, g_buf, 8192);   // backwards: the cursor starts again
    CHECK(runFat() == FatW::Res::Ok && memcmp(g_buf, pattern(70001, 9).data() + 512, 8192) == 0, "read back at 512");
    CHECK(!FatW::read(nullptr, "F9      BIN", 100, g_buf, 8192), "odd offset refused");
    FatW::read(nullptr, "NOPE    BIN", 0, g_buf, 512);
    CHECK(runFat() == FatW::Res::NotFound, "missing file");
    // folder: make, many files (it grows past one cluster), move out, replace, remove, drop
    FatW::mkdir(UPD);
    CHECK(runFat() == FatW::Res::Ok, "mkdir UPD");
    FatW::mkdir(UPD);
    CHECK(runFat() == FatW::Res::Ok, "mkdir UPD again");
    for (uint32_t i = 0; i < 40; i++) {
        snprintf(nm, sizeof nm, "U%-7uJS ", i);
        CHECK(writeFile(UPD, nm, pattern(100 + i * 37, 100 + i)) == FatW::Res::Ok, "write UPD file %u", i);
    }
    c = fsck(dk);
    CHECK(c.ok && c.leaks == 0 && c.files == 50, "fsck with 50 files: %s leaks %u files %u", c.why.c_str(), c.leaks, c.files);
    CHECK(writeFile(nullptr, "U3      JS ", pattern(999, 5)) == FatW::Res::Ok, "old root file");
    FatW::move(UPD, "U3      JS ", nullptr);
    CHECK(runFat() == FatW::Res::Ok, "move replaces");
    std::vector<uint8_t> a;
    CHECK(readFat32("U3      JS ", a) && a == pattern(100 + 3 * 37, 103), "moved file in the root");
    FatW::stat(UPD, "U3      JS ");
    CHECK(runFat() == FatW::Res::NotFound, "gone from UPD");
    FatW::move(UPD, "U3      JS ", nullptr);
    CHECK(runFat() == FatW::Res::NotFound, "move again: NotFound");
    FatW::move(UPD, "U4      JS ", nullptr);
    CHECK(runFat() == FatW::Res::Ok, "move to a new name");
    FatW::remove(nullptr, "F8      BIN");
    CHECK(runFat() == FatW::Res::Ok, "remove");
    FatW::stat(nullptr, "F8      BIN");
    CHECK(runFat() == FatW::Res::NotFound, "removed");
    c = fsck(dk);
    CHECK(c.ok && c.leaks == 0, "fsck after moves: %s leaks %u", c.why.c_str(), c.leaks);
    FatW::rmdir(UPD);
    CHECK(runFat() == FatW::Res::Ok, "rmdir");
    FatW::rmdir(UPD);
    CHECK(runFat() == FatW::Res::NotFound, "rmdir again: NotFound");
    FatW::stat(UPD, "U5      JS ");
    CHECK(runFat() == FatW::Res::NotFound, "no folder");
    // the list: files of the root in their order, no folder, no deleted entry, no long-name part, from any place on
    FatW::mkdir(UPD);
    runFat();
    std::vector<std::string> all;
    for (uint32_t from = 0;; from += 3u) {
        memset(g_buf, 0xEE, 128);
        CHECK(FatW::list(from, g_buf, 3u * 32u), "list starts");
        CHECK(runFat() == FatW::Res::Ok && FatW::got() % 32u == 0u && FatW::got() <= 96u && g_buf[96] == 0xEE, "list from %u", from);
        for (uint32_t o = 0; o < FatW::got(); o += 32u) {
            all.push_back(std::string((const char *)g_buf + o, 11));
            FatW::Res r;
            const uint32_t want = g32(g_buf + o + 28);
            uint8_t keep[96];
            memcpy(keep, g_buf, 96);
            const uint32_t got = FatW::got();
            FatW::stat(nullptr, all.back().c_str());
            r = runFat();
            CHECK(r == FatW::Res::Ok && FatW::size() == want, "listed %s has its size", all.back().c_str());
            memcpy(g_buf, keep, 96);
            FatW::list(from, g_buf, 96u);
            runFat();
            CHECK(FatW::got() == got && memcmp(g_buf, keep, 96) == 0, "the same list again");
        }
        if (FatW::got() < 96u) {
            break;
        }
    }
    CHECK(all.size() == 11u, "11 files listed, got %zu", all.size());
    FatW::list(50, g_buf, 640);
    CHECK(runFat() == FatW::Res::Ok && FatW::got() == 0u, "past the end: none");
    FatW::rmdir(UPD);
    runFat();
    c = fsck(dk);
    CHECK(c.ok && c.leaks == 0 && c.files == 11, "fsck after rmdir: %s leaks %u files %u", c.why.c_str(), c.leaks, c.files);
    // truncate by create: the old chain is freed
    CHECK(writeFile(nullptr, "F9      BIN", pattern(10, 77)) == FatW::Res::Ok, "rewrite smaller");
    CHECK(readFat32("F9      BIN", a) && a == pattern(10, 77), "rewritten");
    c = fsck(dk);
    CHECK(c.ok && c.leaks == 0, "fsck after rewrite: %s leaks %u", c.why.c_str(), c.leaks);
    // 64 KB in one append (v3f/SdIo's pages): crosses FAT blocks, a hole in the free clusters, and a card with too little room
    if (spc <= 16u) {
        alignas(16) static uint8_t big[65536];
        const std::vector<uint8_t> want = pattern(3u * 65536u, 88);
        writeFile(nullptr, "HOLE1   BIN", pattern(3u * spc * 512u, 3));
        writeFile(nullptr, "HOLE2   BIN", pattern(spc * 512u, 4));
        FatW::remove(nullptr, "HOLE1   BIN");
        runFat();
        FatW::create(nullptr, "BIG64   BIN");
        FatW::Res br = runFat();
        for (uint32_t at = 0; at < want.size() && br == FatW::Res::Ok; at += 65536u) {
            memcpy(big, want.data() + at, 65536u);
            FatW::append(big, 65536u);
            br = runFat();
        }
        CHECK(br == FatW::Res::Ok && readFile(nullptr, "BIG64   BIN", a) && a == want, "64 KB appends read back");
        c = fsck(dk);
        CHECK(c.ok && c.leaks == 0, "fsck after 64 KB appends: %s leaks %u", c.why.c_str(), c.leaks);
        while (br == FatW::Res::Ok) {
            FatW::append(big, 65536u);
            br = runFat();
        }
        c = fsck(dk);
        CHECK(br == FatW::Res::Full && c.ok && c.leaks == 0, "64 KB append on a full card gives its clusters back: %s leaks %u", c.why.c_str(), c.leaks);
        FatW::remove(nullptr, "BIG64   BIN");
        runFat();
        FatW::remove(nullptr, "HOLE2   BIN");
        runFat();
    }
    // the card fills up
    CHECK(writeFile(nullptr, "BIG     BIN", pattern(3000u * spc * 512u, 1)) == FatW::Res::Full, "full card says Full");
    c = fsck(dk);
    CHECK(c.ok, "fsck after full: %s", c.why.c_str());
    FatW::remove(nullptr, "BIG     BIN");
    CHECK(runFat() == FatW::Res::Ok, "remove the big file");
    c = fsck(dk);
    CHECK(c.ok && c.leaks == 0, "fsck after it: %s leaks %u", c.why.c_str(), c.leaks);
    // a root of 300 files, over many clusters, all listed
    for (uint32_t i = 0; i < 300u && spc < 64u; i++) {
        snprintf(nm, sizeof nm, "L%-7uTXT", i);
        writeFile(nullptr, nm, {});
    }
    uint32_t nList = 0;
    for (uint32_t from = 0; from < 1000u; from += 20u) {
        FatW::list(from, g_buf, 640);
        CHECK(runFat() == FatW::Res::Ok, "list a long root");
        nList += FatW::got() / 32u;
    }
    CHECK(nList == fsck(dk).files, "every file listed once: %u of %u", nList, fsck(dk).files);
    // append beyond the open file, and one after a partial block
    FatW::create(nullptr, "P       BIN");
    runFat();
    memset(g_buf, 1, 100);
    FatW::append(g_buf, 100);
    runFat();
    FatW::append(g_buf, 100);
    CHECK(runFat() == FatW::Res::Bad, "append after a partial block refused");
    // no volume
    Disk none;
    none.d.assign(64 * 512, 0);
    g_disk = &none;
    FatW::init(g_work, 16);
    FatW::stat(nullptr, "A       JS ");
    CHECK(runFat() == FatW::Res::NoVolume, "no volume");
}

// ---------------------------------------------------------------- update

static uint32_t g_ms;
static uint32_t ms() { return g_ms; }

static uint32_t g_busyEvery, g_busyMs, g_busyUntil, g_starts;   // card queued behind a clip: every Nth op waits

static bool portStart(const WebStore::Req &r)
{
    if (g_busyEvery && ++g_starts % g_busyEvery == 0u) {
        g_busyUntil = g_ms + g_busyMs;
    }
    const char *dir = r.dir == WebStore::kUpd ? UPD : nullptr;
    const char *dir2 = r.dir2 == WebStore::kUpd ? UPD : nullptr;
    switch (r.op) {
    case WebStore::Op::Stat:   return FatW::stat(dir, r.name);
    case WebStore::Op::Read:   return FatW::read(dir, r.name, r.off, g_buf, r.len);
    case WebStore::Op::Create: return FatW::create(dir, r.name);
    case WebStore::Op::Append: return FatW::append(g_buf, r.len);
    case WebStore::Op::Remove: return FatW::remove(dir, r.name);
    case WebStore::Op::Move:   return FatW::move(dir, r.name, dir2);
    case WebStore::Op::Mkdir:  return FatW::mkdir(r.name);
    case WebStore::Op::Rmdir:  return FatW::rmdir(r.name);
    default:                   return false;
    }
}

static WebStore::Res portPoll(uint32_t &size, uint32_t &got)
{
    if ((int32_t)(g_busyUntil - g_ms) > 0) {
        return WebStore::Res::Busy;   // queued: another card user has the card
    }
    FatW::Io r;
    if (FatW::want(r)) {   // one block transfer per poll: the update sees the card as slow as it is
        bool ok;
        io(r, ok);
        FatW::done(ok);
    }
    const FatW::Res res = FatW::result();
    size = FatW::size();
    got  = FatW::got();
    return (WebStore::Res)res;
}

static WebStore::Port g_port = {portStart, portPoll, g_buf, sizeof(g_buf)};
static void (*g_onBoot)();   // test/sdwrite_test.cpp: the same tests through v3f/SdIo

struct App {
    std::vector<std::pair<std::string, std::vector<uint8_t>>> files;
    std::string ver;
};

static App makeApp(const char *version, uint32_t seed, bool withOld, bool index = true)
{
    App a;
    const char *names[] = {"INDEX.HTM", "APP.JS", "APP.CSS", "ENGINE.WSM", "BAR400.WF2", "LIC1.TXT"};
    const uint32_t sizes[] = {789, 20000, 3500, 9000, 2100, 0};
    for (int i = index ? 0 : 1; i < 6; i++) {
        a.files.push_back({names[i], pattern(sizes[i] + seed % 7, seed + i)});
    }
    if (withOld) {
        a.files.push_back({"OLD.JS", pattern(1234, seed + 9)});
    }
    a.ver = std::string("{\n \"app\": \"PowerAnalyzer\",\n \"version\": \"") + version + "\",\n \"files\": [";
    for (size_t i = 0; i < a.files.size(); i++) {
        Hash::Sha256 c;
        Hash::sha256Begin(c);
        Hash::sha256Add(c, a.files[i].second.data(), a.files[i].second.size());
        uint8_t d[32];
        Hash::sha256End(c, d);
        a.ver += std::string(i ? "," : "") + "\n  {\"file\": \"" + a.files[i].first + "\", \"bytes\": " +
                 std::to_string(a.files[i].second.size()) + ", \"sha256\": \"" + hexs(d, 32) + "\", \"x\": [1, {\"y\": null}]}";
    }
    a.ver += "\n ],\n \"built\": \"2026-12-21T00:00:00Z\"\n}\n";
    return a;
}

static void n83(const std::string &s, char *o) { WebStore::name83(s.data(), s.size(), o); }

static void install(const App &a)
{
    char nm[11];
    for (auto &f : a.files) {
        n83(f.first, nm);
        writeFile(nullptr, nm, f.second);
    }
    writeFile(nullptr, "PA      VER", std::vector<uint8_t>(a.ver.begin(), a.ver.end()));
    writeFile(nullptr, "FONTS   BIN", pattern(5000, 42));   // not an app file: never touched
}

/* drives one request to its answer; body in pieces of 'piece' bytes */
static uint16_t request(WebUpdate::Kind k, const char *name, const std::vector<uint8_t> &body, size_t piece, std::string *ans = nullptr)
{
    char nm[11];
    const char *np = nullptr;
    if (name) {
        n83(name, nm);
        np = nm;
    }
    if (!WebUpdate::start(k, np, (uint32_t)body.size())) {
        if (ans) *ans = WebUpdate::answer();
        WebUpdate::taken();
        return WebUpdate::status();
    }
    size_t at = 0;
    for (int guard = 0; guard < 5000000 && !WebUpdate::answered(); guard++) {
        if (at < body.size()) {
            const size_t n = body.size() - at < piece ? body.size() - at : piece;
            at += WebUpdate::body(body.data() + at, (uint32_t)n);
        }
        WebUpdate::task();
        g_ms++;
    }
    if (ans) *ans = WebUpdate::answer();
    WebUpdate::taken();
    return WebUpdate::status();
}

static bool update(const App &a, size_t piece)
{
    bool good = request(WebUpdate::Kind::Begin, nullptr, std::vector<uint8_t>(a.ver.begin(), a.ver.end()), piece) == 200;
    for (auto &f : a.files) {
        good = good && request(WebUpdate::Kind::File, f.first.c_str(), f.second, piece) == 200;
    }
    return good && request(WebUpdate::Kind::Commit, nullptr, {}, piece) == 200;
}

/* which app the root holds: 1 old, 2 new, 0 a mix or broken */
static int whichApp(const App &oldA, const App &newA)
{
    std::vector<uint8_t> v, f;
    if (!readFat32("PA      VER", v)) {
        return 0;
    }
    const std::string s(v.begin(), v.end());
    const App *a = s == oldA.ver ? &oldA : s == newA.ver ? &newA : nullptr;
    if (!a) {
        return 0;
    }
    char nm[11];
    for (auto &x : a->files) {
        n83(x.first, nm);
        if (!readFat32(nm, f) || f != x.second) {
            return 0;
        }
    }
    if (a == &newA && readFat32("OLD     JS ", f)) {
        return 0;   // the old app's own file must be gone with it
    }
    if (!readFat32("FONTS   BIN", f) || f != pattern(5000, 42)) {
        return 0;
    }
    return a == &oldA ? 1 : 2;
}

static void boot()
{
    FatW::init(g_work, 16);
    if (g_onBoot != nullptr) {
        g_onBoot();
    }
    WebStore::attach(&g_port);
    WebUpdate::begin(ms);
    WebUpdate::boot();
    for (int guard = 0; guard < 5000000 && WebUpdate::booting(); guard++) {
        WebUpdate::task();
        g_ms++;
    }
}

static void testUpdate()
{
    printf("update\n");
    const App oldA = makeApp("0.1.0", 1, true), newA = makeApp("0.2.0", 2, false);
    Disk dk = format(1, 4000, true);
    g_disk = &dk;
    boot();
    install(oldA);
    CHECK(whichApp(oldA, newA) == 1, "old app installed");

    std::string ans;
    CHECK(request(WebUpdate::Kind::Commit, nullptr, {}, 100, &ans) == 400, "commit before begin: 400 %s", ans.c_str());
    {
        std::string v = newA.ver;
        v.replace(v.find("PowerAnalyzer"), 13, "SomethingElse");
        CHECK(request(WebUpdate::Kind::Begin, nullptr, std::vector<uint8_t>(v.begin(), v.end()), 100, &ans) == 400 &&
                  ans.find("app") != std::string::npos, "another app refused: %s", ans.c_str());
        WebUpdate::start(WebUpdate::Kind::Abort, nullptr, 0);
        for (int k = 0; k < 100000 && !WebUpdate::answered(); k++) { WebUpdate::task(); }
        WebUpdate::taken();
    }
    CHECK(request(WebUpdate::Kind::File, "APP.JS", newA.files[1].second, 100) == 400, "file before begin: 400");
    std::string bad = "{\"files\": [{\"file\": \"FONTS.BIN\", \"bytes\": 1, \"sha256\": \"00\"}]}";
    CHECK(request(WebUpdate::Kind::Begin, nullptr, std::vector<uint8_t>(bad.begin(), bad.end()), 7, &ans) == 400, "begin with a non-app file: 400 %s", ans.c_str());
    bad = "[1,2]";
    CHECK(request(WebUpdate::Kind::Begin, nullptr, std::vector<uint8_t>(bad.begin(), bad.end()), 7) == 400, "begin with no object: 400");
    CHECK(request(WebUpdate::Kind::Begin, nullptr, std::vector<uint8_t>(CFG_WEB_IO_BYTES + 1, ' '), 7) == 413, "PA.VER too big: 413");

    // a whole update with every piece size the network may hand over
    CHECK(request(WebUpdate::Kind::Begin, nullptr, std::vector<uint8_t>(newA.ver.begin(), newA.ver.end()), 13, &ans) == 200, "begin %s", ans.c_str());
    CHECK(request(WebUpdate::Kind::File, "FONTS.BIN", pattern(10, 1), 13) == 400, "file not in PA.VER: 400");
    CHECK(request(WebUpdate::Kind::File, "APP.JS", pattern(10, 1), 13) == 400, "file of the wrong size: 400");
    for (auto &f : newA.files) {
        CHECK(request(WebUpdate::Kind::File, f.first.c_str(), f.second, 1460, &ans) == 200, "file %s %s", f.first.c_str(), ans.c_str());
    }
    {
        Hash::Sha256 c;
        Hash::sha256Begin(c);
        Hash::sha256Add(c, newA.files[1].second.data(), newA.files[1].second.size());
        uint8_t d[32];
        Hash::sha256End(c, d);
        request(WebUpdate::Kind::File, "APP.JS", newA.files[1].second, 999, &ans);
        CHECK(ans == "{\"ok\":true,\"sha256\":\"" + hexs(d, 32) + "\",\"size\":" + std::to_string(newA.files[1].second.size()) + "}", "file answer %s", ans.c_str());
    }
    // a corrupted upload: right size, wrong bytes; commit must refuse and change nothing
    std::vector<uint8_t> wrong = newA.files[3].second;
    wrong[17] ^= 1;
    CHECK(request(WebUpdate::Kind::File, "ENGINE.WSM", wrong, 2048) == 200, "corrupted upload accepted as bytes");
    CHECK(request(WebUpdate::Kind::Commit, nullptr, {}, 1, &ans) == 400 && ans.find("ENGINE.WSM sha256") != std::string::npos, "commit refuses: %s", ans.c_str());
    CHECK(whichApp(oldA, newA) == 1, "old app untouched after a refused commit");
    CHECK(request(WebUpdate::Kind::File, "ENGINE.WSM", newA.files[3].second, 2048) == 200, "upload again");
    CHECK(request(WebUpdate::Kind::Commit, nullptr, {}, 1, &ans) == 200, "commit %s", ans.c_str());
    CHECK(whichApp(oldA, newA) == 2, "new app in the root, old file gone");
    Check c = fsck(dk);
    CHECK(c.ok && c.leaks == 0, "fsck after update: %s leaks %u", c.why.c_str(), c.leaks);
    FatW::rmdir(UPD);
    CHECK(runFat() == FatW::Res::NotFound, "no staging folder left");
    CHECK(request(WebUpdate::Kind::Commit, nullptr, {}, 1) == 400, "commit twice: 400");
    // abort
    CHECK(request(WebUpdate::Kind::Begin, nullptr, std::vector<uint8_t>(oldA.ver.begin(), oldA.ver.end()), 500) == 200, "begin");
    CHECK(request(WebUpdate::Kind::Abort, nullptr, {}, 1) == 200, "abort");
    FatW::rmdir(UPD);
    CHECK(runFat() == FatW::Res::NotFound, "abort dropped UPD");
    CHECK(whichApp(oldA, newA) == 2, "abort left the app");
    // a peer that stops sending
    CHECK(request(WebUpdate::Kind::Begin, nullptr, std::vector<uint8_t>(oldA.ver.begin(), oldA.ver.end()), 500) == 200, "begin");
    WebUpdate::start(WebUpdate::Kind::File, "APP     JS ", (uint32_t)oldA.files[1].second.size());
    WebUpdate::body(oldA.files[1].second.data(), 100);
    for (int i = 0; i < 20000 && !WebUpdate::answered(); i++) {
        WebUpdate::task();
        g_ms++;
    }
    CHECK(WebUpdate::answered() && WebUpdate::status() == 408, "silent body: 408 after %u ms", (unsigned)CFG_WEB_REQ_MS);
    WebUpdate::taken();
    CHECK(request(WebUpdate::Kind::Abort, nullptr, {}, 1) == 200, "abort");
    c = fsck(dk);
    CHECK(c.ok && c.leaks == 0, "fsck: %s leaks %u", c.why.c_str(), c.leaks);
}

static void testPowerCut()
{
    printf("power cut at every block write of an update\n");
    const App oldA = makeApp("0.1.0", 11, true), newA = makeApp("0.2.0", 12, false);
    Disk base = format(1, 4000, true);
    g_disk = &base;
    boot();
    install(oldA);
    // the number of block writes of a whole update
    Disk probe = base;
    g_disk = &probe;
    boot();
    probe.writes = 0;
    CHECK(update(newA, 1460), "update without a cut");
    const long total = probe.writes;
    CHECK(whichApp(oldA, newA) == 2, "probe ends with the new app");
    printf("  %ld block writes in one update\n", total);
    int olds = 0, news = 0, mixed = 0, copyDiff = 0;
    uint32_t worstLeak = 0;
    for (long cut = 0; cut <= total; cut++) {
        Disk dk = base;
        g_disk = &dk;
        boot();
        dk.budget = cut;
        update(newA, 1460);
        dk.cut = false;
        dk.budget = -1;   // power back
        boot();           // a fresh start: boot() finishes a committed swap
        const int w = whichApp(oldA, newA);
        Check c = fsck(dk, true);
        copyDiff += !c.copies;
        CHECK(w != 0, "cut after %ld writes: the root holds a mix", cut);
        CHECK(c.ok, "cut after %ld writes: %s", cut, c.why.c_str());
        // a second start changes nothing
        boot();
        CHECK(whichApp(oldA, newA) == w, "cut after %ld writes: a second start changed the app", cut);
        olds += w == 1;
        news += w == 2;
        mixed += w == 0;
        worstLeak = c.leaks > worstLeak ? c.leaks : worstLeak;
        // the next update on this card always works
        if (w == 1) {
            CHECK(update(newA, 4000) && whichApp(oldA, newA) == 2, "cut after %ld writes: the update again", cut);
        }
    }
    printf("  %ld cuts: %d old app, %d new app, %d mixed; most clusters leaked %u; FAT copies differ after %d (FAT 1 is used)\n",
           total + 1, olds, news, mixed, worstLeak, copyDiff);
}

/* review 12-21: a card error at any block write while the unit stays on (no restart), then the client aborts.
   The swap must never be left half done: abort and begin must not drop a UPD that holds COMMIT.FLG. */
static void testSwapStopped()
{
    printf("card error at every block write, unit stays on, then abort\n");
    const App oldA = makeApp("0.1.0", 21, true), newA = makeApp("0.2.0", 22, false);
    Disk base = format(1, 4000, true);
    g_disk = &base;
    boot();
    install(oldA);
    Disk probe = base;
    g_disk = &probe;
    boot();
    probe.writes = 0;
    CHECK(update(newA, 1460), "update without an error");
    const long total = probe.writes;
    int olds = 0, news = 0, mixed = 0;
    for (long cut = 0; cut <= total; cut++) {
        Disk dk = base;
        g_disk = &dk;
        boot();
        dk.budget = cut;
        update(newA, 1460);
        dk.cut = false;
        dk.budget = -1;   // the card works again; the unit was never restarted
        request(WebUpdate::Kind::Abort, nullptr, {}, 1);
        for (int g = 0; g < 5000000 && (g < 4 || WebUpdate::booting()); g++) {
            WebUpdate::task();   // anything the unit finishes on its own
            g_ms++;
        }
        const int w = whichApp(oldA, newA);
        CHECK(w != 0, "error after %ld writes, then abort: the root holds a mix", cut);
        boot();
        CHECK(whichApp(oldA, newA) == w, "error after %ld writes: a later start changed the app", cut);
        olds += w == 1;
        news += w == 2;
        mixed += w == 0;
    }
    printf("  %ld errors: %d old app, %d new app, %d mixed\n", total + 1, olds, news, mixed);
}

/* review 12-21: the 60 s update idle time counts from the end of the last request, not from its start */
static void testIdle()
{
    printf("update idle time after a slow upload\n");
    const App a = makeApp("0.3.0", 31, false);
    Disk dk = format(1, 4000, true);
    g_disk = &dk;
    boot();
    CHECK(request(WebUpdate::Kind::Begin, nullptr, std::vector<uint8_t>(a.ver.begin(), a.ver.end()), 500) == 200, "begin");
    const std::vector<uint8_t> &f = a.files[1].second;
    char nm[11];
    n83(a.files[1].first, nm);
    const uint32_t t0 = g_ms;
    CHECK(WebUpdate::start(WebUpdate::Kind::File, nm, (uint32_t)f.size()), "slow file starts");
    size_t at = 0;
    for (int g = 0; g < 5000000 && !WebUpdate::answered(); g++) {
        if (at < f.size() && g % 50 == 0) {
            const size_t n = f.size() - at < 100u ? f.size() - at : 100u;
            at += WebUpdate::body(f.data() + at, (uint32_t)n);
        }
        WebUpdate::task();
        g_ms += 10u;
    }
    CHECK(WebUpdate::answered() && WebUpdate::status() == 200, "slow file stored (%u ms)", (unsigned)(g_ms - t0));
    CHECK(g_ms - t0 > CFG_WEB_UPD_IDLE_MS, "the upload took longer than the idle time");
    WebUpdate::taken();
    WebUpdate::task();
    g_ms++;
    CHECK(WebUpdate::staging(), "still staging right after a long request");
    CHECK(request(WebUpdate::Kind::File, a.files[0].first.c_str(), a.files[0].second, 1460) == 200, "the next file is taken");
    CHECK(request(WebUpdate::Kind::Abort, nullptr, {}, 1) == 200, "abort");
}


static void settle()
{
    for (int g = 0; g < 200000; g++) {
        WebUpdate::task();
        g_ms++;
    }
}

static bool rootIs(const char *name83, const std::vector<uint8_t> &want)
{
    std::vector<uint8_t> got;
    return readFile(nullptr, name83, got) && got.size() >= want.size() && std::equal(want.begin(), want.end(), got.begin()) &&
           FatW::size() == want.size();
}

/* PUT /api/file: one clip. A cut at any write or a client that goes away leaves the old clip whole, nothing half in place */
static void testPutClip()
{
    printf("clip upload\n");
    static const char kN[] = "INTRO   PAV";
    const std::vector<uint8_t> oldC = pattern(30000, 41), newC = pattern(41111, 42);
    const App app = makeApp("0.1.0", 11, false);
    Disk base = format(1, 4000, true);
    g_disk = &base;
    boot();
    install(app);
    std::string ans;
    CHECK(request(WebUpdate::Kind::Put, "INTRO.PAV", oldC, 1460, &ans) == 200, "first clip: %s", ans.c_str());
    CHECK(ans.find(sha256s(std::string(oldC.begin(), oldC.end()), 1000)) != std::string::npos, "sha256 answered");
    CHECK(rootIs(kN, oldC), "first clip on the card");
    CHECK(request(WebUpdate::Kind::Put, "APP.JS", newC, 1460) == 400, "an app file is refused");
    CHECK(request(WebUpdate::Kind::Put, "PANEL.BIN", newC, 1460) == 400, "PANEL.BIN is refused");
    CHECK(request(WebUpdate::Kind::Put, "X.PAV", {}, 1) == 400, "an empty clip is refused");
    CHECK(request(WebUpdate::Kind::Begin, nullptr, std::vector<uint8_t>(app.ver.begin(), app.ver.end()), 500) == 200, "begin");
    CHECK(request(WebUpdate::Kind::Put, "X.PAV", newC, 1460) == 409, "refused while an app update runs");
    CHECK(request(WebUpdate::Kind::Abort, nullptr, {}, 1) == 200, "abort");
    CHECK(whichApp(app, app) != 0, "the app is untouched");

    Disk probe = base;
    g_disk = &probe;
    boot();
    probe.writes = 0;
    CHECK(request(WebUpdate::Kind::Put, "INTRO.PAV", newC, 1460) == 200 && rootIs(kN, newC), "replaced");
    const long total = probe.writes;
    int olds = 0, news = 0;
    for (long cut = 0; cut <= total; cut++) {
        Disk dk = base;
        g_disk = &dk;
        boot();
        dk.budget = cut;
        request(WebUpdate::Kind::Put, "INTRO.PAV", newC, 1460);
        dk.cut = false;
        dk.budget = -1;
        boot();
        const bool o = rootIs(kN, oldC), n = rootIs(kN, newC);
        const Check c = fsck(dk, true);
        CHECK(o != n, "cut after %ld writes: neither clip is whole", cut);
        CHECK(c.ok, "cut after %ld writes: %s", cut, c.why.c_str());
        olds += o;
        news += n;
    }
    printf("  %ld cuts: %d old clip, %d new clip\n", total + 1, olds, news);

    /* a card error at every write, the unit stays on: the check runs by itself, then a new upload works */
    int badErr = 0;
    for (long cut = 0; cut <= total; cut++) {
        Disk de = base;
        g_disk = &de;
        boot();
        de.budget = cut;
        request(WebUpdate::Kind::Put, "INTRO.PAV", newC, 1460);
        de.cut = false;
        de.budget = -1;
        for (int g = 0; g < 3000; g++) { WebUpdate::task(); g_ms++; }
        uint16_t st = request(WebUpdate::Kind::Put, "INTRO.PAV", oldC, 1460);
        for (int k = 0; k < 3 && st == 503u; k++) {
            for (int g = 0; g < 3000; g++) { WebUpdate::task(); g_ms++; }
            st = request(WebUpdate::Kind::Put, "INTRO.PAV", oldC, 1460);
        }
        const Check ce = fsck(de, true);
        const bool good = st == 200u && rootIs(kN, oldC) && ce.ok;
        CHECK(good, "error after %ld writes: answer %u, %s", cut, st, ce.why.c_str());
        badErr += !good;
    }
    printf("  %ld card errors: %d bad\n", total + 1, badErr);

    /* one write lost with no error: the read-back finds it, the old clip stays. The last ones (flag, move, folder) come
     * after the read-back. */
    long caught = 0, harmless = 0, missed = 0, firstMissed = -1;
    for (long k = 0; k < total; k++) {
        Disk dl = base;
        g_disk = &dl;
        boot();
        dl.writes = 0;
        dl.lose = k;
        const uint16_t st = request(WebUpdate::Kind::Put, "INTRO.PAV", newC, 1460);
        dl.lose = -1;
        FatW::unmount();
        if (st == 200u && rootIs(kN, newC)) {
            harmless++;
        } else if (st != 200u) {
            caught++;
        } else {
            missed++;
            firstMissed = firstMissed < 0 ? k : firstMissed;
        }
    }
    printf("  %ld lost writes: %ld caught, %ld harmless, %ld after the read-back (from write %ld)\n", total, caught, harmless,
           missed, firstMissed);
    CHECK(caught > 80 && (missed == 0 || firstMissed >= total - 30), "a lost write went unseen: %ld, first %ld of %ld", missed, firstMissed, total);

    /* the client goes away half way: the old clip stays, the half one is dropped with no restart, the next one works */
    Disk dk = base;
    g_disk = &dk;
    boot();
    char nm[11];
    n83("INTRO.PAV", nm);
    CHECK(WebUpdate::start(WebUpdate::Kind::Put, nm, (uint32_t)newC.size()), "starts");
    size_t at = 0;
    for (int g = 0; g < 200000 && at < 20000u; g++) {
        at += WebUpdate::body(newC.data() + at, 500u);
        WebUpdate::task();
        g_ms++;
    }
    WebUpdate::cancel();
    settle();
    CHECK(!WebUpdate::answered() && rootIs(kN, oldC), "client gone: the old clip stays");
    FatW::stat(nullptr, UPD);
    CHECK(runFat() == FatW::Res::NotFound, "client gone: no staging folder left");
    CHECK(request(WebUpdate::Kind::Put, "INTRO.PAV", newC, 1460) == 200 && rootIs(kN, newC), "the next upload works");
    const Check c = fsck(dk);
    CHECK(c.ok && c.leaks == 0u, "card clean: %s, %u leaked", c.why.c_str(), c.leaks);

    /* ... and asks again at once, while the card still works for the cut upload: refused, but that one ends now, not after 10 s, and nothing of
     * it is left to end a later update */
    CHECK(WebUpdate::start(WebUpdate::Kind::Put, nm, (uint32_t)newC.size()), "starts");
    for (at = 0; at < 20000u;) {
        at += WebUpdate::body(newC.data() + at, 500u);
        WebUpdate::task();
        g_ms++;
    }
    WebUpdate::cancel();
    CHECK(!WebUpdate::start(WebUpdate::Kind::Put, nm, (uint32_t)newC.size()) && WebUpdate::status() == 409u, "asked again at once: %u", WebUpdate::status());
    WebUpdate::taken();
    const uint32_t t0 = g_ms;
    while (!WebUpdate::start(WebUpdate::Kind::Put, nm, (uint32_t)newC.size()) && g_ms - t0 < 60000u) {
        WebUpdate::taken();
        WebUpdate::task();
        g_ms++;
    }
    CHECK(g_ms - t0 < 1000u, "the next upload waits %u ms for the one that was cut", g_ms - t0);
    WebUpdate::task();
    WebUpdate::cancel();
    CHECK(!WebUpdate::start(WebUpdate::Kind::Put, nm, (uint32_t)newC.size()), "asked again at once");
    WebUpdate::taken();
    settle();
    const App web = makeApp("1.0.0", 31, false);
    bool good = request(WebUpdate::Kind::Begin, nullptr, std::vector<uint8_t>(web.ver.begin(), web.ver.end()), 1460) == 200;
    for (int g = 0; g < 2000; g++) {   /* the page's next request comes a little later */
        WebUpdate::task();
        g_ms++;
    }
    for (auto &f : web.files) {
        good = good && request(WebUpdate::Kind::File, f.first.c_str(), f.second, 1460) == 200;
    }
    CHECK(good && request(WebUpdate::Kind::Commit, nullptr, {}, 1460) == 200, "a web app update after it: %s", WebUpdate::answer());

    /* a full card: refused, and the room comes back */
    Disk sm = format(1, 100, true);
    g_disk = &sm;
    boot();
    CHECK(request(WebUpdate::Kind::Put, "BIG.PAV", pattern(80000, 9), 1460, &ans) == 507, "card full: %s", ans.c_str());
    settle();
    CHECK(request(WebUpdate::Kind::Put, "SMALL.PAV", newC, 1460) == 200, "the room is free again");
}

// ---------------------------------------------------------------- HTTP parser and WebSocket frames

static bool feedReq(Http::Req &r, const char *text, uint16_t keep = 128)
{
    Http::reqReset(r);
    const char *p = text;
    for (;;) {
        const char *e = strstr(p, "\r\n");
        if (!e) {
            return false;
        }
        const uint16_t n = (uint16_t)(e - p);
        if (Http::reqLine(r, p, n < keep ? n : keep, n > keep)) {
            return true;
        }
        p = e + 2;
    }
}

// the page's site against the unit's: Http::sameSite, asked for WebSockets and everything under /api/
static void testOrigin()
{
    static const struct { const char *headers; bool ok; } k[] = {
        {"Host: 192.168.1.9\r\n", true},                                                    // a program: no Origin
        {"", true},
        {"Host: 192.168.1.9\r\nOrigin: http://192.168.1.9\r\n", true},
        {"Origin: http://192.168.1.9\r\nHost: 192.168.1.9\r\n", true},                      // in either order
        {"Host: 192.168.1.9:80\r\nOrigin: http://192.168.1.9\r\n", true},
        {"Host: 192.168.1.9\r\nOrigin: http://192.168.1.9:80\r\n", true},
        {"HOST: PowerAnalyzer-1A2B.local\r\nORIGIN: HTTP://poweranalyzer-1a2b.LOCAL\r\n", true},
        {"Host: \t poweranalyzer-1a2b \r\nOrigin:http://poweranalyzer-1a2b\t\r\n", true},                      // blanks around
        {"Host: 192.168.1.9\r\nOrigin: http://evil.example\r\n", false},
        {"Origin: http://evil.example\r\nHost: 192.168.1.9\r\n", false},
        {"Host: 192.168.1.9\r\nOrigin: http://192.168.1.8\r\n", false},                    // another unit
        {"Host: 192.168.1.9\r\nOrigin: http://192.168.1.90\r\n", false},                   // longer, shorter
        {"Host: 192.168.1.90\r\nOrigin: http://192.168.1.9\r\n", false},
        {"Host: 192.168.1.9\r\nOrigin: http://192.168.1.9.evil.example\r\n", false},
        {"Host: 192.168.1.9\r\nOrigin: http://192.168.1.9:8080\r\n", false},
        {"Host: 192.168.1.9\r\nOrigin: ws://192.168.1.9\r\n", true},                       // the app's dev server passes /ws on
        {"Host: 192.168.1.9\r\nOrigin: https://192.168.1.9\r\n", true},
        {"Host: 192.168.1.9\r\nOrigin: ws://evil.example\r\n", false},
        {"Host: 192.168.1.9\r\nOrigin: 192.168.1.9\r\n", false},                           // no scheme
        {"Host: 192.168.1.9\r\nOrigin: ://192.168.1.9\r\n", false},
        {"Host: 192.168.1.9\r\nOrigin: http://evil.example://192.168.1.9\r\n", false},
        {"Host: 192.168.1.9\r\nOrigin: http://localhost:5320\r\n", false},
        {"Host: 192.168.1.9\r\nOrigin: http://localhost\r\n", false},
        {"Host: 192.168.1.9\r\nOrigin: null\r\n", false},
        {"Host: null\r\nOrigin: null\r\n", false},
        {"Host: 192.168.1.9\r\nOrigin: \r\n", false},
        {"Host: \r\nOrigin: http://\r\n", false},
        {"Host: :80\r\nOrigin: http://:80\r\n", false},
        {"Origin: http://192.168.1.9\r\n", false},                                          // no Host
        {"Host: 192.168.1.9\r\nOrigin: http://192.168.1.9 http://evil.example\r\n", false},
        {"Host: 192.168.1.9\r\nOrigin: http://evil.example\r\nOrigin: http://192.168.1.9\r\n", false},
        {"Origin: http://192.168.1.9\r\nOrigin: http://evil.example\r\nHost: 192.168.1.9\r\n", false},
        {"Host: 192.168.1.9\r\nHost: evil.example\r\nOrigin: http://evil.example\r\n", false},
        {"Host: evil.example\r\n", true},                                                  // a program, any Host
    };
    // one name on both, as after DNS rebinding: only an address or the unit's own name passes
    static const struct { const char *name; bool ok; } kBoth[] = {
        {"192.168.1.9", true}, {"0.0.0.0", true}, {"255.255.255.255", true}, {"169.254.10.200", true}, {"192.168.1.9:80", true},
        {"poweranalyzer-1a2b", true}, {"poweranalyzer-1a2b.local", true}, {"POWERANALYZER-1A2B.LOCAL", true}, {"PowerAnalyzer-1A2B:80", true},
        {"evil.example", false}, {"localhost", false}, {"evil.example:80", false}, {"192.168.1.9:8080", false}, {"poweranalyzer-1a2b.local:81", false},
        {"xpoweranalyzer-1a2b", false}, {"xpoweranalyzer-1a2b.local", false}, {"evil.poweranalyzer-1a2b.local", false},   // ends like it
        {"poweranalyzer-1a2bx", false}, {"poweranalyzer-1a2b.local.evil.example", false}, {"poweranalyzer-1a2b.evil.example", false},   // starts like it
        {"poweranalyzer-1a2b.localx", false}, {"poweranalyzer-1a2b.loca", false}, {"poweranalyzer-1a2b.", false}, {"poweranalyzer-1a2b.local.", false},
        {"poweranalyzer-1a2c", false}, {"poweranalyzer-1a2", false}, {"poweranalyzer", false}, {".local", false}, {"local", false},
        {"1.2.3", false}, {"1.2.3.4.5", false}, {"1.2.3.256", false}, {"1.2.3.999", false}, {"1.2.3.4x", false}, {"x1.2.3.4", false}, {"1.2.3.", false},   // digits, no address
        {"1.2.3.4.", false}, {".1.2.3.4", false}, {"1..2.3", false}, {"1.2.3.04", false}, {"1.2.3.0000", false}, {"1.2.3.4.evil.example", false}, {"16909060", false},
        {"4294967297.2.3.4", false}, {"1.2.3.-4", false}, {"[::1]", false}, {".", false}, {"...", false}, {"1", false},
        {"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.example", false},
    };
    for (const auto &t : kBoth) {
        for (int order = 0; order < 2; order++) {
            Http::Req         r;
            const std::string h = std::string("Host: ") + t.name + "\r\n", g = std::string("Origin: http://") + t.name + "\r\n";
            const std::string s = "POST /api/update/abort HTTP/1.1\r\n" + (order ? g + h : h + g) + "\r\n";
            CHECK(feedReq(r, s.c_str()) && (Http::sameSite(r, "poweranalyzer-1a2b") && !r.bad) == t.ok, "one name on both, want %d: %s", (int)t.ok, t.name);
        }
    }
    static const struct { const char *headers; bool ok; } k2[] = {
        {"Host: poweranalyzer-1a2b.local\r\nOrigin: http://poweranalyzer-1a2b\r\n", false},   // two sites for a browser
    };
    for (const auto &t : k2) {
        Http::Req         r;
        const std::string s = std::string("PUT /api/file/A.PAV HTTP/1.1\r\n") + t.headers + "\r\n";
        CHECK(feedReq(r, s.c_str()) && Http::sameSite(r, "poweranalyzer-1a2b") == t.ok, "origin, want %d: %s", (int)t.ok, t.headers);
    }
    for (const auto &t : k) {
        Http::Req         r;
        const std::string s = std::string("GET /ws/scpi HTTP/1.1\r\n") + t.headers + "\r\n";
        CHECK(feedReq(r, s.c_str()) && (Http::sameSite(r, "PowerAnalyzer-1a2B") && !r.bad) == t.ok, "origin, want %d: %s", (int)t.ok, t.headers);
    }
    Http::Req         r;   // longer than the line buffer keeps: the part that is kept must not pass for the whole
    const std::string h(200, 'a'), e = h + ".evil.example";
    std::string       s = "GET /ws/scpi HTTP/1.1\r\nHost: " + h + "\r\nOrigin: http://" + e + "\r\n\r\n";
    CHECK(feedReq(r, s.c_str()) && !Http::sameSite(r, "PowerAnalyzer-1a2B"), "long origin refused");
    s = "GET /ws/scpi HTTP/1.1\r\nOrigin: http://" + h + "\r\nHost: " + h + "\r\n\r\n";
    CHECK(feedReq(r, s.c_str()) && !Http::sameSite(r, "PowerAnalyzer-1a2B"), "long origin first, refused");
    s = "GET /ws/scpi HTTP/1.1\r\nHost: " + h + "\r\n\r\n";
    CHECK(feedReq(r, s.c_str()) && Http::sameSite(r, "PowerAnalyzer-1a2B") && !r.bad, "long host, no origin: allowed");
}

static void testHttp()
{
    Http::Req r;
    CHECK(feedReq(r, "GET /app.js?v=12 HTTP/1.1\r\nHost: pa\r\n\r\n"), "GET complete");
    CHECK(r.method == Http::Method::Get && strcmp(r.path, "/app.js") == 0 && r.cacheQ && !r.bad && !r.http10, "GET path, query cut, ?v=");
    CHECK(feedReq(r, "\r\nHEAD / HTTP/1.0\r\nConnection: keep-alive\r\n\r\n"), "leading empty line skipped");
    CHECK(r.method == Http::Method::Head && strcmp(r.path, "/") == 0 && r.http10 && r.connKeep && !r.cacheQ, "HEAD 1.0 keep-alive");
    CHECK(feedReq(r, "PUT /api/update/file/APP.JS HTTP/1.1\r\ncontent-LENGTH:  115650 \r\nExpect: 100-continue\r\n\r\n"), "PUT");
    CHECK(r.method == Http::Method::Put && r.hasLen && r.clen == 115650u && r.expect100, "PUT length, expect");
    CHECK(feedReq(r, "POST /x HTTP/1.1\r\nContent-Length: 5\r\nContent-Length: 6\r\n\r\n") && r.bad, "two lengths refused");
    CHECK(feedReq(r, "POST /x HTTP/1.1\r\nContent-Length: 5x\r\n\r\n") && r.bad, "bad length refused");
    CHECK(feedReq(r, "POST /x HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n") && r.chunked, "chunked seen");
    CHECK(feedReq(r, "GET / HTTP/2.0\r\n\r\n") && r.bad, "HTTP/2 request line refused");
    CHECK(feedReq(r, "GET /\r\n\r\n") && r.bad, "no version refused");
    CHECK(feedReq(r, "BREW /pot HTTP/1.1\r\n\r\n") && r.method == Http::Method::Other, "other method");
    std::string longp = "GET /" + std::string(60, 'a') + " HTTP/1.1\r\n\r\n";
    CHECK(feedReq(r, longp.c_str()) && r.longPath && !r.bad, "long path marked, not bad");
    std::string longl = "GET /" + std::string(200, 'a') + " HTTP/1.1\r\n\r\n";
    CHECK(feedReq(r, longl.c_str()) && r.longPath && !r.bad, "request line over the line buffer: 404, not 400");
    CHECK(feedReq(r, "GET /ws/scpi HTTP/1.1\r\nUpgrade: WebSocket\r\nConnection: keep-alive, Upgrade\r\n"
                     "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n"), "upgrade");
    CHECK(r.upgrade && r.connUpgrade && r.wsV13 && r.keyN == 24u, "upgrade fields");
    char acc[29];
    Http::wsAccept(r.key, r.keyN, acc);
    CHECK(strcmp(acc, "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") == 0, "accept from the parsed key %s", acc);
    CHECK(feedReq(r, "GET / HTTP/1.1\r\nConnection: closed\r\n\r\n") && !r.connClose, "token match is whole word");
    {   // review 12-21: over 255 header lines the line count must not wrap to 0 (it cleared "bad" and ate the end)
        std::string m = "GET / HTTP/1.1\r\n";
        for (int k = 0; k < 255; k++) {
            m += "X: y\r\n";
        }
        const std::string m255 = m + "\r\n";
        CHECK(feedReq(r, m255.c_str()) && r.bad, "255 header lines: the empty line ends it, bad");
        m += "X: " + std::string(200, 'z') + "\r\n\r\n";
        CHECK(feedReq(r, m.c_str()) && r.bad, "256 header lines, the last one long: still bad");
    }

    CHECK(Http::queryOnly("*IDN?", 5), "query");
    CHECK(Http::queryOnly("MEAS:VOLT?; :MEAS:CURR?", 23), "two queries");
    CHECK(!Http::queryOnly("VOLT 5", 6), "set refused");
    CHECK(!Http::queryOnly("*IDN?;OUTP ON", 13), "query then set refused");
    CHECK(Http::queryOnly("SYST:ERR? \"a;b\"", 15), "quoted ; ignored");
    CHECK(!Http::queryOnly("  ", 2) && !Http::queryOnly("", 0), "empty is not a query");
    CHECK(Http::queryOnly("  *OPC?  ", 9), "blanks around");
    /* net/Scpi runs each line of a message by itself: an open quote does not hide the next one */
    CHECK(!Http::queryOnly("*IDN? \"\nVOLT 5", 14) && !Http::queryOnly("VOLT 5 \"", 8) && !Http::queryOnly("*IDN? \"'\";OUTP ON;A? \"", 22), "set behind an open quote refused");
    CHECK(CardOps::unitFile("PANEL   BIN") && CardOps::unitFile("FONTS   BIN") && CardOps::unitFile("FW      PAF") && CardOps::unitFile("FWPANEL FLG") &&
              CardOps::unitFile("PA      VER") && !CardOps::unitFile("INTRO   PAV") && !CardOps::unitFile("PANELNEWBIN"), "files of the unit are not deleted");
    CHECK(CardOps::unitFile("PANELOLDBIN"), "the front panel firmware that goes back in is not deleted");

    // frames: RFC 6455 5.7 examples
    Http::WsRx w;
    Http::wsReset(w);
    const uint8_t hello[] = {0x81, 0x85, 0x37, 0xfa, 0x21, 0x3d, 0x7f, 0x9f, 0x4d, 0x51, 0x58};
    std::string got;
    uint8_t     ev = 0, all = 0, d = 0;
    for (uint8_t b : hello) {
        ev = Http::wsIn(w, b, d);
        all |= ev;
        if (ev & Http::kWsData) {
            got += (char)d;
        }
    }
    CHECK(got == "Hello" && (ev & Http::kWsEnd) && !(all & Http::kWsErr), "masked Hello");
    const uint8_t frag[] = {0x01, 0x83, 1, 2, 3, 4, 'H' ^ 1, 'e' ^ 2, 'l' ^ 3,   // text, not final
                            0x89, 0x80, 9, 9, 9, 9,                              // empty ping between the parts
                            0x80, 0x82, 0, 0, 0, 0, 'l', 'o'};                  // continuation, final
    Http::wsReset(w);
    got.clear();
    uint8_t ends = 0, ctl = 0;
    for (uint8_t b : frag) {
        ev = Http::wsIn(w, b, d);
        CHECK(!(ev & Http::kWsErr), "fragment error");
        if (ev & Http::kWsData) {
            got += (char)d;
        }
        ends = (uint8_t)(ends + ((ev & Http::kWsEnd) ? 1 : 0));
        ctl  = (uint8_t)(ctl + ((ev & Http::kWsCtl) ? 1 : 0));
    }
    CHECK(got == "Hello" && ends == 1 && ctl == 1 && w.ctlOp == 9, "fragmented with a ping inside");
    Http::wsReset(w);
    std::vector<uint8_t> big = {0x82, 0xFE, 0x01, 0x00, 0, 0, 0, 0};
    big.resize(8 + 256, 0x5A);
    size_t nData = 0;
    for (uint8_t b : big) {
        ev = Http::wsIn(w, b, d);
        nData += (ev & Http::kWsData) ? 1 : 0;
    }
    CHECK(nData == 256 && (ev & Http::kWsEnd), "16-bit length");
    Http::wsReset(w);
    CHECK(Http::wsIn(w, 0x81, d) == 0 && (Http::wsIn(w, 0x05, d) & Http::kWsErr), "unmasked client frame refused");
    Http::wsReset(w);
    CHECK(Http::wsIn(w, 0x80, d) == 0 && (Http::wsIn(w, 0x80, d) & Http::kWsErr), "continuation without a message refused");
    Http::wsReset(w);
    CHECK(Http::wsIn(w, 0x09, d) == 0 && (Http::wsIn(w, 0x80, d) & Http::kWsErr), "fragmented ping refused");
    Http::wsReset(w);
    CHECK(Http::wsIn(w, 0xC1, d) == 0 && (Http::wsIn(w, 0x80, d) & Http::kWsErr), "RSV bit refused");
    Http::wsReset(w);
    const uint8_t cl[] = {0x88, 0x82, 0, 0, 0, 0, 0x03, 0xE8};
    for (uint8_t b : cl) {
        ev = Http::wsIn(w, b, d);
    }
    CHECK((ev & Http::kWsCtl) && w.ctlOp == 8 && w.ctlN == 2 && w.ctl[0] == 0x03 && w.ctl[1] == 0xE8, "close 1000");
}


/* review follow-up: INDEX.HTM required, boot per contract, long card waits, the store queue */
static void testFollowUp()
{
    printf("follow-up: INDEX.HTM, boot, card waits, store queue\n");
    std::string ans;
    {   // the store is taken in turn, first come first served
        CHECK(WebStore::take(1), "free store taken");
        CHECK(!WebStore::take(2) && WebStore::position(2) == 1, "second waits at place 1");
        CHECK(!WebStore::take(3) && WebStore::position(3) == 2, "third waits at place 2");
        WebStore::give(1);
        CHECK(!WebStore::take(3), "third may not jump the queue");
        CHECK(WebStore::take(2) && WebStore::position(2) == 0, "second gets it");
        WebStore::give(2);
        CHECK(WebStore::take(3), "third gets it");
        CHECK(!WebStore::take(4), "fourth waits");
        WebStore::give(4);   // a waiter that leaves
        CHECK(WebStore::position(4) == 0xFF, "a waiter that gave up left the queue");
        WebStore::give(3);
        CHECK(WebStore::holder() == WebStore::kNobody, "store free");
    }
    const App oldA = makeApp("0.1.0", 31, false), newA = makeApp("0.2.0", 32, false);
    Disk dk = format(1, 4000, true);
    g_disk = &dk;
    boot();
    install(oldA);
    {   // begin refuses a PA.VER without INDEX.HTM
        const App noIdx = makeApp("0.3.0", 33, false, false);
        CHECK(request(WebUpdate::Kind::Begin, nullptr, std::vector<uint8_t>(noIdx.ver.begin(), noIdx.ver.end()), 100, &ans) == 400 &&
                  ans.find("INDEX.HTM") != std::string::npos, "no INDEX.HTM: 400 %s", ans.c_str());
        CHECK(!WebUpdate::staging(), "nothing staged after the refusal");
        CHECK(whichApp(oldA, newA) == 1, "app untouched after the refusal");
    }
    {   // boot with UPD/ and no COMMIT.FLG: UPD/ deleted, the app stays
        CHECK(request(WebUpdate::Kind::Begin, nullptr, std::vector<uint8_t>(newA.ver.begin(), newA.ver.end()), 500) == 200, "begin");
        CHECK(request(WebUpdate::Kind::File, newA.files[1].first.c_str(), newA.files[1].second, 1460) == 200, "one file staged");
        const uint32_t cleared = WebUpdate::stats().cleared;
        boot();
        CHECK(WebUpdate::stats().cleared == cleared + 1u, "boot deleted the uncommitted UPD/");
        FatW::stat(UPD, "PA      VER");
        CHECK(runFat() == FatW::Res::NotFound, "UPD/ gone");
        CHECK(!WebUpdate::staging(), "not staging after the start");
        CHECK(request(WebUpdate::Kind::File, newA.files[2].first.c_str(), newA.files[2].second, 1460) == 400, "file after the start: 400, begin again");
        CHECK(whichApp(oldA, newA) == 1, "old app after the boot clean-up");
        Check c = fsck(dk);
        CHECK(c.ok && c.leaks == 0, "fsck after the clean-up: %s leaks %u", c.why.c_str(), c.leaks);
    }
    {   // boot with UPD/COMMIT.FLG: the swap is finished
        FatW::mkdir(UPD);
        CHECK(runFat() == FatW::Res::Ok, "UPD made");
        char nm[11];
        for (auto &f : newA.files) {
            n83(f.first, nm);
            writeFile(UPD, nm, f.second);
        }
        writeFile(UPD, "PA      VER", std::vector<uint8_t>(newA.ver.begin(), newA.ver.end()));
        writeFile(UPD, "COMMIT  FLG", {});
        const uint32_t resumed = WebUpdate::stats().resumed;
        boot();
        CHECK(WebUpdate::stats().resumed == resumed + 1u, "boot finished the committed swap");
        CHECK(whichApp(oldA, newA) == 2, "new app after the boot");
        FatW::stat(UPD, "COMMIT  FLG");
        CHECK(runFat() == FatW::Res::NotFound, "UPD/ gone after the swap");
    }
    {   // every 4th card operation waits 70 s behind a clip: the update waits its turn, never fails
        g_busyEvery = 4u;
        g_busyMs    = 70000u;
        g_starts    = 0u;
        const uint32_t t0 = g_ms;
        CHECK(update(oldA, 1460), "update with 70 s card waits succeeds");
        g_busyEvery = 0u;
        g_busyUntil = g_ms;
        CHECK(whichApp(oldA, newA) == 1, "the update landed");
        CHECK(g_ms - t0 > 2u * CFG_WEB_UPD_IDLE_MS, "the waits were long (%u ms in all)", (unsigned)(g_ms - t0));
        Check c = fsck(dk);
        CHECK(c.ok && c.leaks == 0, "fsck after the slow update: %s leaks %u", c.why.c_str(), c.leaks);
    }
}

/* PA.VER is read in pieces: the whole of it in one task() pass took 24.5 ms from flash on the board (12-22) and the ADC
   reader fell behind. Passes counted from the last body byte to the next card operation. */
static uint32_t g_opStarts;
static bool countStart(const WebStore::Req &r) { g_opStarts++; return portStart(r); }
static void testVerPasses()
{
    printf("PA.VER in short passes\n");
    App a = makeApp("0.3.0", 3, false);
    a.ver.insert(a.ver.find("\"files\""), "\"notes\": \"" + std::string(3000, 'n') + "\", ");   // one long string: cut too
    Disk dk = format(1, 4000, true);
    g_disk = &dk;
    boot();
    const WebStore::Port port = {countStart, portPoll, g_buf, sizeof(g_buf)};
    WebStore::attach(&port);
    CHECK(WebUpdate::start(WebUpdate::Kind::Begin, nullptr, (uint32_t)a.ver.size()), "begin starts");
    for (size_t at = 0; at < a.ver.size();) {
        at += WebUpdate::body((const uint8_t *)a.ver.data() + at, (uint32_t)(a.ver.size() - at));
        if (at < a.ver.size()) { WebUpdate::task(); g_ms++; }
    }
    const uint32_t n0 = g_opStarts;
    uint32_t passes = 0;
    while (g_opStarts == n0 && !WebUpdate::answered() && passes < 100000u) { WebUpdate::task(); passes++; }
    const uint32_t per = (uint32_t)a.ver.size() / passes;
    CHECK(per <= 40u, "%u characters of PA.VER in a pass, at most 40", per);
    printf("  %u characters in %u passes\n", (unsigned)a.ver.size(), passes);
    for (int k = 0; k < 100000 && !WebUpdate::answered(); k++) { WebUpdate::task(); }
    CHECK(WebUpdate::status() == 200, "begin %s", WebUpdate::answer());
    WebUpdate::taken();
    WebStore::attach(&g_port);
}

/* A create that does not find the folder made just before (the upload on the board, 12-22): it fails, and says whether
   the folder is missing on the card or the read was bad. */
static void testDirMiss()
{
    printf("folder not found: why\n");
    for (int badRead = 0; badRead < 2; badRead++) {
        Disk dk = format(2, 4000, true);
        g_disk = &dk;
        FatW::init(g_work, 16);
        FatW::mkdir(UPD);
        CHECK(runFat() == FatW::Res::Ok, "mkdir");
        FatW::unmount();
        const uint32_t root = 2048u + 32u + 2u * ((4000u + 2u + 127u) / 128u);
        if (!badRead) { memset(dk.sec(root), 0, 512); }   // its write was lost
        FatW::create(UPD, "ENGINE  WSM");
        bool hit = false;
        FatW::Io r;
        while (FatW::result() == FatW::Res::Busy) {
            if (FatW::want(r)) {
                bool ok;
                io(r, ok);
                if (badRead && !hit && !r.write && r.lba == root) { memset(r.buf, 0, 512); hit = true; }
                FatW::done(ok);
            }
        }
        CHECK(FatW::result() == FatW::Res::NotFound, "the create fails either way");
        CHECK(FatW::dirMiss() == (badRead ? 1u : 2u), "bad read %d: told as %u", badRead, FatW::dirMiss());
    }
}

#ifndef WEB_TEST_PARTS   // test/sdwrite_test.cpp has its own
int main()
{
    testHash();
    testNames();
    testHttp();
    testOrigin();
    testFatW(1, true);
    testFatW(8, false);
    testFatW(64, true);
    testUpdate();
    testPowerCut();
    testSwapStopped();
    testIdle();
    testPutClip();
    testFollowUp();
    testVerPasses();
    testDirMiss();
    printf("web_test: %d checks, %d failed\n", g_ok + g_bad, g_bad);
    printf(g_bad ? "WEB TEST FAIL\n" : "WEB TEST PASS\n");
    return g_bad ? 1 : 0;
}
#endif
