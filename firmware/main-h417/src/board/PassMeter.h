/*
 * board/PassMeter.h - where the time of a slow sampling pass goes: every interrupt adds its own time, Acq::consume() keeps the pass with
 * the most time a frame. 'acq status' prints and clears it. An interrupt inside another counts in both. A few cycles each.
 */
#pragma once

#include <stdint.h>

#include "system/Arduino_h417.h"

namespace PassMeter {

enum Irq : uint8_t { kCc, kRamp, kPair, kNew, kSlot, kRing, kPlan, kEdge, kEth, kTx, kIrqs };
inline uint32_t g_ticks[kIrqs], g_n[kIrqs];

#if defined(CH32H417)
inline uint32_t now() { return SysTick0->CNT; }
inline uint32_t since(uint32_t t)
{
    const uint32_t c = SysTick0->CNT;
    return c >= t ? c - t : c + SysTick0->CMP + 1u - t;   /* starts over every ms */
}
#else
inline uint32_t now() { return 0u; }
inline uint32_t since(uint32_t) { return 0u; }
#endif

class Scope {
public:
    explicit Scope(Irq k) : m_t(now()), m_k(k) {}
    ~Scope() { g_ticks[m_k] = g_ticks[m_k] + since(m_t); g_n[m_k] = g_n[m_k] + 1u; }

private:
    uint32_t m_t;
    Irq      m_k;
};

}  // namespace PassMeter
