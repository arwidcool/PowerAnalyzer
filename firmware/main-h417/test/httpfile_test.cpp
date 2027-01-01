// httpfile_test.cpp - a file of the web app goes out while it changes on the card, or is shorter there than its entry says. The real
// net/Http.cpp, HttpParse.cpp, WebStore.cpp and Hash.cpp; connections and the card are played here. What must hold: a client never
// takes the bytes of one answer for another, and never gets a file put together from two. Build: test/host_tests.bat.
#include <stdio.h>
#include <string.h>

#include <string>

#include "../src/net/Http.cpp"

static int g_bad;
static void check(bool ok, const char *name)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    g_bad += ok ? 0 : 1;
}

// ---- the connection: slot 0 of four
static std::string g_in, g_out;
static bool        g_open = true, g_aborted;
static uint32_t    g_ms, g_room = 4096u;   // g_room: what the client takes a pass
namespace Net {
bool     open(Slot s) { return s == 0u && g_open; }
uint32_t conn(Slot) { return 1u; }
uint32_t peer(Slot) { return 1u; }
uint32_t avail(Slot s) { return s == 0u ? (uint32_t)g_in.size() : 0u; }
uint32_t peek(Slot, uint8_t *d, uint32_t n) { n = n < g_in.size() ? n : (uint32_t)g_in.size(); memcpy(d, g_in.data(), n); return n; }
uint32_t read(Slot s, uint8_t *d, uint32_t n) { n = peek(s, d, n); g_in.erase(0, n); return n; }
void     skip(Slot, uint32_t n) { g_in.erase(0, n); }
bool     peerDone(Slot) { return false; }
uint32_t space(Slot) { return g_room; }
uint32_t write(Slot, const void *d, uint32_t n) { g_out.append((const char *)d, n); g_room -= n; return n; }
void     close(Slot) { g_open = false; }
void     abort(Slot) { g_open = false; g_aborted = true; }
bool     setTx(Slot, uint8_t *, uint32_t) { return true; }
uint8_t  waiting() { return 0u; }
const char *host() { return "unit"; }
}  // namespace Net
namespace Hislip { bool locked() { return false; } }
namespace Services {
bool turn(uint8_t) { return true; }
bool scpiPeer(uint32_t, bool &) { return false; }
void streamOpen(Stream &, Net::Slot, bool, uint8_t *, uint32_t, uint8_t, bool) {}
bool streamRing(Net::Slot, uint8_t *, uint32_t) { return true; }
void streamPump(Stream &, Net::Slot) {}
}  // namespace Services
namespace Scpi {
bool busy(const Session &) { return false; }
void error(Session &, int16_t, const char *) {}
uint32_t feed(Session &, const uint8_t *, uint32_t n, bool) { return n; }
void task(Session &) {}
void taken(Session &) {}
void reset(Session &) {}
void clear(Session &) {}
}  // namespace Scpi
namespace ScpiDev { uint32_t settingsCount() { return 0u; } }
namespace FwUpdate {
const char *check() { return nullptr; }
const char *start(uint8_t) { return nullptr; }
const char *back() { return nullptr; }
void        seen() {}
const char *status() { return "{}"; }
}  // namespace FwUpdate
static WebUpdate::Stats g_upd;
namespace WebUpdate {
void begin(uint32_t (*)()) {}
bool boot() { return true; }
bool booting() { return false; }
bool staging() { return false; }
bool start(Kind, const char *, uint32_t) { return false; }
uint32_t room() { return 0u; }
uint32_t body(const uint8_t *, uint32_t) { return 0u; }
void cancel() {}
void task() {}
bool answered() { return false; }
uint16_t status() { return 200u; }
const char *answer() { return "{}"; }
void taken() {}
const Stats &stats() { return g_upd; }
}  // namespace WebUpdate

// ---- the card: one file
static std::string g_file;
static uint32_t    g_says, g_size, g_got;   // g_says: the size in its entry
alignas(16) static uint8_t g_buf[CFG_WEB_IO_BYTES];
static bool cardStart(const WebStore::Req &r)
{
    g_size = g_says;
    g_got  = r.op != WebStore::Op::Read || r.off >= g_file.size() ? 0u : (uint32_t)(g_file.size() - r.off < r.len ? g_file.size() - r.off : r.len);
    memcpy(g_buf, g_file.data() + r.off, g_got);
    return true;
}
static WebStore::Res cardPoll(uint32_t &size, uint32_t &got) { size = g_size; got = g_got; return WebStore::Res::Ok; }

static uint32_t ms() { return g_ms; }
static void     pass() { g_ms++; g_room = 4096u; Http::task(); }
static void     file(char c, uint32_t n) { g_file.assign(n, c); g_says = n; }

// A client that reads as RFC 9112 says: the head, then as many bytes as it promises. false = the connection ended before that
static bool answer(std::string &body)
{
    for (int k = 0; k < 3000; k++) {
        const size_t e = g_out.find("\r\n\r\n");
        if (e != std::string::npos) {
            const size_t l = g_out.find("Content-Length: ");
            const size_t n = (size_t)strtoul(g_out.c_str() + l + 16, nullptr, 10);
            if (g_out.size() >= e + 4 + n) {
                body = g_out.substr(e + 4, n);
                g_out.erase(0, e + 4 + n);
                return true;
            }
        }
        if (!g_open) {
            return false;
        }
        pass();
    }
    return false;
}
static void ask(const char *name) { g_in += std::string("GET /") + name + " HTTP/1.1\r\nHost: unit\r\n\r\n"; }
static void fresh() { g_open = false; pass(); g_open = true; g_aborted = false; g_in.clear(); g_out.clear(); pass(); }

int main()
{
    static const WebStore::Port port = {cardStart, cardPoll, g_buf, sizeof g_buf, nullptr, nullptr, nullptr};
    static uint8_t tx0[4], ws[4];
    static char    msg[CFG_WEB_WS_SCPI * CFG_SCPI_LINE];
    WebStore::attach(&port);
    Http::begin(0u, tx0, ws, msg, ms);
    pass();

    std::string a, b;
    file('o', 40000u);
    ask("APP.JS"); ask("APP.JS");
    check(answer(a) && answer(b) && a == g_file && b == g_file, "two files in a row on one connection");

    static const uint32_t kNew[] = {10000u, 40000u, 70000u};
    for (const uint32_t n : kNew) {   /* the new app's file: shorter, as long, longer */
        fresh();
        file('o', 40000u);
        ask("APP.JS"); ask("APP.JS");
        for (int k = 0; k < 4; k++) pass();   /* a part of it is out */
        file('n', n);                         /* the update is committed */
        g_upd.swaps++;
        const bool got = answer(a), next = got && answer(b);
        char t[96];
        snprintf(t, sizeof t, "changed to %u bytes in the middle: cut off, or one of the two whole", (unsigned)n);
        check(!got || ((a == std::string(40000u, 'o') || a == g_file) && next && b == g_file), t);
    }

    fresh();
    file('o', 40000u);
    g_says = 60000u;   /* a damaged card: the entry promises more */
    ask("APP.JS"); ask("APP.JS");
    check(!answer(a) && !g_open, "shorter than its entry: the connection ends, the next answer is not taken for the rest");

    fresh();
    file('o', 0u);
    ask("APP.JS"); ask("APP.JS");
    check(answer(a) && answer(b) && a.empty() && b.empty(), "an empty file");
    printf(g_bad ? "HTTP FILE TEST FAIL\n" : "HTTP FILE TEST PASS\n");
    return g_bad ? 1 : 0;
}
