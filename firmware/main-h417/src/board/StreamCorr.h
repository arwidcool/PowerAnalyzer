/*
 * board/StreamCorr.h - the correction that travels beside the raw codes in a stream frame's header.
 * The codes stay raw (HARD RULE, owner 12-22). Portable, tested by test/streamcorr_test.cpp.
 * App side and every field: app/docs/CORRECTION-FIRMWARE-SPEC.md.
 *
 * corrNa, every frame: nA to add to a LOW reading, the mean of the capacitor model's 1 ms steps that overlap the frame: LOW's
 *   offset less its zero and the capacitor's current. The capacitor is the same current in every range. kNone: the user hides
 *   the peak (SENS:CURR:HIDE). A LOW sample at the range's lower end (raw under -11.5 uA) has no value: the PC sees it
 *   in the code. One such millisecond took 5 ms of good samples with it [V] 26.399.
 * kMoveFlag: a setpoint move took one of the steps. The current is measured, but rough.
 * kSlopeFlag: the source is on, so C dV/dt of the 47 uF flows through the shunt too. It is NOT in corrNa: it changes in
 *   microseconds, a value per frame was up to 10 mA off [V] 26.395. The PC takes it off sample by sample, with C (CapNf) and
 *   the frame's own OUT+ samples.
 * kAwayFlag: the LDO ran its zero behind the open relay. OUT+ in the frame is not at the posts: they have 0 V. The codes stay
 *   raw, the PC shows 0 V as MEAS and the panel do.
 * Ends, every frame, behind the 64 bytes: what MID and HIGH add on top of corrNa at the lowest and at the highest OUT+ of the
 *   frame. HIGH's moves 1.3 to 2 mA per volt: in turns, every 41 ms, it was up to 14 mA off in a fall [V] 26.397. The PC
 *   takes the value at each sample's own OUT+ between them.
 * g24, in turns: odd frames uV to add to OUT+, even frames one of Turn. The user's reference (Zero with the output on) is in
 *   corrNa. HIGH's knee goes by the true current: RefUa is the reference, valid when RefMark is kRefMark. Before 12-25 the two
 *   turns were the offsets of MID and HIGH, which the ends carry.
 */
#pragma once

#include <stdint.h>

namespace StreamCorr {

constexpr int32_t  kNone  = INT32_MIN;
constexpr uint16_t kFlag  = 0x40u;    /* in Usb::Hdr.flags: the fields are valid */
constexpr uint16_t kMoveFlag = 0x80u; /* ... and a setpoint move is in the frame */
constexpr uint16_t kSlopeFlag = 0x08u; /* C dV/dt is still in the current */
constexpr uint16_t kAwayFlag = 0x04u;  /* OUT+ is not at the posts */
constexpr uint8_t  kSloped = 1u, kAway = 2u, kStart = 4u, kOpen = 8u;   /* the marks of a step */
constexpr uint8_t  kLagStart = 0x40u;   /* in Usb::Hdr.lag: a start, our own capacitor charges to the set voltage */
constexpr uint8_t  kLagOpen  = 0x20u;   /* ... and the relay has no contact yet: voltage and current are our own capacitor's alone */
constexpr uint32_t kShift = 11u;      /* 2048 samples in a frame */
constexpr uint32_t kCount = 1u << kShift;
constexpr uint32_t kRing  = 32u;      /* steps kept: 32 ms, the sample rings hold 20.5 ms */
constexpr uint32_t kWait  = 4500u;    /* samples (4.5 ms at 1 MSPS) a frame waits for the step that covers its end */
constexpr uint32_t kBreak = 60000u;   /* samples (60 ms at 1 MSPS) between two steps: the stream stopped or started again */

enum Turn : uint8_t { GainLow, GainMid, GainHigh, OffMidNa, OffHighUa, KneeUa, KneeAtUa, CapNf, Volts,
                      RefMark = OffMidNa, RefUa = OffHighUa };
constexpr int32_t kRefMark = 0x7FFFFF;
enum class Got : uint8_t { Wait, No, Yes, Move };   /* Move: valid, with a setpoint move in it */

inline Turn turnOf(uint32_t seq) { return seq & 1u ? Volts : (Turn)((seq >> 1) & 7u); }

inline bool fits24(int32_t v) { return v >= -(1 << 23) && v < (1 << 23); }

struct Ends {
    int32_t loUv, hiUv;       /* equal: OUT+ stands still */
    int32_t midLo, midHi;     /* nA */
    int32_t highLo, highHi;   /* nA */
};
static_assert(sizeof(Ends) == 24u, "header layout is the PC tool's");
constexpr int32_t kStillUv = 20000;   /* less between the ends is noise: one value */

struct Ring {
    struct Step {
        uint32_t end;   /* the first sample after it */
        int32_t  na, uv;
        bool     move;
        uint8_t  marks;   /* kSloped, kAway */
    };
    Step     s[kRing];
    uint32_t n;

