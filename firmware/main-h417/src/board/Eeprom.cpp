#include "board/Eeprom.h"

#include <string.h>

#include "board/I2c4.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "board_config.h"
#include "pa_age.h"
#include "pa_cold.h"

namespace {

enum class St : uint8_t { Idle, Issue, Flight, Wait, Poll, PollFlight };

St                s_st;
bool              s_write;
bool              s_probe;
uint16_t          s_addr;
uint16_t          s_left;
uint8_t          *s_rb;
const uint8_t    *s_wb;
uint8_t           s_chunk;
uint32_t          s_t0;
Eeprom::DoneFn    s_done;
void             *s_ctx;
volatile bool     s_cbDone;
volatile bool     s_cbOk;

/* I2c4 calls this in interrupt context: copy the data now, the rest is task()'s */
void cb(bool ok, const uint8_t *rx, uint8_t nr, void *)
{
    if (ok && !s_write && nr != 0u && s_rb != nullptr) {
        memcpy(s_rb, rx, s_chunk);
    }
    s_cbOk   = ok;
    s_cbDone = true;
}

PA_COLD bool begin(uint16_t addr, uint16_t n, bool wr, Eeprom::DoneFn done, void *ctx)
{
    if (s_st != St::Idle || (uint32_t)addr + n > CFG_EEPROM_BYTES) {
        return false;
    }
    s_write  = wr;
    s_probe  = false;
    s_addr   = addr;
    s_left   = n;
    s_done   = done;
    s_ctx    = ctx;
    s_cbDone = false;
    s_st     = St::Issue;
    return true;
}

PA_COLD void finish(bool ok)
{
    s_st = St::Idle;
    if (s_done) {
        s_done(ok, s_ctx);
    }
}

PA_COLD void issue()
{
    uint8_t tx[2 + CFG_EEPROM_PAGE] = {(uint8_t)(s_addr >> 8), (uint8_t)s_addr};
    if (s_left == 0u) {
        finish(true);
        return;
    }
    if (s_write) {
        uint16_t c = CFG_EEPROM_PAGE - (s_addr % CFG_EEPROM_PAGE);
        s_chunk    = (uint8_t)(s_left < c ? s_left : c);
        memcpy(tx + 2, s_wb, s_chunk);
        if (I2c4::start(CFG_EEPROM_ADDR, tx, (uint8_t)(2u + s_chunk), 0u, cb, nullptr)) {
            s_st = St::Flight;
        }
        return;
    }
    s_chunk = (uint8_t)(s_left < CFG_EEPROM_PAGE ? s_left : CFG_EEPROM_PAGE);
    if (s_left - s_chunk == 1u) {
        s_chunk--;   /* the bus reads 0 or 2 or more bytes */
    }
    if (I2c4::start(CFG_EEPROM_ADDR, tx, 2u, s_chunk < 2u ? 2u : s_chunk, cb, nullptr)) {
        s_st = St::Flight;
    }
}

}  // namespace

namespace Eeprom {

PA_COLD bool read(uint16_t addr, uint8_t *buf, uint16_t n, DoneFn done, void *ctx)
{
    if (!begin(addr, n, false, done, ctx)) {
        return false;
    }
    s_rb = buf;
    return true;
}

PA_COLD bool write(uint16_t addr, const uint8_t *data, uint16_t n, DoneFn done, void *ctx)
{
    if (!begin(addr, n, true, done, ctx)) {
        return false;
    }
    s_wb = data;
    return true;
}

PA_COLD bool probe(DoneFn done, void *ctx)
{
    if (!begin(0u, 0u, true, done, ctx)) {
        return false;
    }
    s_probe = true;
    s_t0    = millis() - CFG_EEPROM_POLL_MS - 1u;   /* a NACK fails at once */
    s_st    = St::Poll;
    return true;
}

bool busy() { return s_st != St::Idle; }

PA_COLD static void step()
{
    switch (s_st) {
    case St::Issue:
        issue();
        return;
    case St::Flight:
        if (!s_cbDone) {
            return;
        }
        s_cbDone = false;
        if (!s_cbOk) {
            finish(false);
            return;
        }
        s_addr = (uint16_t)(s_addr + s_chunk);
        s_left = (uint16_t)(s_left - (s_left < s_chunk ? s_left : s_chunk));
        if (s_write) {
            s_wb += s_chunk;
            s_t0 = millis();
            s_st = St::Wait;
        } else {
            s_rb += s_chunk;
            s_st = St::Issue;
        }
        return;
    case St::Wait:
        if (msSince(s_t0) >= CFG_EEPROM_WRITE_MS) {
            s_st = St::Poll;
        }
        return;
    case St::Poll:
        if (I2c4::start(CFG_EEPROM_ADDR, nullptr, 0u, 0u, cb, nullptr)) {
            s_st = St::PollFlight;
        }
        return;
    case St::PollFlight:
        if (!s_cbDone) {
            return;
        }
        s_cbDone = false;
        if (s_cbOk) {
            if (s_probe) {
                finish(true);
            } else {
                s_st = St::Issue;
            }
        } else if (!s_probe && msSince(s_t0) < CFG_EEPROM_POLL_MS) {
            s_st = St::Poll;   /* still in its write cycle */
        } else {
            finish(false);
        }
        return;
    default:
        return;
    }
}

void consoleTask();
void task()
{
    if (s_st != St::Idle) {
        step();
    }
    consoleTask();
}

}  // namespace Eeprom

