/*
 * resume_rule.h - the instrument switched on again after a power cut that USB-C power delivery made itself.
 *
 * A Hard Reset makes the charger take VBUS away for about 1 s, and on USB power that is everybody's supply. The H417 says so
 * before (link frame RESUME), the panel marks the RTC second in the backup registers, and at the power-on reset that follows it
 * switches on by itself: only with the mark, at most kMarkS old. Any other power cut leaves the instrument off (owner's rule).
 * No loop: our own resets are refused within kQuietS of the last such start, the charger's after kMax of them in a row.
 * Plain data: board/Power.cpp copies BKP DATAR4 to DATAR10 in and out. PC tests: test/resume_test.cpp and main-h417 pd_test.
 */
#pragma once

#include <stdint.h>

namespace ResumeRule {

constexpr uint32_t kMarkS = 4u, kQuietS = 60u;
constexpr uint8_t  kMax = 3u;
constexpr uint8_t  kRegs = 7u;
constexpr uint16_t kMagic = 0x52E5u;

enum Op : uint8_t { Forget = 0, Ours = 1, Chargers = 2 };                          /* RESUME payload */
enum Answer : uint8_t { Forgotten = 0, Armed = 1, TooSoon = 2, NoClock = 3, IsOff = 4 };   /* and its answer */
enum Decision : uint8_t { Wait, StayOff, SwitchOn };
enum Clock : uint8_t { Starting, Running, Dead };

/* 0 magic, 1 and 2 second of the mark, 3 its check, 4 and 5 second of the last start by a mark, 6 check and count */
struct Nv {
    uint16_t r[kRegs];
};

inline uint32_t u32(uint16_t lo, uint16_t hi) { return lo | ((uint32_t)hi << 16); }
inline uint16_t markCheck(const Nv &v) { return (uint16_t)(~(v.r[1] ^ (uint16_t)((v.r[2] << 5) | (v.r[2] >> 11))) ^ 0x3C5Au); }
inline uint8_t  lastCheck(const Nv &v, uint8_t n)
{
    const uint16_t x = (uint16_t)(v.r[4] ^ (uint16_t)((v.r[5] << 3) | (v.r[5] >> 13)));
    return (uint8_t)(x ^ (x >> 8) ^ (uint8_t)(n * 29u) ^ 0xB6u);
}

inline bool marked(const Nv &v) { return v.r[0] == kMagic && v.r[3] == markCheck(v); }

inline void forget(Nv &v) { v.r[0] = v.r[1] = v.r[2] = v.r[3] = 0u; }

/* Starts by a mark in a row, the last one less than kQuietS ago; 0 = none */
inline uint8_t recent(const Nv &v, uint32_t now)
{
    const uint8_t n = (uint8_t)v.r[6];
    return n != 0u && (uint8_t)(v.r[6] >> 8) == lastCheck(v, n) && now - u32(v.r[4], v.r[5]) < kQuietS ? n : (uint8_t)0u;
}

/* RESUME from the H417 */
inline Answer arm(Nv &v, uint8_t op, bool on, bool clockRuns, uint32_t now)
{
    forget(v);
    if (op != Ours && op != Chargers) {
        return Forgotten;
    }
    if (!on) {
        return IsOff;
    }
    if (!clockRuns) {
        return NoClock;
    }
    if (recent(v, now) >= (op == Ours ? 1u : kMax)) {
        return TooSoon;
    }
    v.r[1] = (uint16_t)now;
    v.r[2] = (uint16_t)(now >> 16);
    v.r[3] = markCheck(v);
    v.r[0] = kMagic;   /* last: a cut in the middle leaves no mark */
    return Armed;
}

/* After a reset, asked until it is not Wait. The mark stays while waiting: power that bounces is still the same cut. */
inline Decision decide(Nv &v, bool powerOn, Clock c, uint32_t now, bool inputOk)
{
    if (powerOn && marked(v)) {
        if (c == Starting) {
            return Wait;
        }
        if (c == Running && now - u32(v.r[1], v.r[2]) <= kMarkS) {
            if (!inputOk) {
                return Wait;
            }
            const uint8_t n = recent(v, now);
            v.r[4] = (uint16_t)now;
            v.r[5] = (uint16_t)(now >> 16);
            const uint8_t m = (uint8_t)(n < 255u ? n + 1u : n);
            v.r[6] = (uint16_t)(m | ((uint16_t)lastCheck(v, m) << 8));
            forget(v);
            return SwitchOn;
        }
    }
    forget(v);
    return StayOff;
}

/* No cut came: the mark goes. True: it was there. */
inline bool expire(Nv &v, bool clockRuns, uint32_t now)
{
    if (v.r[0] != 0u && (!marked(v) || !clockRuns || now - u32(v.r[1], v.r[2]) > kMarkS)) {
        forget(v);
        return true;
    }
    return false;
}

}  // namespace ResumeRule
