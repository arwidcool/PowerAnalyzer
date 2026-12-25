/*
 * key_logic.h - what the key scan and the POWER key edges mean. No hardware here: board/Matrix feeds it, and
 * test/key_test.cpp runs the same code against a model of the matrix wiring.
 *
 * Matrix: ROW1 is always low, so step 0 shows the SOFT keys alone and steps 1-4 show one more row each. A SOFT key
 * that is down holds its column low in every step: the other keys of that column cannot be read. They keep their last
 * known state (no false up), and send no long press or repeat until the column is free again.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

struct KeyLogic {
    enum Kind : uint8_t { Down = 1, Up = 2, Long = 3, Repeat = 4 };   /* PANEL_LINK.md KEY kind */
    static constexpr uint8_t kKeys = CFG_KEY_ROWS * CFG_KEY_COLS;

    uint8_t  stable[CFG_KEY_ROWS];   /* debounced, bit c = column c down */
    uint8_t  raw[CFG_KEY_ROWS];      /* last scan */
    uint8_t  dead;                   /* columns shorted low at boot: never read */
    uint8_t  diff[kKeys];            /* scans the raw bit has differed from stable */
    uint32_t downAt[kKeys];
    uint32_t nextRep[kKeys];
    bool     longSent[kKeys];
    uint32_t ghosts;

    static uint8_t count(uint8_t v)
    {
        uint8_t n = 0u;
        for (; v; v &= (uint8_t)(v - 1u)) {
            n++;
        }
        return n;
    }

    /* One whole scan: low[step] = columns read low. push(row, column, kind) for every event. */
    template <typename Push>
    void scan(const uint8_t low[CFG_KEY_ROWS], uint32_t ms, Push push)
    {
        raw[0]               = (uint8_t)(low[0] & ~dead);
        const uint8_t hidden = raw[0];
        uint8_t       n      = count(raw[0]);
        for (uint8_t r = 1u; r < CFG_KEY_ROWS; r++) {
            raw[r] = (uint8_t)((low[r] & ~dead & ~hidden) | (stable[r] & hidden));
            n      = (uint8_t)(n + count(raw[r]));
        }
        const bool ghost = n > CFG_KEY_GHOST_MAX;   /* no diodes: a phantom may be in this scan */
        /* Two SOFT columns low can be one SOFT key plus two keys of one row, and the scan cannot tell: no new SOFT
         * press until only one is low. */
        const bool softGhost = ghost || count(raw[0]) > 1u;
        if (ghost || softGhost) {
            ghosts++;
        }
        for (uint8_t r = 0u; r < CFG_KEY_ROWS; r++) {
            for (uint8_t c = 0u; c < CFG_KEY_COLS; c++) {
                key(r, c, r != 0u && ((hidden >> c) & 1u), r == 0u ? softGhost : ghost, ms, push);
            }
        }
    }

private:
    template <typename Push>
    void key(uint8_t r, uint8_t c, bool unread, bool ghost, uint32_t ms, Push push)
    {
        const uint8_t k   = (uint8_t)(r * CFG_KEY_COLS + c);
        const uint8_t bit = (uint8_t)(1u << c);
        const bool    now = (raw[r] & bit) != 0u;
        if (now == ((stable[r] & bit) != 0u)) {
            diff[k] = 0u;
        } else if (++diff[k] >= CFG_KEY_DEBOUNCE_SCANS && !(now && ghost)) {   /* releases always pass */
            diff[k] = 0u;
            stable[r] ^= bit;
            push(r, c, now ? Down : Up);
            if (now) {
                downAt[k]   = ms;
                nextRep[k]  = ms + CFG_KEY_REPEAT_START_MS;
                longSent[k] = false;
            }
        }
        if ((stable[r] & bit) == 0u) {
            return;
        }
        if (unread) {
            nextRep[k] = ms + CFG_KEY_REPEAT_MS;
            return;
        }
        if (!longSent[k] && ms - downAt[k] >= CFG_KEY_LONG_MS) {
            longSent[k] = true;
            push(r, c, Long);
        }
        if ((int32_t)(ms - nextRep[k]) >= 0) {
            nextRep[k] += CFG_KEY_REPEAT_MS;
            push(r, c, Repeat);
        }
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
