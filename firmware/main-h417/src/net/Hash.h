/*
 * net/Hash.h - SHA-1 (WebSocket handshake, RFC 6455 4.2.2), SHA-256 (web app update, FIPS 180-4) and base64
 * (RFC 4648). PORTABLE, small: no table over 256 B. Host test: test/web_test.cpp (FIPS and RFC 6455 vectors).
 * Both hashes take any number of bytes per call, so a big file is hashed a piece per task() pass.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace Hash {

struct Sha1 {
    uint32_t h[5];
    uint32_t n;          /* bytes so far (a handshake hashes 60 B) */
    uint8_t  blk[64];
};
void sha1Begin(Sha1 &c);
void sha1Add(Sha1 &c, const void *d, size_t n);
void sha1End(Sha1 &c, uint8_t out[20]);

struct Sha256 {
    uint32_t h[8];
    uint32_t lo, hi;     /* bytes so far, 64 bits without 64-bit arithmetic */
    uint8_t  blk[64];
};
void sha256Begin(Sha256 &c);
void sha256Add(Sha256 &c, const void *d, size_t n);
void sha256End(Sha256 &c, uint8_t out[32]);

/* base64 of n bytes into d (4 * ceil(n / 3) characters, then a NUL). Returns the characters written. */
size_t base64(const uint8_t *s, size_t n, char *d);
/* 2 lower-case hex characters per byte, then a NUL */
void hex(const uint8_t *s, size_t n, char *d);
/* 64 hex characters (either case) to 32 bytes; false = not hex */
bool unhex32(const char *s, uint8_t out[32]);

}  // namespace Hash
