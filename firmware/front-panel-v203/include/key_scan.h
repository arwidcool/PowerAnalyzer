/*
 * key_scan.h - when the key lines are charged, let go, driven and read. No hardware here: board/Matrix gives it the pins and the ADC
 * group that times each step, test/key_test.cpp gives it a model of the lines.
 *
 * One look at a row: 1 charge: rows and columns on their pull-ups. 2 let go: all float, the columns must stay high. (A row left on its
 * pull-up holds a column up through another key that is down.) 3 the row is on: a
 * column that falls now has a contact. A finger's charge, hum or a spike pulls a floating column low as well, but not only when the row
 * is on, so it fails step 2 or the second look. One edge alone is no key (12-28: it was, 92 % of the time).
 *
 * ROW1 stays on between the looks with its edge interrupt open. An edge starts a look at once.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"
#include "key_logic.h"

/* `keytest`: how good the contact of a press was. */
struct KeyQuality {
    uint16_t looks, good, atGood, firm, gapMs;   /* atGood: looks up to the last contact */
    uint8_t  breaks;
    bool     off;                                /* the last look had no contact */

    uint32_t contactPct() const { return atGood ? 100u * good / atGood : 0u; }
    uint32_t firmPct() const { return good ? 100u * firm / good : 0u; }
    bool     clean() const { return contactPct() >= CFG_KEYTEST_CONTACT_PCT && firmPct() >= CFG_KEYTEST_FIRM_PCT && gapMs <= CFG_KEYTEST_GAP_MS; }
};

/* Hw: rest() all rows on their pull-up; letGo() all rows float; drive(r); pull(on) the columns; low() their bits; edges(open) clears them too; group(n, sense). */
template <typename Hw>
struct KeyScan {
    enum Phase : uint8_t { Stopped, Charge, LetGo, Drive, Firm, Rest };

    KeyLogic   keys;
    Phase      phase;
    uint8_t    row, next;          /* the row looked at; the next one of ROW2-ROW5 */
    uint8_t    high, contact;      /* columns that stayed high in step 2; those with contact */
    uint8_t    due;                /* looks at ROW2-ROW5 still to do in this millisecond */
    bool       take, again, testing;
    uint32_t   looks, starts, stuck;
    uint32_t   charged[CFG_KEY_COLS];   /* low with every row off: charge, not a key */
    uint8_t    noise[CFG_KEY_COLS];     /* ms such a column still counts as noisy */
    KeyQuality q[KeyLogic::kKeys];

    /* Every millisecond. */
    template <typename Push>
    void tick(Hw &hw, uint32_t ms, Push push)
    {
        keys.tick(ms, push);
        for (uint8_t &n : noise) {
            n = (uint8_t)(n - (n != 0u ? 1u : 0u));
        }
        const bool late = due != 0u;   /* no group ended for a whole millisecond: start again */
        due             = CFG_KEY_ROWS_PER_MS;
        take            = true;
        stuck += late ? 1u : 0u;
        if (phase == Stopped || phase == Rest || late) {
            follow(hw, phase == Rest && hw.edge() != 0u);
        }   /* else a look that an edge started is still on: right after it */
    }

    /* An edge on a column while ROW1 is on. */
    void edge(Hw &hw)
    {
        if (phase == Rest && hw.edge() != 0u) {
            starts++;
            begin(hw, 0u);
        }
    }

