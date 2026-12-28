/*
 * key_logic.h - what the key contacts and the POWER key edges mean. No hardware here: board/Matrix feeds it, and
 * test/key_test.cpp runs the same code against a model of the matrix wiring.
 *
 * Every contact comes from a whole look at its row (key_scan.h). CFG_KEY_LOOKS in a row with contact are a press.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

struct KeyLogic {
    enum Kind : uint8_t { Down = 1, Up = 2, Long = 3, Repeat = 4 };   /* PANEL_LINK.md KEY kind */
    static constexpr uint8_t kKeys = CFG_KEY_ROWS * CFG_KEY_COLS;

    uint8_t  stable[CFG_KEY_ROWS];   /* down, bit c = column c */
    uint8_t  dead;                   /* columns shorted at boot: never read */
    uint8_t  row[kKeys];             /* looks with contact in a row, the last at lookAt */
    uint32_t lookAt[kKeys];
    uint32_t seenAt[kKeys];          /* down: the last contact */
    uint32_t downAt[kKeys], nextRep[kKeys];
    bool     longSent[kKeys];
    uint32_t ghosts;                 /* presses held back: 3 keys or more */
    uint8_t  refused[kKeys];         /* single looks that did not become a press, 255 at most */

    /* One look at row r: columns with contact; columns low before the row was on, which tell nothing; columns with charge about, which need
     * CFG_KEY_LOOKS_NOISY: noise is low by chance now and then, a contact every time. True: not decided yet, look again at once. */
    template <typename Push>
    bool look(uint8_t r, uint8_t cols, uint8_t charge, uint8_t noisy, uint32_t ms, Push push)
    {
        bool more = false;
        for (uint8_t c = 0u; c < CFG_KEY_COLS; c++) {
            const uint8_t k = key(r, c), bit = (uint8_t)(1u << c);
            const bool    down = (stable[r] & bit) != 0u, fresh = ms - lookAt[k] <= CFG_KEY_READ2_MS;
            if ((dead & bit) != 0u) {
                continue;
            }
            if ((charge & bit) != 0u) {
                more = more || (!down && row[k] != 0u && fresh);
                continue;
            }
            if (row[k] != 0u && ((cols & bit) == 0u || !(down || fresh))) {   /* gone in the very next look: a charge, or a contact too short */
                refused[k] = (uint8_t)(refused[k] + (!down && refused[k] < 255u ? 1u : 0u));
                row[k]     = 0u;
            }
            if ((cols & bit) == 0u) {
                continue;
            }
            row[k]     = (uint8_t)(row[k] + (row[k] < 255u ? 1u : 0u));
            lookAt[k]  = ms;
            if (down) {
                seenAt[k] = (noisy & bit) == 0u || row[k] >= CFG_KEY_LOOKS_HELD ? ms : seenAt[k];
            } else if (row[k] < ((noisy & bit) != 0u ? CFG_KEY_LOOKS_NOISY : CFG_KEY_LOOKS)) {
                more = true;
            } else if (held(ms) >= CFG_KEY_GHOST_MAX) {
                ghosts++;
                row[k] = 0u;
            } else {
                stable[r]   = (uint8_t)(stable[r] | bit);
                seenAt[k]   = ms;
                downAt[k]   = ms;
                nextRep[k]  = ms + CFG_KEY_REPEAT_START_MS;
                longSent[k] = false;
                push(r, c, Down);
            }
        }
        return more;
    }

    /* Every millisecond: releases, long presses, repeats. */
    template <typename Push>
    void tick(uint32_t ms, Push push)
    {
        for (uint8_t k = 0u; k < kKeys; k++) {
            const uint8_t r = (uint8_t)(k / CFG_KEY_COLS), c = (uint8_t)(k % CFG_KEY_COLS), bit = (uint8_t)(1u << c);
            if ((stable[r] & bit) == 0u) {
                continue;
            }
            if (ms - seenAt[k] >= (r == 0u ? CFG_KEY_SOFT_UP_MS : CFG_KEY_UP_MS)) {
                stable[r] = (uint8_t)(stable[r] & ~bit);
                row[k]    = 0u;
                push(r, c, Up);
                continue;
            }
            if (ms - seenAt[k] >= CFG_KEY_UP_MS) {
                continue;   /* a SOFT key without contact for a while: not up yet, but not held either */
            }
            if (!longSent[k] && ms - downAt[k] >= CFG_KEY_LONG_MS) {
                longSent[k] = true;
                push(r, c, Long);
            }
            if ((int32_t)(ms - nextRep[k]) >= 0) {
                nextRep[k] = ms + CFG_KEY_REPEAT_MS;   /* from now: a gap in the contact is not made up for */
                push(r, c, Repeat);
            }
        }
    }

private:
    static uint8_t key(uint8_t r, uint8_t c) { return (uint8_t)(r * CFG_KEY_COLS + c); }

    /* Keys in contact now. One that was let go and waits for its up cannot make a phantom: counted, it lost the third of three quick taps. */
    uint8_t held(uint32_t ms) const
    {
        uint8_t n = 0u;
        for (uint8_t k = 0u; k < kKeys; k++) {
            n = (uint8_t)(n + (((stable[k / CFG_KEY_COLS] >> (k % CFG_KEY_COLS)) & 1u) != 0u && ms - seenAt[k] <= CFG_KEY_GHOST_MS ? 1u : 0u));
        }
        return n;
    }
};

/*
 * POWER key: the interrupt only notes that an edge came, on both edges. Once no edge has come for CFG_PWR_DEBOUNCE_MS
 * the level is read once. `edge` is cleared before that read, so an edge after it starts the wait again and an edge
 * before it is in the level: no edge can be lost, however short the bounce.
 */
struct PwrKeyLogic {
    volatile bool     edge;
    volatile uint32_t edgeMs;
    bool              down, longSent;
    uint32_t          downAt;

    void onEdge(uint32_t ms)   /* interrupt */
    {
        edgeMs = ms;
        edge   = true;
    }

    /* now() = the clock, level() = key down. push(kind) for every event. */
    template <typename Now, typename Level, typename Push>
    void task(Now now, Level level, Push push)
    {
        if (edge) {
            const uint32_t at = edgeMs;   /* the stamp first, then the clock (pa_age.h) */
            if (now() - at >= CFG_PWR_DEBOUNCE_MS) {
                edge         = false;
                const bool l = level();
                if (l != down) {
                    down     = l;
                    downAt   = at;
                    longSent = false;
                    push(l ? KeyLogic::Down : KeyLogic::Up);
                }
            }
        }
        if (down && !longSent && now() - downAt >= CFG_KEY_LONG_MS) {
            longSent = true;
            push(KeyLogic::Long);
        }
    }
};