/* ---- console: 'eeprom' ---------------------------------------------------------------------------------------- */
namespace {

constexpr uint8_t kTestLen = 32;   /* one page: no larger room is free. Every Store save over a page edge is read back too */
static_assert(CFG_EEPROM_TEST + kTestLen <= CFG_CAL_ADDR_B, "the test area runs into calibration copy B");
uint8_t           s_pat[kTestLen];
uint8_t           s_got[kTestLen];
uint8_t           s_tst;           /* 0 off, 1 write A, 2 read A, 3 write B, 4 read B */
uint32_t          s_tstT0;
volatile bool     s_tstDone;
volatile bool     s_tstOk;

void fill(bool inv)
{
    for (uint8_t i = 0; i < kTestLen; i++) {
        s_pat[i] = (uint8_t)((i * 37u + 0x5Au) ^ (inv ? 0xFFu : 0u));
    }
}

void tstCb(bool ok, void *) { s_tstOk = ok; s_tstDone = true; }
void probeCb(bool ok, void *) { Debug::printf("  0x%02X %s\r\n", CFG_EEPROM_ADDR, ok ? "ACK" : "no ACK"); }

PA_COLD void tstEnd(const char *why)
{
    s_tst = 0u;
    Debug::printf("  test %s %s, %lu ms\r\n", why ? "FAIL" : "PASS", why ? why : "", (unsigned long)(millis() - s_tstT0));
}

}  // namespace

namespace Eeprom {

PA_COLD void cmd(uint8_t argc, char **argv)
{
    if (Eeprom::busy() || s_tst != 0u) {
        Debug::print("  busy\r\n");
        return;
    }
    if (argc >= 2 && strcmp(argv[1], "test") == 0) {
        fill(false);
        s_tstT0   = millis();
        s_tstDone = false;
        s_tst     = 1u;
        Eeprom::write(CFG_EEPROM_TEST, s_pat, kTestLen, tstCb, nullptr);
    } else if (!Eeprom::probe(probeCb, nullptr)) {
        Debug::print("  busy\r\n");
    }
}

PA_COLD static void tstStep()
{
    s_tstDone = false;
    if (!s_tstOk) {
        tstEnd("no ACK");
        return;
    }
    switch (s_tst) {
    case 1:
    case 3:
        memset(s_got, 0, sizeof(s_got));
        s_tst++;
        read(CFG_EEPROM_TEST, s_got, kTestLen, tstCb, nullptr);
        return;
    default:
        if (memcmp(s_got, s_pat, kTestLen) != 0) {
            tstEnd(s_tst == 2u ? "pattern A differs" : "pattern B differs");
        } else if (s_tst == 2u) {
            fill(true);
            s_tst = 3u;
            write(CFG_EEPROM_TEST, s_pat, kTestLen, tstCb, nullptr);
        } else {
            tstEnd(nullptr);
        }
    }
}

void consoleTask()
{
    if (s_tst == 0u || !s_tstDone) {
        return;
    }
    tstStep();
}

}  // namespace Eeprom
