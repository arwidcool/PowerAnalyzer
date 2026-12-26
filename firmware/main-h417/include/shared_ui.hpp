/*
 * shared_ui.hpp - what the front panel screens need from V5F, and what they ask of it (owner 12-22, mockup
 * SMU/mockups/front-panel). PORTABLE: the host tests and the simulator use it too.
 *
 * One SharedUi in V3F's RAM, its address in disp.ui. Every field has one writer:
 *   st    V5F -> V3F  seqlock: seq odd while V5F writes. A torn copy is dropped, the next frame reads again.
 *   cmd   V3F -> V5F  ring of 8. V3F writes cmd[wr & 7], fences, wr++. V5F takes them every CFG_UI_STEP_MS and says
 *                     how many it has taken in st.ack.
 *   ms    V5F -> V3F  the 1 ms steps, for the graph: ring of 64. V5F writes ms[msWr & 63], fences, msWr++.
 *   disp  V3F -> V5F  how the frames go out, for 'lcd te'
 *   sweep V3F -> V5F  the sweep's steps. V3F changes them only while no sweep runs; V5F copies them at the start and
 *                     saves them after kKeepSweep. Once, before kSweepIn first shows, V5F puts the saved ones there.
 */
#pragma once

#include <stdint.h>

namespace UiShare {

enum Op : uint8_t {
    kNone = 0, kSetMv, kSetUa, kSetOvpMv, kSetLdoMw, kRange, kSense, kDischarge, kGuard,
    kBacklight, kKeyLights, kVolume, kAverage, kIntro, kFan, kUnits, kLook, kKeyTheme,
    kZero, kClearTrip, kResetTotals, kInputs, kSweep, kResetAll,
    kTrigSrc, kTrigEdge, kTrigPre, kTrigArm, kKeepSweep, kHide,
    kAtLimit, kLimitMs,
};

/* State::flags */
constexpr uint32_t kOn = 1u << 0,   /* output on */
                   kStarting = 1u << 1,
                   kSettings = 1u << 2,   /* the saved settings are loaded: set.* is true */
                   kVoltOk = 1u << 3,
                   kAmpOk = 1u << 4,
                   kVinOk = 1u << 5,
                   kInputsOn = 1u << 6,   /* D0 to D7 are read */
                   kSweeping = 1u << 7,
                   kClockOk = 1u << 8,   /* clockS is the time of day, else seconds since power-on */
               kRec = 1u << 9,       /* the PC records */
               kArmed = 1u << 10,    /* the trigger waits for its edge */
               kHit = 1u << 11,      /* changes with every trigger */
               kZeroed = 1u << 13,   /* a manual zero is in the current shown */
               kOver = 1u << 15,     /* more than the fixed range reads: a coarser amplifier is read */
               kLeft = 1u << 16,     /* the fixed range was left for HIGH: too much for its parts */
               kFolded = 1u << 14,   /* a short: the current is folded back */
               kSweepIn = 1u << 12;  /* the saved settings are in: sweep holds the saved steps, sweepN 0 = none */

enum Upd : uint8_t { kUpdNone = 0, kUpdCopy, kUpdRestart, kUpdTrial, kUpdPanel, kUpdDone, kUpdFailed };

enum Mode : uint8_t { kModeNone = 0, kCv, kCc, kCp, kShort };

struct Set {
    uint32_t mv, ua, ovpMv, ldoMw;
    uint8_t  range;                 /* 0 auto, 1 low, 2 mid, 3 high */
    uint8_t  sense, discharge, guard;
    uint16_t limitMs;               /* Turn off: at the limit this long */
    uint8_t  atLimit;               /* 0 hold current, 1 fold back, 2 turn off */
    uint8_t  backlight, keyLights, volume;   /* % */
    uint8_t  average;               /* index into 0.1, 0.2, 0.5, 1, 2 s */
    uint8_t  introOff, units;       /* units 1 = mAh, Wh */
    uint8_t  look;                  /* 0 Lab, 1 Focused, 2 Safe */
    uint8_t  keyTheme;              /* 0 to 11 */
    uint8_t  fan;                   /* 0 to 100 %, 255 = auto */
    uint8_t  trigSrc, trigFall;     /* D0 to D7; 0 rise, 1 fall */
    uint8_t  trigPre;               /* % of the graph before the trigger */
    uint8_t  hide;                  /* no current shown this long after a voltage change, x 10 ms; 0 = all shown */
};

/* One 100 ms reading: plain mean of every sample, lowest and highest 1 ms. A small current may read under 0. */
struct Reading {
    int64_t  i[3];                  /* nA */
    int64_t  p[3];                  /* nW */
    uint32_t v[3];                  /* uV */
    uint32_t pad;
};

struct State {
    uint32_t ack;                   /* commands taken */
    uint32_t n;                     /* readings made; a new one = +1 */
    Reading  r;
    int64_t  nC, nJ;                /* charge and energy since the last reset, output on */
    uint32_t totalMs;
    uint32_t faultsLo, faultsHi;    /* Fault::live() */
    uint32_t clockS;                /* time of day, or since power-on */
    uint32_t ip;                    /* host byte order, 0 = none */
    uint32_t vinMv;
    uint32_t sweepMs;
    uint32_t noteSeq;               /* +1 with every new note */
    char     note[32];              /* why a command was refused */
    int16_t  tempDc;                /* 0.1 C, 0x7FFF none */
    uint16_t flags;
    uint8_t  mode, rangeNow, inputs;
    uint8_t  trip;                  /* the fault code that switched the output off and is still live, 0 none */
    uint8_t  upd, updPct;           /* a firmware update: Upd, and its percent */
    uint8_t  pad[2];
    Set      set;
};
static_assert(sizeof(State) % 4u == 0u, "copied by words");

struct Step {
    uint8_t  ramp;                  /* 0 hold, 1 ramp to */
    uint8_t  pad;
    uint16_t mv;
    uint32_t ms;
};
constexpr uint8_t kSteps = 12u;

struct Cmd {
    uint8_t  op, pad[3];
    uint32_t arg;
};

/* One step of the capacitor model, 1 ms: every sample since the last step. */
struct Ms {
    uint32_t v;                     /* OUT+ in 4 uV, kMsNone, kMsBig, and from bit 25 the ms it covers */
    int32_t  i;                     /* nA, with kMsBig 1024 nA */
};
constexpr uint32_t kMsV = (1u << 23) - 1u, kMsNone = 1u << 23, kMsBig = 1u << 24;
constexpr uint8_t  kMsShift = 25u;
constexpr uint32_t kMsRing = 64u;

/* How the frames go out (display/Frame). */
struct DispStat {
    uint32_t scanUs;                /* the panel's refresh time, 0 = not measured yet */
    uint32_t worstUs;               /* the longest frame */
    uint32_t torn;                  /* parts the panel's scan overtook */
    uint32_t teOdd;                 /* TE edges that did not fit the refresh time */
};

}  // namespace UiShare

struct SharedUi {
    volatile uint32_t    seq;
    volatile uint32_t    wr;        /* V3F */
    UiShare::State       st;
    UiShare::Cmd         cmd[8];
    UiShare::Step        sweep[UiShare::kSteps];
    uint32_t             sweepN;
    volatile uint32_t    msWr;      /* V5F */
    UiShare::Ms          ms[UiShare::kMsRing];
    volatile UiShare::DispStat disp;
};