    void put(uint32_t end, int32_t na, bool move = false, uint8_t marks = 0u, int32_t uv = 0)
    {
        if (n != 0u && end - s[(n - 1u) % kRing].end - 1u >= kBreak) {   /* back, or a hole */
            n = 0u;
        }
        s[n % kRing] = {end, na, uv, move, marks};
        n++;
    }

    /* The kCount samples from first on. done: samples read so far, as a place in the stream. */
    Got mean(uint32_t first, uint32_t done, int32_t &na, uint8_t *marks = nullptr, Ends *e = nullptr) const
    {
        if (marks != nullptr) {
            *marks = 0u;
        }
        if (e != nullptr) {
            e->loUv = INT32_MAX;
            e->hiUv = INT32_MIN;
        }
        const uint32_t to = first + kCount;
        if (n == 0u || (int32_t)(s[(n - 1u) % kRing].end - to) < 0) {   /* its last step is not there yet */
            if ((int32_t)(done - to) < (int32_t)kWait) {
                return Got::Wait;
            }
            if (n == 0u || (int32_t)(s[(n - 1u) % kRing].end - first) <= 0) {
                return Got::No;
            }
        }
        const uint32_t have = n < kRing ? n : kRing;
        int64_t        sum  = 0;
        uint32_t       w    = 0u;
        int32_t        newest = 0;
        bool           move = false, none = false;
        for (uint32_t k = 0u; k + 1u < have; k++) {   /* the oldest one's start is not known */
            const Step    &q  = s[(n - 1u - k) % kRing];
            const uint32_t b  = s[(n - 2u - k) % kRing].end;
            if ((int32_t)(q.end - first) <= 0) {
                break;
            }
            if ((int32_t)(b - to) >= 0) {
                continue;
            }
            if (e != nullptr) {
                e->loUv = q.uv < e->loUv ? q.uv : e->loUv;
                e->hiUv = q.uv > e->hiUv ? q.uv : e->hiUv;
            }
            none   = none || q.na == kNone;
            newest = w == 0u ? q.na : newest;
            move   = move || q.move;
            if (marks != nullptr) {
                *marks |= q.marks;
            }
            const uint32_t lo = (int32_t)(b - first) > 0 ? b : first, hi = (int32_t)(q.end - to) < 0 ? q.end : to;
            sum += none ? 0 : (int64_t)q.na * (int32_t)(hi - lo);
            w += hi - lo;
        }
        if (e != nullptr && w != 0u && e->hiUv - e->loUv < kStillUv) {
            e->loUv += (e->hiUv - e->loUv) / 2;
            e->hiUv = e->loUv;
        }
        if (none) {
            na = kNone;
            return Got::Yes;
        }
        if (w * 2u < kCount) {
            return Got::No;
        }
        sum += (int64_t)newest * (int32_t)(kCount - w);   /* an end no step has covered in time */
        na = (int32_t)((sum + (int32_t)(kCount / 2u)) >> kShift);
        return move ? Got::Move : Got::Yes;
    }
};

/* A place in the stream says nothing any more after 2^31 samples, 36 minutes: an output that had been on that long read as off, 0 V and
 * 0 A on the page, for the next 36. So each note has its time too, and one older than any frame still to be sent is before all of them. */
constexpr uint32_t kOldMs = 200u;   /* the sample rings hold 20.5 ms, a frame waits 4.5 */
inline bool old(uint32_t nowMs, uint32_t ms) { return nowMs + 16u - ms > kOldMs + 16u; }   /* 16: a note an interrupt made after nowMs was read */

/* Where the set voltage starts to move from rest, as places in the stream. The ramp interrupt puts them, the page's packed stream
 * sends the first one of a frame: its slope of OUT+ then never looks over the start (HW-26 26.1056). */
struct Starts {
    static constexpr uint32_t kN = 4u;   /* a frame is 2 ms, it waits 4.5 ms at most */
    static constexpr uint16_t kOff = 0x8000u;   /* a switch-off: the regulator stops, no ramp */
    volatile uint32_t at[kN];
    volatile uint16_t kind[kN];
    volatile uint32_t ms[kN];
    volatile uint32_t n;

