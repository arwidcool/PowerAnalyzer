/*
 * test/net/net_tap.cpp - the firmware's network stack (src/net) on a Linux TAP device, so the real Linux TCP stack and
 * PyVISA can talk to it. The instrument is a model: samples at 800 kSPS, an output that takes 50 ms to come on.
 *   net_tap <tap name> [static ip] [loss %] [seconds]
 * Run by test/net/run.sh. Nothing of this is in the firmware.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/if.h>
#include <linux/if_tun.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include <deque>
#include <vector>

#include "board_config.h"
#include "net/Net.h"
#include "net/Scpi.h"
#include "net/Services.h"

namespace {

int      s_fd;
unsigned s_loss;      /* 1/10 % */
uint8_t  s_tx[1600];
unsigned s_left;      /* frames this pass, like the descriptors */
uint32_t s_dropped;

uint64_t us64()
{
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}
/* start near the wrap of every counter the firmware has */
const uint64_t kBase = us64();
uint32_t us() { return (uint32_t)(us64() - kBase + 0xFFFFFFFFull - 20000000ull); }
uint32_t ms() { return (uint32_t)((us64() - kBase) / 1000u + 0xFFFFFFFFull - 15000ull); }
uint32_t rnd()
{
    static bool s_one;
    if (!s_one) {
        s_one = true;
        return 0xFFFFF000u;   /* the first connection wraps its sequence numbers at once */
    }
    return ((uint32_t)rand() << 16) ^ (uint32_t)rand() ^ us();
}
bool lost() { return s_loss && (unsigned)(rand() % 1000) < s_loss; }

uint8_t *txBuf() { return s_left ? s_tx : nullptr; }
void txSend(uint16_t n)
{
    s_left--;
    if (lost()) {
        s_dropped++;
        return;
    }
    (void)!write(s_fd, s_tx, n);
}

/* ---- samples: code = low 16 bits of the frame number * 7, flag = channel */
uint16_t s_codes[CFG_ACQ_RING];
uint8_t  s_flags[CFG_ACQ_RING];
bool     s_acq;
uint32_t s_run, s_done;
uint64_t s_t0;

void sampleTask()
{
    if (!s_acq) {
        return;
    }
    const uint32_t now = (uint32_t)((us64() - s_t0) * 8u / 10u);
    for (; s_done != now; s_done++) {
        s_codes[s_done % CFG_ACQ_RING] = (uint16_t)(s_done * 7u);
        s_flags[s_done % CFG_ACQ_RING] = (uint8_t)((s_done & 1u) ? 3u : 0u);
    }
}
void view(Services::View &v)
{
    v = {};
    v.run  = s_run;
    v.done = v.dma = s_done;
    v.from = 0u;   /* the real Acq gives the start of the run, not the oldest sample still there */
    v.on   = s_acq;
    v.lag  = 2u;
}
void console(char *line)
{
    char b[200];
    const int n = snprintf(b, sizeof(b), "ran: %s\r\n", line);
    Services::text(b, (size_t)n);
}

/* ---- the instrument */
uint32_t     s_mv, s_ma, s_ovp = 16000000u;
uint8_t      s_range;
bool         s_sense, s_dis;
ScpiDev::Out s_out;
const char  *s_why;
uint32_t     s_outAt, s_setAt, s_measAt;
bool         s_meas;

}  // namespace

