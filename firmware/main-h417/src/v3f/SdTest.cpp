/*
 * v3f/SdTest.cpp - SD card speed test, see SdTest.h.
 * Read: CFG_SDT_READ_BLOCKS from the start of the volume, in reads as long as the clip player's.
 * Write: CFG_SDT_REGIONS places at the end of the volume. Each one: keep what is there, write a pattern, read it back and
 * compare, write the old content back, read and compare. Only the writes are timed, card busy included.
 */
#if defined(CH32H417) && defined(Core_V3F) && PA_TEST_SCREENS

#include "v3f/SdTest.h"

#include "system/Arduino_h417.h"

#include "board_config.h"
#include "shared_mailbox.hpp"
#include "v3f/Fat32.h"
#include "v3f/Play.h"
#include "v3f/SdIo.h"
#include "v3f/SdCard.h"

namespace {

constexpr uint32_t kN = CFG_PLAY_READ_BLOCKS, kWords = kN * 128u;
enum class P : uint8_t { Off, Read, Keep, Write, Check, Back, CheckBack };

SdTestRes s_r;
P         s_p = P::Off;
bool      s_wait;
uint32_t  s_i, s_t0;

uint32_t *buf(uint32_t k) { return reinterpret_cast<uint32_t *>(Play::ring() + k * kN * 512u); }   /* 0 kept, 1 pattern, 2 read back */

uint32_t differ(const uint32_t *a, const uint32_t *b)
{
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < kWords; i++) {
        n += a[i] != b[i] ? 1u : 0u;
    }
    return n;
}

void end(uint32_t state)
{
    s_r.errors = SdCard::errors() - s_r.errors;
    s_r.state  = state;
    s_p        = P::Off;
}

bool begin()
{
    const uint32_t last = Fat32::volumeStart() + Fat32::volumeSectors() - (s_i + 1u) * kN;
    switch (s_p) {
    case P::Read:  return SdCard::read(Fat32::volumeStart() + s_i * kN, kN, (uint8_t *)buf(s_i & 1u));
    case P::Keep:  return SdCard::read(last, kN, (uint8_t *)buf(0u));
    case P::Write: return SdCard::write(last, kN, (const uint8_t *)buf(1u));
    case P::Back:  return SdCard::write(last, kN, (const uint8_t *)buf(0u));
    default:       return SdCard::read(last, kN, (uint8_t *)buf(2u));
    }
}

void wrote(uint32_t us)
{
    s_r.wrBlk = s_r.wrBlk + kN;
    s_r.wrUs  = s_r.wrUs + us;
    if (us > s_r.wrWorst) s_r.wrWorst = us;
}

void next(uint32_t us)
{
    switch (s_p) {
    case P::Read:
        s_r.rdBlk = s_r.rdBlk + kN;
        s_r.rdUs  = s_r.rdUs + us;
        if (us > s_r.rdWorst) s_r.rdWorst = us;
        if (++s_i * kN >= CFG_SDT_READ_BLOCKS) {
            s_i = 0u;
            s_p = P::Keep;
        }
        return;
    case P::Keep:
        for (uint32_t i = 0u; i < kWords; i++) {
            buf(1u)[i] = (i + s_i * kWords) * 2654435761u;
        }
        s_p = P::Write;
        return;
    case P::Write: wrote(us); s_p = P::Check; return;
    case P::Check: s_r.bad = s_r.bad + differ(buf(1u), buf(2u)); s_p = P::Back; return;
    case P::Back:  wrote(us); s_p = P::CheckBack; return;
    default:
        s_r.notBack = s_r.notBack + differ(buf(0u), buf(2u));
        s_p         = P::Keep;
        if (++s_i == CFG_SDT_REGIONS) {
            end(2u);
        }
        return;
    }
}

}  // namespace

namespace SdTest {

bool start()
{
    g_mailbox.disp.sd_test = (uint32_t)(uintptr_t)&s_r;
    if (Play::active() || s_p != P::Off || SdIo::busy()) {
        return false;
    }
    s_r.mhz = SdCard::mhz();
    s_r.rdBlk = s_r.rdUs = s_r.rdWorst = s_r.wrBlk = s_r.wrUs = s_r.wrWorst = s_r.bad = s_r.notBack = 0u;
    s_r.errors = SdCard::errors();
    s_i        = 0u;
    s_wait     = false;
    if (SdCard::state() != SdCard::State::Ready || Fat32::volumeSectors() < CFG_SDT_READ_BLOCKS * 2u) {
        s_r.state = 3u;
        return true;
    }
    s_r.state = 1u;
    s_p       = P::Read;
    return true;
}

void task()
{
    if (s_p == P::Off) {
        return;
    }
    bool ok;
    if (s_wait) {
        if (!SdCard::readDone(ok)) {
            return;
        }
        s_wait = false;
        /* a failed write of the pattern still has its old content put back */
        if (!ok && s_p != P::Write && s_p != P::Check) {
            end(4u);
            return;
        }
        next(micros() - s_t0);
        if (s_p == P::Off) {
            return;
        }
    }
    s_t0 = micros();
    if (begin()) {
        s_wait = true;
    } else {
        end(4u);
    }
}

bool running() { return s_p != P::Off; }

}  // namespace SdTest

#endif
