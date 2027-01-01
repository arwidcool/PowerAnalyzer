// hislip_end_test.cpp - a command that ends with an empty DataEnd message: VISA sends the end by itself when the text went before it.
// The real net/Hislip.cpp. The command must run, and the next one stand alone. Build: as httpfile_test in test/host_tests.bat.
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "net/Hislip.cpp"
static int g_bad;
static void check(bool ok, const char *name) { printf("%s  %s\n", ok ? "PASS" : "FAIL", name); g_bad += ok ? 0 : 1; }
static std::string g_in[4], g_out[4];
static bool        g_open[4];
static std::vector<std::string> g_lines;
namespace Net {
bool     open(Slot s) { return g_open[s]; }
uint32_t conn(Slot s) { return 1u + s; }
void     close(Slot s) { g_open[s] = false; }
uint32_t space(Slot) { return 4000u; }
bool     peerDone(Slot) { return false; }
uint32_t read(Slot s, uint8_t *d, uint32_t n) { n = n < g_in[s].size() ? n : (uint32_t)g_in[s].size(); memcpy(d, g_in[s].data(), n); g_in[s].erase(0, n); return n; }
uint32_t write(Slot s, const void *d, uint32_t n) { g_out[s].append((const char *)d, n); return n; }
}
namespace Services { bool turn(uint8_t) { return true; } }
namespace Scpi {   // the line reader of net/Scpi.cpp, one line at a time
void     reset(Session &s) { s = Session{}; }
void     clear(Session &s) { s.next = nullptr; s.ready = false; s.inN = 0; }
bool     busy(const Session &s) { return s.next != nullptr || s.ready; }
uint32_t feed(Session &s, const uint8_t *d, uint32_t n, bool end)
{
    if (busy(s)) return 0u;
    uint32_t i = 0; bool line = false;
    while (i < n && !line) { const char c = (char)d[i++]; if (c == '\n') line = true; else s.in[s.inN++] = c; }
    if (!line && !(end && i == n)) return i;
    s.in[s.inN] = 0;
    if (s.inN) s.next = s.in;
    return i;
}
void     task(Session &s) { if (s.next) { g_lines.push_back(s.in); s.next = nullptr; s.inN = 0; } }
void     taken(Session &s) { s.ready = false; }
uint8_t  stb(Session &, bool) { return 0; }
void     error(Session &, int16_t code, const char *) { printf("  error %d\n", code); }
}
static void msg(int ch, uint8_t type, uint8_t ctl, uint32_t par, const std::string &d = "")
{
    const uint32_t n = (uint32_t)d.size();
    const char h[16] = {'H', 'S', (char)type, (char)ctl, (char)(par >> 24), (char)(par >> 16), (char)(par >> 8), (char)par, 0, 0, 0, 0, (char)(n >> 24), (char)(n >> 16), (char)(n >> 8), (char)n};
    g_in[ch].append(h, 16); g_in[ch] += d;
}
static void go() { for (int i = 0; i < 50; i++) Hislip::task(); }
int main()
{
    Hislip::begin(0, [] { return 0u; });
    g_open[0] = g_open[1] = true;
    msg(0, mInitialize, 0, 0x01000000u, "hislip0"); go();
    const uint32_t id = g_out[0].size() >= 8 ? g32((const uint8_t *)g_out[0].data() + 4) & 0xFFFFu : 0u;
    msg(1, mAsyncInitialize, 0, id); go();
    msg(0, mData, 0, 2, "OUTP OFF"); msg(0, mDataEnd, 0, 2); msg(0, mDataEnd, 0, 4, "*CLS"); go();
    check(g_lines == std::vector<std::string>{"OUTP OFF", "*CLS"}, "text, then an empty end: the command runs, the next one is its own");
    for (const std::string &l : g_lines) printf("  ran: %s\n", l.c_str());
    g_lines.clear(); msg(0, mDataEnd, 0, 6); msg(0, mDataEnd, 0, 8, "*CLS\n"); msg(0, mDataEnd, 0, 10); msg(0, mDataEnd, 0, 12, "*TRG"); go();
    check(g_lines == std::vector<std::string>{"*CLS", "*TRG"}, "an empty end alone is nothing");
    msg(0, mData, 0, 14, "HALF"); go(); g_lines.clear();
    msg(1, mAsyncDeviceClear, 0, 0); go(); msg(0, mDataEnd, 0, 14); msg(0, mDeviceClearComplete, 0, 0); go(); msg(0, mDataEnd, 0, 2, "*CLS"); go();
    check(g_lines == std::vector<std::string>{"*CLS"}, "an empty end during a device clear holds nothing up");
    printf("HISLIP END TEST %s\n", g_bad ? "FAIL" : "PASS");
    return g_bad;
}
