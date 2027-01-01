// webtwo_test.cpp - two pages and one update: a page goes away while its request still runs, and another one asks. The second is refused, and
// that is what it must be told, whatever the first request ends with in the meantime. The real net/Http.cpp, HttpParse.cpp, WebUpdate.cpp,
// WebStore.cpp and Hash.cpp; connections and the card are played here. Build: test/host_tests.bat.
#include <stdio.h>
#include <string.h>

#include <string>

#include "../src/net/Http.cpp"

// ---- the connections
static std::string g_in[8], g_out[8];
static bool        g_open[8];
static uint32_t    g_conn[8], g_ms;
namespace Net {
bool     open(Slot s) { return g_open[s]; }
uint32_t conn(Slot s) { return g_conn[s]; }
uint32_t peer(Slot) { return 1u; }
uint32_t avail(Slot s) { return (uint32_t)g_in[s].size(); }
uint32_t peek(Slot s, uint8_t *d, uint32_t n) { n = n < g_in[s].size() ? n : (uint32_t)g_in[s].size(); memcpy(d, g_in[s].data(), n); return n; }
uint32_t read(Slot s, uint8_t *d, uint32_t n) { n = peek(s, d, n); g_in[s].erase(0, n); return n; }
void     skip(Slot s, uint32_t n) { g_in[s].erase(0, n); }
bool     peerDone(Slot) { return false; }
uint32_t space(Slot) { return 4096u; }
uint32_t write(Slot s, const void *d, uint32_t n) { g_out[s].append((const char *)d, n); return n; }
void     close(Slot s) { g_open[s] = false; }
void     abort(Slot s) { g_open[s] = false; }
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
bool        busy() { return false; }
const char *status() { return "{}"; }
}  // namespace FwUpdate

// ---- the card: nothing on it, every operation takes some passes; g_res: what an operation that finds something missing says
static WebStore::Res g_res = WebStore::Res::NotFound;
static uint32_t      g_left;
alignas(16) static uint8_t g_buf[CFG_WEB_IO_BYTES];
static uint32_t      g_ops;   // the first one of a boot check finds nothing, the next one fails
static bool cardStart(const WebStore::Req &) { g_left = 10u; g_ops++; return true; }
static WebStore::Res cardPoll(uint32_t &size, uint32_t &got) { size = got = 0u; return g_left != 0u && --g_left != 0u ? WebStore::Res::Busy : g_ops == 1u ? WebStore::Res::NotFound : g_res; }

static uint32_t ms() { return g_ms; }
static void     pass(uint32_t n = 1u) { while (n--) { g_ms++; Http::task(); } }
static void     dial(uint8_t s) { g_open[s] = true; g_conn[s]++; g_in[s].clear(); g_out[s].clear(); }

int main()
{
    static const WebStore::Port port = {cardStart, cardPoll, g_buf, sizeof g_buf, nullptr, nullptr, nullptr};
    static uint8_t tx[CFG_WEB_SLOTS * CFG_WEB_TX], ws[4];
    static char    msg[CFG_WEB_WS_SCPI * CFG_SCPI_LINE];
    WebStore::attach(&port);
    Http::begin(0u, tx, ws, msg, ms);
    pass(200u);

    int bad = 0, refused = 0;
    for (int boot = 0; boot < 2; boot++) {
        for (uint32_t k = 0; k < 40u; k++) {   /* the second page asks k passes after the first one's job began */
            g_res = boot ? WebStore::Res::IoError : WebStore::Res::NotFound;
            if (boot) {
                g_ops = 0u;
                while (!WebUpdate::boot()) pass();   /* a card came: the boot check is a job too, here it fails */
            } else {
                dial(0u);
                g_in[0] = "POST /api/update/abort HTTP/1.1\r\nHost: unit\r\n\r\n";
                pass(3u);
                g_open[0] = false;   /* the page is closed */
            }
            pass(k);
            dial(1u);
            g_in[1] = "POST /api/update/commit HTTP/1.1\r\nHost: unit\r\n\r\n";
            for (int i = 0; i < 300 && g_out[1].find("}") == std::string::npos; i++) pass();
            const std::string a = g_out[1].substr(0, 12) + " " + (g_out[1].find("{") == std::string::npos ? "" : g_out[1].substr(g_out[1].find("{")));
            const bool right = a == "HTTP/1.1 409 {\"ok\":false,\"error\":\"another update request runs\"}" || a == "HTTP/1.1 503 {\"ok\":false,\"error\":\"finishing the last update\"}" ||
                               a == "HTTP/1.1 400 {\"ok\":false,\"error\":\"no update begun\"}";
            refused += a.find(" 409 ") != std::string::npos || a.find(" 503 ") != std::string::npos;
            if (!right) {
                printf("FAIL  %s, asked %u passes later: %s\n", boot ? "the boot check runs" : "another page's abort runs", (unsigned)k, a.c_str());
            }
            bad += !right;
            g_open[1] = false;
            pass(200u);
        }
    }
    printf("  %d of 80 came while the other one ran\n", refused);
    bad += refused < 10;
    printf(bad ? "WEB TWO TEST FAIL: %d\n" : "WEB TWO TEST PASS\n", bad);
    return bad ? 1 : 0;
}
