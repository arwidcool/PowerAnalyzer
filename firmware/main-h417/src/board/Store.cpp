#include "board/Store.h"

#include <string.h>

#include "board/Eeprom.h"

#include "board_config.h"
#include "pa_cold.h"

namespace {

constexpr uint32_t kHdr = 16u;
static_assert(CFG_STORE_BUF > kHdr, "store buffer");

enum Phase : uint8_t { LoadA, LoadB, SaveW, SaveR };

uint8_t         s_buf[CFG_STORE_BUF];
Store::Rec     *s_r;
Store::DoneFn   s_cb;
bool            s_op;
bool            s_pend;     /* the EEPROM was busy: start the transfer again */
volatile bool   s_fin;
volatile bool   s_ok;
Phase           s_ph;
bool            s_have;     /* a valid copy found so far */
uint8_t         s_best;
uint32_t        s_bestSeq;
uint32_t        s_under;    /* a copy from this number on does not count */
uint8_t         s_good;     /* copies valid */
uint32_t        s_newSeq;
bool            s_first;    /* a save that reads the numbers first: the load before it got no answer */

uint32_t crcUpdate(uint32_t c, const uint8_t *p, uint32_t n)
{
    while (n--) {
        c ^= *p++;
        for (uint8_t i = 0; i < 8u; i++) {   /* bit by bit: arithmetic, no table in RAM */
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        }
    }
    return c;
}

uint32_t imageCrc(uint16_t len) { return ~crcUpdate(crcUpdate(0xFFFFFFFFu, s_buf, 12u), s_buf + kHdr, len); }

void rd32(const uint8_t *p, uint32_t &v) { memcpy(&v, p, 4); }

/* 0 valid, 1 blank (erased), 2 bad. Sets seq when valid. */
PA_COLD uint8_t check(const Store::Rec &r, uint32_t &seq)
{
    uint32_t m, crc;
    uint16_t ver, len;
    rd32(s_buf, m);
    memcpy(&ver, s_buf + 4, 2);
    memcpy(&len, s_buf + 6, 2);
    rd32(s_buf + 8, seq);
    rd32(s_buf + 12, crc);
    if (m == 0xFFFFFFFFu && crc == 0xFFFFFFFFu) {
        return 1u;
    }
    return (m == r.magic && ver == r.ver && len == r.len && crc == imageCrc(r.len)) ? 0u : 2u;
}

void onIo(bool ok, void *)
{
    s_ok  = ok;
    s_fin = true;
}

PA_COLD void start()
{
    Store::Rec &r = *s_r;
    const uint16_t n = (uint16_t)(kHdr + r.len);
    switch (s_ph) {
    case LoadA:
    case LoadB: s_pend = !Eeprom::read(r.addr[s_ph == LoadA ? 0 : 1], s_buf, n, onIo, nullptr); break;
    case SaveW: s_pend = !Eeprom::write(r.addr[r.next], s_buf, n, onIo, nullptr); break;
    default:    s_pend = !Eeprom::read(r.addr[r.next], s_buf, n, onIo, nullptr); break;
    }
}

PA_COLD void end(Store::Result res)
{
    s_r->res = res;
    s_op     = false;
    if (s_cb) {
        s_cb(*s_r);
    }
}

}  // namespace

namespace Store {

uint32_t crc32(const uint8_t *p, uint32_t n, uint32_t before) { return ~crcUpdate(~before, p, n); }

PA_COLD static bool begin(Rec &r, DoneFn done, Phase ph)
{
    if (s_op || r.len + kHdr > CFG_STORE_BUF) {
        return false;
    }
    s_op = true;
    s_r  = &r;
    s_cb = done;
    s_ph = ph;
    s_fin = false;
    return true;
}

PA_COLD bool load(Rec &r, DoneFn done, uint32_t under)
{
    if (!begin(r, done, LoadA)) {
        return false;
    }
    s_under = under;
    s_first = false;
    s_have = false;
    s_good = 0u;
    s_best = 0u;
    s_bestSeq = 0u;
    start();
    return true;
}

PA_COLD static void write(Rec &r)
{
    s_ph     = SaveW;
    s_newSeq = r.seq + 1u;
    const uint32_t ver_len = (uint32_t)r.ver | ((uint32_t)r.len << 16);
    memcpy(s_buf, &r.magic, 4);
    memcpy(s_buf + 4, &ver_len, 4);
    memcpy(s_buf + 8, &s_newSeq, 4);
    memcpy(s_buf + kHdr, r.data, r.len);
    const uint32_t crc = imageCrc(r.len);
    memcpy(s_buf + 12, &crc, 4);
    start();
}

PA_COLD bool save(Rec &r, DoneFn done)
{
    if (r.seq == 0u && r.res == Fail) {   /* number 1 would lose to an older copy */
        const bool ok = load(r, done);
        s_first       = s_first || ok;
        return ok;
    }
    if (!begin(r, done, SaveW)) {
        return false;
    }
    write(r);
    return true;
}

bool busy() { return s_op; }

/* A transfer of the record under way is done */
PA_COLD static void landed()
{
    s_fin = false;
    Rec &r = *s_r;
    if (!s_ok && s_ph >= SaveW) {
        end(Fail);
        return;
    }
    switch (s_ph) {
    case LoadA:
    case LoadB: {
        const uint8_t i = s_ph == LoadA ? 0u : 1u;
        uint32_t      seq = 0u;
        const uint8_t c = s_ok ? check(r, seq) : (uint8_t)3u;   /* no answer: the other copy may still be good */
        if (c == 0u && seq < s_under) {
            s_good = (uint8_t)(s_good | (1u << i));
            if (!s_have || seq > s_bestSeq) {
                s_have    = true;
                s_best    = i;
                s_bestSeq = seq;
                if (!s_first) {
                    memcpy(r.data, s_buf + kHdr, r.len);
                }
            }
        } else if (c == 1u) {
            s_good = (uint8_t)(s_good | (4u << i));   /* blank */
        } else if (c == 3u) {
            s_good = (uint8_t)(s_good | 16u);
        }
        if (s_ph == LoadA) {
            s_ph = LoadB;
            start();
            return;
        }
        if (s_have) {
            r.seq  = s_bestSeq;
            r.next = (uint8_t)(s_best ^ 1u);
        } else {
            r.seq  = 0u;
            r.next = 0u;
        }
        if (s_first && (s_have || (s_good & 16u) == 0u)) {
            write(r);
        } else if (s_have) {
            end((s_good & 3u) == 3u ? Ok : Part);
        } else {
            end((s_good & 16u) != 0u ? Fail : (s_good & 12u) == 12u ? Blank : Bad);
        }
        return;
    }
    case SaveW:
        s_ph = SaveR;
        start();
        return;
    default: {
        uint32_t seq = 0u;
        if (check(r, seq) != 0u || seq != s_newSeq) {   /* not against r.data: it may have changed since */
            end(Fail);
            return;
        }
        r.seq  = s_newSeq;
        r.next = (uint8_t)(r.next ^ 1u);
        end(Ok);
    }
    }
}

void task()   /* hot: every main-loop pass */
{
    if (!s_op) {
        return;
    }
    if (s_pend) {
        start();
        return;
    }
    if (!s_fin) {
        return;
    }
    landed();
}

}  // namespace Store