    /* The time of the step is over. seen(row, columns): contact, before it counts as a key. */
    template <typename Push, typename Seen>
    void done(Hw &hw, uint32_t ms, Push push, Seen seen)
    {
        switch (phase) {
            case Charge:
                hw.pull(false);
                hw.letGo();
                phase = LetGo;
                hw.group(1u, false);
                break;
            case LetGo: {
                const uint8_t low = hw.low();
                high              = (uint8_t)~low;
                for (uint8_t c = 0u; c < CFG_KEY_COLS; c++) {
                    if ((low >> c) & 1u) {
                        charged[c]++;
                        noise[c] = CFG_KEY_NOISE_MS;
                    }
                }
                hw.drive(row);
                phase = Drive;
                hw.group(take ? 4u : CFG_KEY_ON_STEPS, take);   /* the first one of the millisecond also reads the voltages */
                take = false;
                break;
            }
            case Drive: {
                const uint8_t low = hw.low(), charge = (uint8_t)(low & ~high);
                uint8_t       noisy = 0u;
                for (uint8_t c = 0u; c < CFG_KEY_COLS; c++) {
                    noisy = (uint8_t)(noisy | (noise[c] != 0u ? 1u << c : 0u));
                }
                contact = (uint8_t)(low & high & ~keys.dead);
                looks++;
                if (contact != 0u) {
                    seen(row, contact);
                }
                const uint8_t was = keys.stable[row];
                uint32_t      at[CFG_KEY_COLS];
                for (uint8_t c = 0u; c < CFG_KEY_COLS; c++) {
                    at[c] = keys.seenAt[row * CFG_KEY_COLS + c];
                }
                again = keys.look(row, contact, charge, noisy, ms, push);
                if (testing) {
                    judge(was, charge, at, ms);
                    if (contact != 0u) {   /* once more against the pull-up: only a contact under about 25 kOhm holds it low */
                        hw.pull(true);
                        phase = Firm;
                        hw.group(1u, false);
                        break;
                    }
                }
                again ? begin(hw, row) : follow(hw, row != 0u);
                break;
            }
            case Firm: {
                const uint8_t low = (uint8_t)(hw.low() & contact);
                for (uint8_t c = 0u; c < CFG_KEY_COLS; c++) {
                    q[row * CFG_KEY_COLS + c].firm = (uint16_t)(q[row * CFG_KEY_COLS + c].firm + ((low >> c) & 1u));
                }
                again ? begin(hw, row) : follow(hw, row != 0u);
                break;
            }
            default: break;
        }
    }

private:
    void begin(Hw &hw, uint8_t r)
    {
        hw.edges(false);
        hw.rest();
        hw.pull(true);
        row   = r;
        phase = Charge;
        hw.group(1u, false);
    }

    /* ROW1 after any other row and after an edge, then the row that is due, then rest with ROW1 on. */
    void follow(Hw &hw, bool first)
    {
        if (first) {
            begin(hw, 0u);
        } else if (due != 0u) {
            due--;
            const uint8_t r = next;
            next            = (uint8_t)(next % (CFG_KEY_ROWS - 1u) + 1u);
            begin(hw, r);
        } else {
            phase = Rest;   /* ROW1 on, the other rows held high: one let go would dip a column when its key touches */
            hw.pull(false);
            hw.rest();
            hw.drive(0u);
            hw.edges(true);
        }
    }

    void judge(uint8_t was, uint8_t charge, const uint32_t (&at)[CFG_KEY_COLS], uint32_t ms)
    {
        for (uint8_t c = 0u; c < CFG_KEY_COLS; c++) {
            const uint8_t bit = (uint8_t)(1u << c);
            KeyQuality   &t   = q[row * CFG_KEY_COLS + c];
            if ((keys.stable[row] & bit) == 0u || (charge & bit) != 0u) {
                continue;
            }
            if ((was & bit) == 0u) {
                t = KeyQuality{};
            }
            t.looks++;
            if ((contact & bit) != 0u) {
                const uint32_t gap = t.off ? ms - at[c] : 0u;
                t.breaks           = (uint8_t)(t.breaks + (t.off && t.breaks < 255u ? 1u : 0u));
                t.gapMs            = (uint16_t)(gap > t.gapMs ? gap : t.gapMs);
                t.good++;
                t.atGood = t.looks;
            }
            t.off = (contact & bit) == 0u;
        }
    }
};