namespace ScpiDev {
void idn(char *d, size_t n) { snprintf(d, n, "PowerAnalyzer,SMU,TEST,0.0"); }
const char *setVolt(uint32_t v) { s_mv = v; s_setAt = ::ms(); return nullptr; }
const char *setCurr(uint32_t v) { s_ma = v; return nullptr; }
const char *setOvp(uint32_t v) { s_ovp = v; return nullptr; }
const char *setSense(bool on) { s_sense = on; return nullptr; }
const char *setRange(uint8_t r) { s_range = r; return nullptr; }
const char *discharge(bool on)
{
    if (on && s_out != Out::Off) {
        return "output on";
    }
    s_dis = on;
    return nullptr;
}
const char *acq(bool on)
{
    if (on && !s_acq) {
        s_run++;
        s_done = 0u;
        s_t0   = us64();
    }
    s_acq = on;
    return nullptr;
}
const char *output(bool on)
{
    s_why = nullptr;
    if (!on) {
        s_why = s_out == Out::Starting ? "turned off" : nullptr;
        s_out = Out::Off;
        return nullptr;
    }
    if (s_ma == 0u) {
        return "set CURR first";
    }
    if (s_out == Out::Off) {
        s_out   = Out::Starting;
        s_outAt = ::ms();
    }
    return nullptr;
}
void        reset() { s_out = Out::Off; s_mv = s_ma = 0u; s_range = 0u; s_sense = false; }
uint32_t    volt() { return s_mv; }
uint32_t    curr() { return s_ma; }
uint32_t    ovp() { return s_ovp; }
bool        sense() { return s_sense; }
bool        discharging() { return s_dis; }
uint8_t     rangeSet() { return s_range; }
uint8_t     rangeNow() { return s_range ? s_range : 3u; }
bool        acqOn() { return s_acq; }
const char *outWhy() { return s_why; }
Out         out()
{
    if (s_out == Out::Starting && ::ms() - s_outAt > 50u) {
        s_out = s_mv > 15000000u ? Out::Off : Out::On;   /* over 15 V: the model's way to fail */
        s_why = s_out == Out::Off ? "self-test not passed" : nullptr;
    }
    return s_out;
}
bool settled() { return out() != Out::Starting && ::ms() - s_setAt > 20u; }
bool measStart(uint32_t)
{
    if (s_meas && ::ms() - s_measAt < 1000u) {
        return false;
    }
    s_meas   = true;
    s_measAt = ::ms();
    return true;
}
bool measDone(bool &ok, Meas &m)
{
    if (!s_meas || ::ms() - s_measAt < 10u) {
        return false;
    }
    s_meas = false;
    ok     = true;
    m      = {s_out == Out::On ? (int32_t)s_mv : -1234, s_out == Out::On ? (int64_t)s_ma * 1000 - 1 : -5, false};
    return true;
}
uint8_t fault(uint8_t i, const char *&name)
{
    static const char *const kN[2] = {"OVP", "fonts"};
    name = i < 2u ? kN[i] : nullptr;
    return i < 2u ? (uint8_t)(33u + i) : (uint8_t)0u;
}
void     clearFaults() {}
void     panel(int32_t v[7])
{
    const int32_t k[7] = {2, 23639, 55, 1200, 40, 253, 129};
    for (int i = 0; i < 7; i++) {
        v[i] = k[i];
    }
}
uint32_t hardware(uint32_t &vin, uint32_t &pump)
{
    vin  = 24000u;
    pump = 8400u;
    return 5u;
}
uint16_t questionable() { return 0u; }
}  // namespace ScpiDev

int main(int argc, char **argv)
{
    s_fd = open("/dev/net/tun", O_RDWR | O_NONBLOCK);
    ifreq r{};
    r.ifr_flags = IFF_TAP | IFF_NO_PI;
    strncpy(r.ifr_name, argv[1], IFNAMSIZ - 1);
    if (s_fd < 0 || ioctl(s_fd, TUNSETIFF, &r) < 0) {
        perror("tap");
        return 1;
    }
    static const char *const kTxt[] = {"txtvers=1", "Manufacturer=PowerAnalyzer", "Model=PowerAnalyzer V1.0",
                                       "SerialNumber=0011223344556677", "FirmwareVersion=0.4.0+abcdef0"};
    Net::Id id{{0x02, 0x11, 0x22, 0x33, 0x1a, 0x2b}, "poweranalyzer-1a2b", "PowerAnalyzer 1A2B", kTxt, 5u,
               Services::kServices, Services::kServiceCount};
    Net::begin({txBuf, txSend, ms, rnd, false}, id);
    Services::begin({view, s_codes, s_flags, ms, us, console});
    unsigned a, b, c, d;
    if (argc > 2 && sscanf(argv[2], "%u.%u.%u.%u", &a, &b, &c, &d) == 4) {
        Net::setStatic(a << 24 | b << 16 | c << 8 | d, 0xFFFFFF00u);
    }
    s_loss             = argc > 3 ? (unsigned)(atof(argv[3]) * 10.0) : 0u;
    const unsigned sec = argc > 4 ? (unsigned)atoi(argv[4]) : 600u;
    usleep(300000);   /* the test script brings the device up */
    Net::link(true);
    uint32_t     ip = 0u;
    const uint64_t t0 = us64();
    while (us64() - t0 < sec * 1000000ull) {
        s_left = CFG_ETH_TX_BUFS;
        uint8_t f[1600];
        for (int k = 0; k < (int)CFG_ETH_RX_BUFS; k++) {
            const ssize_t n = read(s_fd, f, sizeof(f));
            if (n <= 0) {
                break;
            }
            if (!lost()) {
                uint8_t *x = (uint8_t *)malloc((size_t)n);   /* exact size: the sanitizer sees any read past the frame */
                memcpy(x, f, (size_t)n);
                Net::input(x, (uint16_t)n);
                free(x);
            }
        }
        sampleTask();
        Services::task();
        Net::task();
        if (Net::ip() != ip) {
            ip = Net::ip();
            printf("ip %u.%u.%u.%u kind %u\n", ip >> 24, ip >> 16 & 255u, ip >> 8 & 255u, ip & 255u, (unsigned)Net::addrKind());
            fflush(stdout);
        }
        usleep(100);
    }
    const Net::Stats &s = Net::stats();
    printf("rx %u tx %u bad %u rto %u fast %u ooo %u refused %u resets %u dropped %u\n", s.rx, s.tx, s.rxBad, s.rto, s.fast,
           s.dropOoo, s.refused, s.resets, s_dropped);
    return 0;
}