    void put(uint32_t place, uint32_t nowMs, bool off = false)
    {
        at[n % kN]   = place;
        ms[n % kN]   = nowMs;
        kind[n % kN] = off ? kOff : (uint16_t)0u;
        n            = n + 1u;
    }
    /* From 1: the sample of the frame from first on, with kOff. 0 = none */
    uint16_t in(uint32_t first, uint32_t nowMs) const
    {
        const uint32_t have = n < kN ? n : kN;
        uint32_t       best = kCount, what = 0u;
        for (uint32_t k = 0u; k < have; k++) {
            const uint32_t d = old(nowMs, ms[k]) ? kCount : at[k] - first;
            what = d < best ? kind[k] : what;
            best = d < best ? d : best;
        }
        return best < kCount ? (uint16_t)((best + 1u) | what) : (uint16_t)0u;
    }
};

/* The output relay and the discharge relay, for the marks on the page's plot: when the coil was switched, the contact follows some ms
 * later. A word for each packed frame: kKnown, the state at its end, and with kChange the sample of the last change in it. */
constexpr uint16_t kRiseTimed = 0x1000u;   /* beside it: a rise out of LOW starts with the change into MID (Setpoints::rangeTaken) */
struct RelayLog {
    static constexpr uint32_t kN = 8u;
    static constexpr uint16_t kOut = 0x4000u, kDis = 0x8000u, kKnown = 0x2000u, kChange = 0x0800u;
    volatile uint32_t at[kN];
    volatile uint16_t was[kN];   /* the state before it */
    volatile uint32_t ms[kN];
    volatile uint32_t n;
    volatile uint16_t now;

    void put(uint32_t place, uint32_t nowMs, uint16_t bit, bool on)   /* interrupts off */
    {
        const uint16_t s = on ? (uint16_t)(now | bit) : (uint16_t)(now & ~bit);
        if (s == now) {
            return;
        }
        at[n % kN]  = place;
        ms[n % kN]  = nowMs;
        was[n % kN] = now;
        now         = s;
        n           = n + 1u;
    }
    uint16_t word(uint32_t first, uint32_t nowMs) const
    {
        const uint32_t have = n < kN ? n : kN;
        uint16_t       s    = now;
        for (uint32_t k = 1u; k <= have; k++) {   /* newest first */
            const uint32_t i = (n - k) % kN;
            const int32_t  d = (int32_t)(at[i] - first);
            if (d < 0 || old(nowMs, ms[i])) {
                break;
            }
            if (d < (int32_t)kCount) {
                return (uint16_t)(kKnown | kChange | s | (uint32_t)d);
            }
            s = was[i];   /* after this frame */
        }
        return (uint16_t)(kKnown | s);
    }
};

/* The capacitor on OUT+, nF: 44.0 uF at 7 V, 33 rises with the output relay open [V] 26.836. 46.1 (26.399) held the KP184's 2 uF at
 * the posts: that is current of the load, and with nothing connected 1.7 mA too much came off a rise. */
inline int32_t capNf(uint32_t uv) { return 44000 + ((int32_t)(uv / 1000u) - 7000) * 18 / 1000; }

}  // namespace StreamCorr
