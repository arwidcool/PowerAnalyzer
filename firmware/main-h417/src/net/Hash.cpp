/*
 * net/Hash.cpp - see Hash.h. FIPS 180-4 sections 6.1 (SHA-1) and 6.2 (SHA-256); RFC 4648 section 4 (base64).
 */
#include "net/Hash.h"

#include <string.h>

#include "pa_cold.h"

namespace {

inline uint32_t rol(uint32_t x, unsigned r) { return (x << r) | (x >> (32u - r)); }
inline uint32_t ror(uint32_t x, unsigned r) { return (x >> r) | (x << (32u - r)); }
inline uint32_t be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
inline void     put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

/* FIPS 180-4 4.2.2: 256 B */
const uint32_t kK256[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

PA_COLD void block256(uint32_t *h, const uint8_t *p)
{
    uint32_t w[16];
    for (unsigned i = 0; i < 16u; i++) {
        w[i] = be32(p + 4u * i);
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
    for (unsigned t = 0; t < 64u; t++) {
        uint32_t wt;
        if (t < 16u) {
            wt = w[t];
        } else {   /* the message schedule kept in a 16-word ring */
            const uint32_t x = w[(t + 1u) & 15u], y = w[(t + 14u) & 15u];
            wt = w[t & 15u] += (ror(x, 7) ^ ror(x, 18) ^ (x >> 3)) + w[(t + 9u) & 15u] + (ror(y, 17) ^ ror(y, 19) ^ (y >> 10));
        }
        const uint32_t t1 = k + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & f) ^ (~e & g)) + kK256[t] + wt;
        const uint32_t t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        k = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
}

PA_COLD void block1(uint32_t *h, const uint8_t *p)
{
    uint32_t w[16];
    for (unsigned i = 0; i < 16u; i++) {
        w[i] = be32(p + 4u * i);
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (unsigned t = 0; t < 80u; t++) {
        uint32_t wt;
        if (t < 16u) {
            wt = w[t];
        } else {
            wt = w[t & 15u] = rol(w[(t + 13u) & 15u] ^ w[(t + 8u) & 15u] ^ w[(t + 2u) & 15u] ^ w[t & 15u], 1);
        }
        uint32_t f, k;
        if (t < 20u) {
            f = (b & c) | (~b & d); k = 0x5a827999u;
        } else if (t < 40u) {
            f = b ^ c ^ d; k = 0x6ed9eba1u;
        } else if (t < 60u) {
            f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdcu;
        } else {
            f = b ^ c ^ d; k = 0xca62c1d6u;
        }
        const uint32_t tmp = rol(a, 5) + f + e + k + wt;
        e = d; d = c; c = rol(b, 30); b = a; a = tmp;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

/* the last block(s): 0x80, zeros, the length in bits, big-endian */
template <typename F>
void pad(uint8_t *blk, uint32_t used, uint32_t bitsHi, uint32_t bitsLo, uint32_t *h, F fn)
{
    blk[used++] = 0x80u;
    if (used > 56u) {
        memset(blk + used, 0, 64u - used);
        fn(h, blk);
        used = 0u;
    }
    memset(blk + used, 0, 56u - used);
    put32(blk + 56, bitsHi);
    put32(blk + 60, bitsLo);
    fn(h, blk);
}

}  // namespace

namespace Hash {

PA_COLD void sha1Begin(Sha1 &c)
{
    static PA_COLD_DATA const uint32_t kH[5] = {0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u, 0xc3d2e1f0u};
    memcpy(c.h, kH, sizeof(kH));
    c.n = 0u;
}

PA_COLD void sha1Add(Sha1 &c, const void *d, size_t n)
{
    const uint8_t *p = (const uint8_t *)d;
    while (n) {
        const uint32_t at = c.n & 63u, k = (uint32_t)(n < 64u - at ? n : 64u - at);
        memcpy(c.blk + at, p, k);
        c.n += k; p += k; n -= k;
        if ((c.n & 63u) == 0u) {
            block1(c.h, c.blk);
        }
    }
}

PA_COLD void sha1End(Sha1 &c, uint8_t out[20])
{
    pad(c.blk, c.n & 63u, c.n >> 29, c.n << 3, c.h, block1);
    for (unsigned i = 0; i < 5u; i++) {
        put32(out + 4u * i, c.h[i]);
    }
}

PA_COLD void sha256Begin(Sha256 &c)
{
    static const uint32_t kH[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                                   0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    memcpy(c.h, kH, sizeof(kH));
    c.lo = c.hi = 0u;
}

void sha256Add(Sha256 &c, const void *d, size_t n)
{
    const uint8_t *p = (const uint8_t *)d;
    while (n) {
        const uint32_t at = c.lo & 63u;
        uint32_t k;
        if (at == 0u && n >= 64u) {   /* whole blocks straight from the source */
            block256(c.h, p);
            k = 64u;
        } else {
            k = (uint32_t)(n < 64u - at ? n : 64u - at);
            memcpy(c.blk + at, p, k);
            if (at + k == 64u) {
                block256(c.h, c.blk);
            }
        }
        c.hi += (c.lo + k < c.lo) ? 1u : 0u;
        c.lo += k; p += k; n -= k;
    }
}

PA_COLD void sha256End(Sha256 &c, uint8_t out[32])
{
    pad(c.blk, c.lo & 63u, (c.hi << 3) | (c.lo >> 29), c.lo << 3, c.h, block256);
    for (unsigned i = 0; i < 8u; i++) {
        put32(out + 4u * i, c.h[i]);
    }
}

PA_COLD size_t base64(const uint8_t *s, size_t n, char *d)
{
    static PA_COLD_DATA const char kB[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3u) {
        const uint32_t v = ((uint32_t)s[i] << 16) | (i + 1u < n ? (uint32_t)s[i + 1u] << 8 : 0u) | (i + 2u < n ? s[i + 2u] : 0u);
        d[o++] = kB[(v >> 18) & 63u];
        d[o++] = kB[(v >> 12) & 63u];
        d[o++] = i + 1u < n ? kB[(v >> 6) & 63u] : '=';
        d[o++] = i + 2u < n ? kB[v & 63u] : '=';
    }
    d[o] = '\0';
    return o;
}

PA_COLD void hex(const uint8_t *s, size_t n, char *d)
{
    for (size_t i = 0; i < n; i++) {
        d[2u * i]      = "0123456789abcdef"[s[i] >> 4];
        d[2u * i + 1u] = "0123456789abcdef"[s[i] & 15u];
    }
    d[2u * n] = '\0';
}

PA_COLD bool unhex32(const char *s, uint8_t out[32])
{
    for (unsigned i = 0; i < 64u; i++) {
        const char ch = s[i];
        uint8_t    v;
        if (ch >= '0' && ch <= '9') {
            v = (uint8_t)(ch - '0');
        } else if ((ch | 0x20) >= 'a' && (ch | 0x20) <= 'f') {
            v = (uint8_t)((ch | 0x20) - 'a' + 10);
        } else {
            return false;
        }
        out[i >> 1] = (uint8_t)((i & 1u) ? (out[i >> 1] | v) : (v << 4));
    }
    return true;
}

}  // namespace Hash
