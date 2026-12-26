/*
 * board/PdSoftRx.h - USB-C PD receiver in software: comparator samples in, checked messages out. No registers.
 *
 * Why: the CH32H417's own PD receiver never gets a byte at HCLK 200 MHz, at 100 MHz it does (HW26-run-log 26.973 to 26.976).
 * board/UsbPd.cpp lets a timer and DMA copy the CC port register into a small ring and feeds each half to feed().
 * Host test: test/pdrx_test.cpp.
 *
 * On the wire (PD R3.0 5.6 to 5.8): 303 kbit/s, every bit starts with an edge, a 1 has one more in the middle (BMC). 64 bits
 * 0101..., 4 K-codes that say what it is, bytes as 5-bit symbols low nibble first, CRC-32, EOP.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

#if defined(__GNUC__)
#define PDRX_FAST __attribute__((optimize("O2")))   /* in an interrupt, 26000 times a second */
#else
#define PDRX_FAST
#endif

class PdSoftRx {
public:
    enum Got : uint8_t { NONE, FRAME, HARD, CABLE };   /* FRAME: SOP, CRC right, buf[0..len) without the CRC */

    /* Takes samples (bit 0 = line over the threshold) up to n or the end of a message. Returns how many. got() tells.
     * 32 at a time: a resting line is one comparison, else the bits go into one word and only the edges are looked at. */
    PDRX_FAST uint32_t feed(const uint16_t *p, uint32_t n)
    {
        m_got      = NONE;
        uint32_t i = 0u;
        while (i < n) {
            if (n - i >= 32u && ((uintptr_t)(p + i) & 3u) == 0u) {
                const uint32_t *const q = (const uint32_t *)(const void *)(p + i);   /* the DMA's ring */
                uint32_t all = 0xFFFFFFFFu, any = 0u;
                if (m_level) {
                    for (uint32_t k = 0; k < 16u; k += 4u) {
                        all &= q[k] & q[k + 1u] & q[k + 2u] & q[k + 3u];
                    }
                } else {
                    for (uint32_t k = 0; k < 16u; k += 4u) {
                        any |= q[k] | q[k + 1u] | q[k + 2u] | q[k + 3u];
                    }
                }
                if (m_level ? (all & 0x00010001u) == 0x00010001u : (any & 0x00010001u) == 0u) {
                    m_cnt += 32u;
                    i += 32u;
                    continue;
                }
                uint32_t bits = 0u;
                for (uint32_t k = 0; k < 16u; k++) {
                    const uint32_t v = q[k] & 0x00010001u;
                    bits = (bits >> 2) | (v << 30) | ((v >> 16) << 31);
                }
                i += edges(bits, 32u);
            } else {
                const uint32_t v = p[i] & 1u;
                i += edges(v, 1u);
            }
            if (m_got != NONE) {
                return i;
            }
        }
        rest();
        return i;
    }

    Got            got() const { return m_got; }
    const uint8_t *buf() const { return m_buf; }
    uint16_t       len() const { return m_len; }
    bool           active() const { return m_st != Hunt || m_ones; }   /* a message or its preamble is coming in */
    uint32_t       edges() const { return m_edges; }
    void restart()                                                    /* our own message was on the line, or samples are missing */
    {
        m_prev = m_cnt = 0u;
        m_skip = m_half = m_ones = false;
        m_win = m_nBits = 0u;
        m_st  = Hunt;
    }

    /* counters */
    uint32_t nFrame = 0u, nCrc = 0u, nCode = 0u, nLong = 0u, nCut = 0u, nCableMsg = 0u, nGlitch = 0u;

    static uint32_t crc(const uint8_t *b, uint32_t n)
    {
        uint32_t c = 0xFFFFFFFFu;
        for (uint32_t i = 0; i < n; i++) {
            c = crcByte(c, b[i]);
        }
        return ~c;
    }

private:
    enum State : uint8_t { Hunt, Data };
    static constexpr uint32_t kGlitch = CFG_PDRX_GLITCH;                                        /* samples, up to this is no edge */
    static constexpr uint32_t kLong   = (CFG_PDRX_HZ / 1000u * 2475u + 999999u) / 1000000u;     /* 3/4 bit: a half or a whole one */
    static constexpr uint32_t kGap    = CFG_PDRX_HZ / 1000u * 5000u / 1000000u;                 /* 1.5 bits: the message is over */
    static_assert(CFG_PDRX_HZ / 1000u * 1515u / 1000000u > kGlitch, "half a bit at 330 kbit/s is longer than a glitch");

