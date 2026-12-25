/*
 * board/CcDamp.h - constant current mode: the term that stops the swing. Pure logic, no hardware: Setpoints calls it every
 * CFG_CC_TICK_US, test/ccdamp_test.cpp tests it.
 *
 * The CC loop reads the shunt through 10 k and 4.7 nF (47 us). Against a load that holds its own voltage (a supply, a battery,
 * an electronic load in CV) the output then acts as a negative resistance at 1.2 to 1.4 kHz: +0.12 to +0.15 A per V [V] 26.480.
 * Here the limit goes down while OUT+ rises and up while it falls, by the gain times the change: a positive resistance for the
 * swing. Only the change counts (high-pass), so the limit itself does not move. Two high-passes: with one, a long steady fall
 * into an overload lifted the current 34 to 313 mA over the limit until the short guard tripped [V] 26.484. Nothing here
 * touches a reading.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

/* The CC amplifier rests at 0 V and has to climb to about 1.9 V before it limits. A little over the limit that took 1.5 ms, the
 * load went on rising and the changeover swung three times [V] 26.855. While the current is over the limit and OUT+ has not
 * moved yet, the limit is set lower: the climb is fast, and it ends the moment OUT+ falls. */
class CcWake {
public:
    /* v: OUT+, i: current, over: the mark, all in codes x 16. true: lower the limit now. Armed by CFG_CC_WAKE_ARM calls in a row
     * under 'under', so a current that sits at the limit or swings around it never starts it */
    bool step(uint32_t v, uint32_t i, uint32_t over, uint32_t under)
    {
        const int32_t x = (int32_t)(v << 4);
        /* slower up: a range change lifts OUT+ by 50 mV for 0.05 ms, and its way back was taken for a fall for 2 ms [V] 26.859 */
        m_slow          = m_have ? m_slow + ((x - m_slow) >> (x > m_slow ? CFG_CC_WAKE_UP_SHIFT : CFG_CC_HP_SHIFT)) : x;
        m_have          = true;
        const bool falls = x - m_slow <= -(CFG_CC_WAKE_FALL << 4);
        /* the jolt of a range change, two or three calls, takes little off; a swing never gets there */
        m_calm = i < under ? (m_calm < CFG_CC_WAKE_ARM ? m_calm + 1u : m_calm) : falls ? (m_calm > 16u ? m_calm - 16u : 0u) : m_calm == CFG_CC_WAKE_ARM ? m_calm : m_calm > 4u ? m_calm - 4u : 0u;
        return over != 0u && m_calm == CFG_CC_WAKE_ARM && i > over && !falls;
    }

    void off() { m_calm = 0u; m_have = false; }
    uint32_t calm() const { return m_calm; }
    void low() { m_calm = m_calm < CFG_CC_WAKE_ARM ? m_calm + 1u : m_calm; }   /* the LOW range: far under any limit here */

private:
    int32_t m_slow = 0;
    uint32_t m_calm = 0u;
    bool    m_have = false;
};

/* A new limit goes to the DAC in CFG_CC_RAMP_TICKS steps. In one jump the loop, 47 us behind the current, went from 50 to 200 mA
 * with a peak of 270 mA into a load that was at the limit [V] 26.871. */
class LimitRamp {
public:
    /* now: no ramp, for a protection that lowers the limit, a raw code and the start */
    void to(uint16_t code, bool now)
    {
        const uint32_t d = code > m_at ? code - m_at : m_at - code;
        m_goal = code;
        m_step = (uint16_t)((d + CFG_CC_RAMP_TICKS - 1u) / CFG_CC_RAMP_TICKS);
        if (now || m_at == 0u || code == 0u || d <= CFG_CC_RAMP_JUMP) {
            m_at = code;
        }
    }
    uint16_t tick()
    {
        const uint16_t d = m_goal > m_at ? (uint16_t)(m_goal - m_at) : (uint16_t)(m_at - m_goal), s = d < m_step ? d : m_step;
        m_at = m_goal > m_at ? (uint16_t)(m_at + s) : (uint16_t)(m_at - s);
        return m_at;
    }
    uint16_t at() const { return m_at; }
    bool     moving() const { return m_at != m_goal; }

private:
    volatile uint16_t m_at = 0u, m_goal = 0u, m_step = 0u;
};

