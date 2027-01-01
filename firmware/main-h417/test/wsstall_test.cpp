// wsstall_test.cpp - a client whose WebSocket never opens: its last answer is still on its way and it takes nothing more.
// The real net/Http.cpp. What must hold: after CFG_WEB_STALL_MS it is dropped, as every other connection that takes nothing, and the next
// page gets the live stream. Build: as httpfile_test in test/host_tests.bat.
#include <stdio.h>
#include <string.h>
#include <string>
#include "net/Http.cpp"
static int g_bad;
static void check(bool ok, const char *name) { printf("%s  %s\n", ok ? "PASS" : "FAIL", name); g_bad += ok ? 0 : 1; }
static std::string g_in[4], g_out[4];
static bool        g_open[4], g_aborted[4], g_stuck[4];   // stuck: nothing in flight is confirmed, no room
static uint32_t    g_ms;
namespace Net {
bool     open(Slot s) { return g_open[s]; }
uint32_t conn(Slot s) { return 1u + s; }
uint32_t peer(Slot s) { return 1u + s; }
uint32_t avail(Slot s) { return (uint32_t)g_in[s].size(); }
uint32_t peek(Slot s, uint8_t *d, uint32_t n) { n = n < g_in[s].size() ? n : (uint32_t)g_in[s].size(); memcpy(d, g_in[s].data(), n); return n; }
uint32_t read(Slot s, uint8_t *d, uint32_t n) { n = peek(s, d, n); g_in[s].erase(0, n); return n; }
void     skip(Slot s, uint32_t n) { g_in[s].erase(0, n); }
bool     peerDone(Slot) { return false; }
uint32_t space(Slot s) { return g_stuck[s] ? 0u : 4096u; }
uint32_t write(Slot s, const void *d, uint32_t n) { g_out[s].append((const char *)d, n); return n; }
void     close(Slot s) { g_open[s] = false; }
void     abort(Slot s) { g_open[s] = false; g_aborted[s] = true; }
bool     setTx(Slot s, uint8_t *, uint32_t) { return !g_stuck[s]; }
uint8_t  waiting() { return 0u; }
const char *host() { return "unit"; }
}  // namespace Net
const char *host() { return "unit"; }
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
static void     pass() { g_ms++; Http::task(); }
static void     ws(uint8_t s, const char *path)
{
    g_in[s] += std::string("GET ") + path + " HTTP/1.1\r\nHost: unit\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
               "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";
}
int main()
{
    static const WebStore::Port port = {cardStart, cardPoll, g_buf, sizeof g_buf, nullptr, nullptr, nullptr};
    static uint8_t tx0[4], wsb[4];
    static char    msg[CFG_WEB_WS_SCPI * CFG_SCPI_LINE];
    WebStore::attach(&port);
    Http::begin(0u, tx0, wsb, msg, ms);
    pass();
    g_open[0] = true; g_stuck[0] = true;
    ws(0u, "/ws/stream");
    for (uint32_t k = 0; k < 6u * CFG_WEB_STALL_MS; k++) pass();   /* a minute */
    check(!g_open[0], "a stream WebSocket that cannot open is dropped after CFG_WEB_STALL_MS");
    g_open[1] = true;
    ws(1u, "/ws/stream");
    for (int k = 0; k < 200; k++) pass();
    printf("  the next page got: %.40s\n", g_out[1].c_str());
    check(g_out[1].compare(0, 12, "HTTP/1.1 101") == 0, "the next page gets the live stream");

    /* the same with /ws/scpi: it holds a session, and as the oldest one it is the page that drives */
    g_open[2] = true; g_stuck[2] = true;
    ws(2u, "/ws/scpi");
    for (uint32_t k = 0; k < 6u * CFG_WEB_STALL_MS; k++) pass();
    check(!g_open[2], "a SCPI WebSocket that cannot open is dropped after CFG_WEB_STALL_MS");
    check(Http::scpiClients() <= 1u, "and no longer counts as a client");
    printf(g_bad ? "WS STALL TEST FAIL\n" : "WS STALL TEST PASS\n");
    return g_bad ? 1 : 0;
}