    static uint32_t crcByte(uint32_t c, uint8_t b)
    {
        static constexpr uint32_t kT[16] = {0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
                                            0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
        c ^= b;
        c = (c >> 4) ^ kT[c & 15u];
        return (c >> 4) ^ kT[c & 15u];
    }

    /* n samples as bits, oldest first. Returns how many are used: a message can end in the middle. */
    PDRX_FAST uint32_t edges(uint32_t bits, uint32_t n)
    {
        const uint32_t mask = n == 32u ? 0xFFFFFFFFu : (1u << n) - 1u;
        uint32_t       e    = (bits ^ ((bits << 1) | (m_level ? 1u : 0u))) & mask;   /* where a sample differs from the one before */
        uint32_t       from = 0u;
        while (e != 0u) {
            const uint32_t at = lowest(e);
            e &= e - 1u;
            m_cnt += at - from;
            from    = at;
            m_level = !m_level;
            m_edges++;
            edge();
            m_cnt = 0u;
            if (m_got != NONE) {
                m_cnt = 1u;
                return at + 1u;
            }
        }
        m_cnt += n - from;
        return n;
    }

    static uint32_t lowest(uint32_t v)
    {
#if defined(__GNUC__)
        return (uint32_t)__builtin_ctz(v);
#else
        uint32_t k = 0u;
        while ((v & 1u) == 0u) {
            v >>= 1;
            k++;
        }
        return k;
#endif
    }

    void edge()   /* m_cnt samples of one level are over */
    {
        if (m_cnt == 0u) {
            return;
        }
        if (m_cnt <= kGlitch) {
            m_prev += m_cnt;   /* taken into the run before it; the next run goes on with that one */
            m_skip = !m_skip;
            nGlitch++;
            return;
        }
        if (m_skip) {
            m_prev += m_cnt;
            m_skip = false;
            return;
        }
        if (m_prev != 0u) {
            run(m_prev);
        }
        m_prev = m_cnt;
    }

    void rest()   /* end of the samples: what is sure already */
    {
        if (!m_skip && m_cnt > kGlitch && m_prev != 0u) {
            run(m_prev);
            m_prev = 0u;
        } else if (m_prev + m_cnt > kGap && m_skip) {
            run(m_prev + m_cnt);   /* the last bit's end was too short to count as an edge */
            m_prev = 0u;
            m_skip = false;
        }
        if (m_got != NONE) {
            return;
        }
        if (m_cnt > 4u * kGap) {
            m_cnt = 4u * kGap;   /* no overflow in a year of rest */
            if (m_st != Hunt || m_ones) {
                over();
            }
        }
    }

    void over()
    {
        if (m_st == Data) {
            nCut++;
        }
        m_st   = Hunt;
        m_half = m_ones = false;
        m_win = m_nBits = 0u;
    }

    void run(uint32_t n)
    {
        if (n >= kLong) {
            if (m_half) {        /* half a bit missing: the phase was wrong, or an edge is lost */
                m_half = false;
                if (m_st == Data) {
                    nCut++;
                    m_st = Hunt;
                }
            }
            bit(0u);
            if (n > kGap && m_got == NONE) {
                over();
            }
        } else if (m_half) {
            m_half = false;
            bit(1u);
        } else {
            m_half = true;
        }
    }

    void bit(uint32_t b)
    {
        if (m_st == Hunt) {
            m_win = (m_win >> 1) | (b << 25);
            m_ones = m_ones || b != 0u;
            if (m_nBits < 26u) {
                m_nBits++;
                return;
            }
            /* 6 bits of the preamble before it: noise and the inside of a message do not look like that */
            const uint8_t k = (m_win & 0x3Fu) == 0x2Au ? ordered(m_win >> 6) : (uint8_t)0u;
            if (k == 0u) {
                return;
            }
            if (k == 1u || k == 2u) {
                m_st    = Data;
                m_sop   = k;
                m_sym   = 0u;
                m_nSym  = 0u;
                m_len   = 0u;
                m_nib   = false;
                m_crc   = 0xFFFFFFFFu;
            } else {
                m_got = k == 3u ? HARD : CABLE;
                m_ones = false;
                m_win = m_nBits = 0u;
            }
            return;
        }
        m_sym |= b << m_nSym;
        if (++m_nSym < 5u) {
            return;
        }
        const uint8_t s = m_sym;
        m_sym = m_nSym = 0u;
        if (s == 0x0Du) {   /* EOP */
            end();
            return;
        }
        static constexpr uint8_t kNib[32] = {99, 99, 99, 99, 99, 99, 99, 99, 99, 1, 4, 5, 99, 99, 6, 7,
                                             99, 99, 8, 9, 2, 3, 10, 11, 99, 99, 12, 13, 14, 15, 0, 99};
        const uint8_t v = kNib[s];
        if (v > 15u) {
            nCode++;
            m_st = Hunt;
            m_win = m_nBits = 0u;
            return;
        }
        if (!m_nib) {
            m_low = v;
            m_nib = true;
            return;
        }
        m_nib = false;
        if (m_len >= sizeof(m_buf)) {
            nLong++;
            m_st = Hunt;
            m_win = m_nBits = 0u;
            return;
        }
        const uint8_t y = (uint8_t)(m_low | (v << 4));
        m_buf[m_len++]  = y;
        m_crc           = crcByte(m_crc, y);
    }

    void end()
    {
        m_st   = Hunt;
        m_ones = false;
        m_win = m_nBits = 0u;
        if (m_nib || m_len < 6u || m_crc != 0xDEBB20E3u) {   /* what is left when the CRC itself has gone through */
            nCrc++;
            return;
        }
        if (m_sop != 1u) {
            nCableMsg++;   /* SOP' and SOP'': for the cable's chip */
            return;
        }
        m_len = (uint16_t)(m_len - 4u);
        nFrame++;
        m_got = FRAME;
    }

    /* 3 of the 4 K-codes are enough (PD 5.6.1.2.4). 1 SOP, 2 SOP' or SOP'' or their debug kin, 3 Hard Reset, 4 Cable Reset */
    static uint8_t ordered(uint32_t w)
    {
        constexpr uint32_t S1 = 0x18u, S2 = 0x11u, S3 = 0x06u, R1 = 0x07u, R2 = 0x19u;
        struct Set {
            uint32_t w;
            uint8_t  k;
        };
        static constexpr Set kSet[5] = {{S1 | S1 << 5 | S1 << 10 | S2 << 15, 1u}, {S1 | S1 << 5 | S3 << 10 | S3 << 15, 2u},
                                        {S1 | S3 << 5 | S1 << 10 | S3 << 15, 2u}, {R1 | R1 << 5 | R1 << 10 | R2 << 15, 3u},
                                        {R1 | S1 << 5 | R1 << 10 | S3 << 15, 4u}};
        uint8_t found = 0u;
        for (const Set &s : kSet) {
            const uint32_t d = w ^ s.w;
            if (d == 0u) {
                return s.k;
            }
            const uint32_t bad = ((d & 0x1Fu) != 0u) + ((d & 0x3E0u) != 0u) + ((d & 0x7C00u) != 0u) + ((d & 0xF8000u) != 0u);
            if (bad == 1u) {
                found = found == 0u ? s.k : 0xFFu;
            }
        }
        return found == 0xFFu ? 0u : found;   /* two would fit: neither */
    }

    uint32_t m_prev = 0u, m_cnt = 0u, m_win = 0u, m_nBits = 0u, m_crc = 0u, m_edges = 0u;
    uint16_t m_len = 0u;
    bool     m_level = true;
    State    m_st = Hunt;
    Got      m_got = NONE;
    bool     m_skip = false, m_half = false, m_ones = false, m_nib = false;
    uint8_t  m_sop = 0u, m_sym = 0u, m_nSym = 0u, m_low = 0u;
    uint8_t  m_buf[36] = {};   /* header, 7 objects, CRC, 2 to spare */
};