class CcDamp {
public:
    /* v: OUT+ in codes x 16. below: codes x 16 the output must be under to be in CC, 0 = never. gain: mA per V, steep: what a
     * swing over CFG_CC_STEEP_CODES gets on top. gain + steep under 1700.
     * cap: largest term, ISET codes. Returns the ISET codes to add. */
    int32_t step(uint32_t v, uint32_t below, uint32_t gain, uint32_t steep, int32_t cap)
    {
        const bool up = v > (m_ticks != 0u ? below + CFG_CC_OUT_HYST : below);
        if (up) {
            m_ticks = 0u;
        }
        m_up = !up ? 0u : m_up < CFG_CC_OUT_TICKS ? m_up + 1u : m_up;
        if (below == 0u || m_up == CFG_CC_OUT_TICKS) {   /* the peaks of a swing touch the set voltage: the term stays through them */
            m_ticks = 0u;
            m_on    = false;
            return 0;
        }
        const int32_t x = (int32_t)(v << 4);   /* codes x 256 */
        if (!m_on) {
            if (up) {
                return 0;
            }
            m_on    = true;
            m_slow  = x;
            m_slope = 0;
            m_rose  = 0u;
            m_lift  = 0u;
            m_fall  = true;
            m_low   = x;
        }
        if (!up && m_ticks < 0xFFFFFFFFu) {
            m_ticks++;
        }
        /* An overload only falls, a swing rises again. The filters go along with the fall, so nothing is left of it at the bottom */
        if (m_fall) {
            m_low  = x < m_low ? x : m_low;
            m_fall = x - m_low < (CFG_CC_STEEP_CODES << 4);
            if (m_fall) {
                m_slow  = x;
                m_slope = 0;
                return 0;
            }
            m_slow = m_low;
            m_high = x;
            m_min  = x;
        } else {
            /* a swing comes back to about its last low point, an overload falls far through it: 150 mV and
             * 4 swings, only in the first ms, where the regulators change over (later: 4 of 12 starts swung [V] 26.849) */
            if (x > m_high) {
                m_high = x;
                m_min  = x;
            }
            m_min = x < m_min ? x : m_min;
            if (x - m_min >= (CFG_CC_STEEP_CODES << 4)) {   /* up again: the next low point */
                m_low  = m_min;
                m_high = x;
                m_min  = x;
            }
            if (m_ticks < CFG_CC_LIFT_TICKS && m_low - x > ((m_high - m_low) << 2) + ((CFG_CC_STEEP_CODES * 30) << 4)) {
                m_fall  = true;
                m_low   = x;
                m_slow  = x;
                m_slope = 0;
                m_rose  = 0u;
                m_lift  = 0u;
                return 0;
            }
        }
        m_slow += (x - m_slow) >> CFG_CC_HP_SHIFT;
        const int32_t h1 = x - m_slow;
        m_slope += (h1 - m_slope) >> CFG_CC_HP2_SHIFT;   /* what a steady rise or fall leaves */
        int32_t hp = (h1 - m_slope) >> 4;   /* codes x 16 */
        hp = hp > CFG_CC_HP_MAX ? CFG_CC_HP_MAX : hp < -CFG_CC_HP_MAX ? -CFG_CC_HP_MAX : hp;
        /* on a fall only right after a rise: that is a swing. An overload only falls, and more gain would lift the limit until the guard trips */
        m_rose = hp > CFG_CC_STEEP_CODES ? CFG_CC_STEEP_TICKS : m_rose != 0u ? m_rose - 1u : 0u;
        const int32_t over = hp > CFG_CC_STEEP_CODES ? hp - CFG_CC_STEEP_CODES : m_rose != 0u && hp < -CFG_CC_STEEP_CODES ? hp + CFG_CC_STEEP_CODES : 0;
        const int32_t t = (-(hp * (int32_t)gain + over * (int32_t)steep) * (int32_t)CFG_CC_CODES_Q20 + (1 << 19)) >> 20;
        /* more current for longer than half a swing: a load over the limit pulls the output down. No lift then, or the guard trips */
        m_lift = t <= 0 ? 0u : m_lift < CFG_CC_LIFT_TICKS ? m_lift + 1u : m_lift;
        if (m_lift == CFG_CC_LIFT_TICKS) {
            m_fall = true;
            m_low  = x;
        }
        return m_lift == CFG_CC_LIFT_TICKS ? 0 : t > cap ? cap : t < -cap ? -cap : t;
    }
    uint32_t ticks() const { return m_ticks; }   /* in CC for this many calls, 0 = not in CC */

private:
    int32_t           m_slow  = 0;
    int32_t           m_slope = 0;
    volatile uint32_t m_ticks = 0u;
    uint32_t          m_up    = 0u;   /* calls in a row over the mark */
    uint32_t          m_rose  = 0u;   /* calls left in which a fall counts as a swing */
    uint32_t          m_lift  = 0u;   /* calls in a row with more current */
    int32_t           m_low   = 0;    /* lowest OUT+ of this fall, then the last low point of the swing */
    int32_t           m_high  = 0;    /* highest since then */
    int32_t           m_min   = 0;    /* lowest since the highest */
    bool              m_fall  = false;   /* falling since the start, or for longer than half a swing */
    bool              m_on    = false;
};
