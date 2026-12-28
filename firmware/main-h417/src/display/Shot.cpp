#include "Place.h"
#include "Shot.h"
#include "pa_cold.h"

#include <string.h>

#if defined(Core_V5F)
#define SHOT_COLD PA_COLD
#else
#define SHOT_COLD   /* V3F takes only crc32 and has no instruction cache */
#endif

namespace {

const char kTrailer[] = "\r\nSHOT END\r\n";

Shot::Transport s_t;
Shot::State     s_st = Shot::State::Idle;
const uint8_t  *s_p;
uint32_t        s_n, s_pos, s_chunk, s_crc, s_shots;
uint16_t        s_w, s_h;
char            s_fmt[8];
char            s_hdr[64];
uint8_t         s_hdrLen;

#if defined(Core_V5F)
/* CRC-32 four bits at a time: only a screenshot asks for it, 64 bytes instead of 1 KB */
const uint32_t kCrc4[16] = {
    0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
    0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu,
};
#else
uint32_t        s_table[256];
bool            s_tableUp;

LCD_CODE void table()
{
    for (uint32_t i = 0; i < 256u; i++) {
        uint32_t c = i;
        for (uint8_t k = 0; k < 8u; k++) {
            c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        }
        s_table[i] = c;
    }
    s_tableUp = true;
}
#endif

SHOT_COLD LCD_CODE char *dec(char *o, uint32_t v)
{
    char    d[10];
    uint8_t m = 0;
    do {
        d[m++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v && m < 10u);
    while (m) {
        *o++ = d[--m];
    }
    return o;
}

}  // namespace

namespace Shot {

SHOT_COLD LCD_CODE uint32_t crc32(uint32_t crc, const uint8_t *p, uint32_t n)
{
#if !defined(Core_V5F)
    if (!s_tableUp) {
        table();
    }
#endif
    crc = ~crc;
    for (uint32_t i = 0; i < n; i++) {
#if defined(Core_V5F)
        crc ^= p[i];
        crc = kCrc4[crc & 15u] ^ (crc >> 4);
        crc = kCrc4[crc & 15u] ^ (crc >> 4);
#else
        crc = s_table[(crc ^ p[i]) & 0xFFu] ^ (crc >> 8);
#endif
    }
    return ~crc;
}

SHOT_COLD LCD_CODE uint8_t header(char *out, uint16_t w, uint16_t h, const char *fmt, uint32_t n, uint32_t crc)
{
    char *o = out;
    memcpy(o, "SHOT ", 5);
    o = dec(o + 5, w);
    *o++ = ' ';
    o = dec(o, h);
    *o++ = ' ';
    const size_t fl = strlen(fmt);
    memcpy(o, fmt, fl);
    o += fl;
    *o++ = ' ';
    o = dec(o, n);
    *o++ = ' ';
    static const char kHex[] = "0123456789abcdef";
    for (int sh = 28; sh >= 0; sh -= 4) {
        *o++ = kHex[(crc >> sh) & 15u];
    }
    *o++ = '\r';
    *o++ = '\n';
    *o   = '\0';
    return (uint8_t)(o - out);
}

SHOT_COLD LCD_CODE bool start(const Transport &t, const uint8_t *payload, uint32_t n, uint16_t w, uint16_t h, const char *fmt,
           uint32_t chunk)
{
    if (s_st != State::Idle || !payload || n == 0u || chunk == 0u || chunk > 0xFFFFu || strlen(fmt) >= sizeof(s_fmt) ||
        !t.claim || !t.send || !t.idle || !t.release) {
        return false;
    }
    s_t     = t;
    s_p     = payload;
    s_n     = n;
    s_w     = w;
    s_h     = h;
    s_chunk = chunk;
    memcpy(s_fmt, fmt, strlen(fmt) + 1u);
    s_pos = 0;
    s_crc = 0;
    s_st  = State::Crc;
    return true;
}

/* a screenshot runs */
SHOT_COLD LCD_CODE static void step()
{
    switch (s_st) {
    case State::Idle:
        return;
    case State::Crc: {                                // one chunk per call: the loop is never held up
        const uint32_t k = s_n - s_pos < s_chunk ? s_n - s_pos : s_chunk;
        s_crc = crc32(s_crc, s_p + s_pos, k);
        s_pos += k;
        if (s_pos >= s_n) {
            s_hdrLen = header(s_hdr, s_w, s_h, s_fmt, s_n, s_crc);
            s_st     = State::Claim;
        }
        return;
    }
    case State::Claim:
        if (s_t.claim()) {
            s_st = State::Header;
        }
        return;
    case State::Header:
        if (s_t.send(reinterpret_cast<const uint8_t *>(s_hdr), s_hdrLen)) {
            s_pos = 0;
            s_st  = State::Payload;
        }
        return;
    case State::Payload: {
        const uint32_t k = s_n - s_pos < s_chunk ? s_n - s_pos : s_chunk;
        if (s_t.send(s_p + s_pos, k)) {
            s_pos += k;
            if (s_pos >= s_n) {
                s_st = State::Trailer;
            }
        }
        return;
    }
    case State::Trailer:
        if (s_t.send(reinterpret_cast<const uint8_t *>(kTrailer), sizeof(kTrailer) - 1u)) {
            s_st = State::Drain;
        }
        return;
    case State::Drain:
        if (s_t.idle()) {
            s_t.release();
            s_shots++;
            s_st = State::Idle;
        }
        return;
    }
}

LCD_CODE void task()
{
    if (s_st != State::Idle) {
        step();
    }
}

SHOT_COLD LCD_CODE void cancel()
{
    if (s_st >= State::Header) {
        s_t.release();
    }
    s_st = State::Idle;
}

LCD_CODE bool  active() { return s_st != State::Idle; }
LCD_CODE State state() { return s_st; }

SHOT_COLD LCD_CODE const char *stateName()
{
    static const char *const kN[7] = {"idle", "crc", "claim", "header", "payload", "trailer", "drain"};
    return kN[(uint8_t)s_st];
}

SHOT_COLD LCD_CODE uint32_t sent() { return s_st == State::Payload ? s_pos : (s_st >= State::Trailer ? s_n : 0u); }
LCD_CODE uint32_t crc() { return s_crc; }
LCD_CODE uint32_t shots() { return s_shots; }

}  // namespace Shot
