/*
 * net/HttpParse.cpp - the pure parts of net/Http: request lines, the WebSocket key and frames. Host test
 * test/web_test.cpp.
 */
#include <string.h>

#include "net/Hash.h"
#include "net/Http.h"
#include "pa_cold.h"

namespace {

using Http::Method;
using Http::Req;
using Http::WsRx;

PA_COLD_DATA const char kGuid[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";   /* RFC 6455 1.3 */

bool ieq(const char *a, const char *b, size_t n)   /* b lower case */
{
    for (size_t i = 0; i < n; i++) {
        const char c = (a[i] >= 'A' && a[i] <= 'Z') ? (char)(a[i] + 32) : a[i];
        if (c != b[i]) {
            return false;
        }
    }
    return true;
}

bool has(const char *v, size_t n, const char *tok)   /* a comma list holds the token, any case */
{
    const size_t k = strlen(tok);
    for (size_t i = 0; i + k <= n; i++) {
        if (ieq(v + i, tok, k) && (i == 0 || v[i - 1] == ' ' || v[i - 1] == ',') && (i + k == n || v[i + k] == ' ' || v[i + k] == ',')) {
            return true;
        }
    }
    return false;
}

/* Host, or the Origin of the page that asks (any scheme: a proxy sends ws://). The first of the two is
 * kept, the second compared with it. Port 80 is no port. A second one of a kind, or one cut short, matches nothing. */
PA_COLD void site(Req &r, bool origin, const char *v, uint16_t n, bool truncated)
{
    bool &seen = origin ? r.origin : r.host;
    bool  ok   = !truncated;
    if (origin) {
        uint16_t k = 0;
        while (k + 3u <= n && memcmp(v + k, "://", 3) != 0) {
            k++;
        }
        const bool scheme = k != 0u && k + 3u <= n;   /* "null" has none */
        ok = ok && scheme;
        k  = scheme ? (uint16_t)(k + 3u) : 0u;
        v += k;
        n = (uint16_t)(n - k);
    }
    if (n >= 3u && memcmp(v + n - 3u, ":80", 3) == 0) {
        n = (uint16_t)(n - 3u);
    }
    ok = ok && n != 0u && n <= sizeof(r.site);
    if (seen) {
        r.bad = true;
    } else if (origin ? r.host : r.origin) {
        r.same = ok && n == r.siteN && ieq(v, r.site, n);
    } else if (ok) {
        for (uint16_t i = 0; i < n; i++) {
            r.site[i] = (v[i] >= 'A' && v[i] <= 'Z') ? (char)(v[i] + 32) : v[i];
        }
        r.siteN = (uint8_t)n;
    }
    seen = true;
}

/* A foreign name can be made to point at the unit (DNS rebinding): only an address or the unit's own name is its host. */
PA_COLD bool ipv4(const char *v, uint8_t n)   /* 0.0.0.0 to 255.255.255.255, no leading zeros */
{
    uint8_t i = 0;
    for (uint8_t part = 1;; part++) {
        const uint8_t a = i;
        uint32_t      x = 0;
        while (i < n && i - a < 3 && v[i] >= '0' && v[i] <= '9') {
            x = x * 10u + (uint32_t)(v[i++] - '0');
        }
        if (i == a || x > 255u || (v[a] == '0' && i - a > 1)) {
            return false;
        }
        if (part == 4u) {
            return i == n;
        }
        if (i == n || v[i++] != '.') {
            return false;
        }
    }
}

PA_COLD bool ownName(const char *v, uint8_t n, const char *host)   /* v in lower case */
{
    const size_t h = strlen(host);
    return h != 0u && (n == h || (n == h + 6u && memcmp(v + h, ".local", 6) == 0)) && ieq(host, v, h);
}

}  // namespace

namespace Http {

/* ---------------------------------------------------------------- parser */

PA_COLD void reqReset(Req &r)
{
    memset(&r, 0, sizeof(r));
}

/* a line of a page request: none on an open stream */
PA_COLD bool reqLine(Req &r, const char *l, uint16_t n, bool truncated)
{
    if (r.lines == 0u && n == 0u && !truncated) {
        return false;   /* RFC 9112 2.2: empty lines before a request are skipped */
    }
    const bool first = r.lines == 0u;
    if (r.lines != 0xFFu) {   /* stays at 255: a wrap to 0 took a header for a request line and cleared bad (review 12-21) */
        r.lines++;
    }
    if (first) {   /* request line: METHOD SP target SP HTTP/1.x */
        uint16_t a = 0;
        while (a < n && l[a] != ' ') {
            a++;
        }
        r.method = (a == 3u && memcmp(l, "GET", 3) == 0)    ? Method::Get
                   : (a == 4u && memcmp(l, "HEAD", 4) == 0) ? Method::Head
                   : (a == 4u && memcmp(l, "POST", 4) == 0) ? Method::Post
                   : (a == 3u && memcmp(l, "PUT", 3) == 0)  ? Method::Put
                                                             : Method::Other;
        uint16_t b = (uint16_t)(a + 1u), e = b;
        while (e < n && l[e] != ' ') {
            e++;
        }
        if (a == 0u || a >= n || e >= n || n - e - 1u != 8u || memcmp(l + e + 1u, "HTTP/1.", 7) != 0) {
            r.bad = !truncated;
            r.longPath = truncated;
            return false;
        }
        r.http10 = l[e + 8u] == '0';
        uint16_t q = b;
        while (q < e && l[q] != '?') {
            q++;
        }
        r.cacheQ = q + 2u < e && l[q + 1u] == 'v' && l[q + 2u] == '=';
        if ((size_t)(q - b) >= sizeof(r.path)) {
            r.longPath = true;
            q = (uint16_t)(b + sizeof(r.path) - 1u);
        }
        r.pathN = (uint8_t)(q - b);
        memcpy(r.path, l + b, r.pathN);
        r.path[r.pathN] = '\0';
        return false;
    }
    if (n == 0u && !truncated) {
        return true;
    }
    if (r.lines > 100u) {
        r.bad = true;
    }
    uint16_t c = 0;
    while (c < n && l[c] != ':') {
        c++;
    }
    if (c >= n) {
        r.bad = r.bad || !truncated;
        return false;
    }
    uint16_t v = (uint16_t)(c + 1u), e = n;
    while (v < e && (l[v] == ' ' || l[v] == '\t')) {
        v++;
    }
    while (e > v && (l[e - 1u] == ' ' || l[e - 1u] == '\t')) {
        e--;
    }
    const char    *val = l + v;
    const uint16_t vn  = (uint16_t)(e - v);
    if (c == 14u && ieq(l, "content-length", 14)) {
        uint32_t x = 0;
        bool     okv = vn != 0u && vn <= 9u && !truncated;
        for (uint16_t k = 0; k < vn && okv; k++) {
            okv = val[k] >= '0' && val[k] <= '9';
            x   = x * 10u + (uint32_t)(val[k] - '0');
        }
        if (!okv || (r.hasLen && r.clen != x)) {
            r.bad = true;
        }
        r.clen   = x;
        r.hasLen = true;
    } else if (c == 17u && ieq(l, "transfer-encoding", 17)) {
        r.chunked = true;   /* any coding: only plain bodies are taken */
    } else if (c == 10u && ieq(l, "connection", 10)) {
        r.connClose   = r.connClose || has(val, vn, "close");
        r.connKeep    = r.connKeep || has(val, vn, "keep-alive");
        r.connUpgrade = r.connUpgrade || has(val, vn, "upgrade");
    } else if (c == 7u && ieq(l, "upgrade", 7)) {
        r.upgrade = has(val, vn, "websocket");
    } else if (c == 17u && ieq(l, "sec-websocket-key", 17)) {
        r.keyN = (uint8_t)(vn < sizeof(r.key) ? vn : 0u);
        memcpy(r.key, val, r.keyN);
    } else if (c == 21u && ieq(l, "sec-websocket-version", 21)) {
        r.wsV13 = vn == 2u && val[0] == '1' && val[1] == '3';
    } else if (c == 4u && ieq(l, "host", 4)) {
        site(r, false, val, vn, truncated);
    } else if (c == 6u && ieq(l, "origin", 6)) {
        site(r, true, val, vn, truncated);
    } else if (c == 6u && ieq(l, "expect", 6)) {
        r.expect100 = vn == 12u && ieq(val, "100-continue", 12);
    }
    return false;
}

PA_COLD bool sameSite(const Req &r, const char *host) { return !r.origin || (r.same && (ipv4(r.site, r.siteN) || ownName(r.site, r.siteN, host))); }

PA_COLD bool queryOnly(const char *s, uint16_t n)
{
    char     quote = '\0';
    bool     head = true, any = false, q = false;
    uint16_t hn    = 0;
    for (uint16_t i = 0; i <= n; i++) {
        const char c = i < n ? s[i] : ';';
        if (quote != '\0' && i != n && c != '\n') {   /* as in net/Scpi: the same sign ends it, or the line */
            quote = c != quote ? quote : '\0';
            continue;
        }
        quote = '\0';
        if (c == ';' || c == '\n' || c == '\r') {   /* the end of one command */
            if (hn != 0u && !q) {
                return false;
            }
            head = true;
            hn   = 0u;
            q    = false;
            continue;
        }
        if (c == '"' || c == '\'') {
            quote = c;
        }
        if (head) {
            if (c == ' ' || c == '\t') {
                head = hn == 0u;   /* leading blanks, or the end of the header */
                continue;
            }
            hn++;
            any = true;
            q   = c == '?';
        }
    }
    return any;
}

PA_COLD void wsAccept(const char *key, uint8_t n, char out[29])
{
    Hash::Sha1 c;
    Hash::sha1Begin(c);
    Hash::sha1Add(c, key, n);
    Hash::sha1Add(c, kGuid, sizeof(kGuid) - 1u);
    uint8_t d[20];
    Hash::sha1End(c, d);
    (void)Hash::base64(d, 20u, out);
}

void wsReset(WsRx &w) { memset(&w, 0, sizeof(w)); }

uint8_t wsEnd(WsRx &w)   /* the frame is complete */
{
    uint8_t ev = 0u;
    if (w.op >= 8u) {
        w.ctlOp = w.op;
        ev      = Http::kWsCtl;
    } else if (w.fin) {
        ev = Http::kWsEnd;
    }
    w.hn = w.need = 0u;
    return ev;
}

uint8_t wsIn(WsRx &w, uint8_t b, uint8_t &data)
{
    if (w.hn < 2u || w.hn < w.need) {   /* header */
        w.hdr[w.hn++] = b;
        if (w.hn == 2u) {
            const uint8_t len7 = w.hdr[1] & 0x7Fu;
            w.fin    = (w.hdr[0] & 0x80u) != 0u;
            w.op     = w.hdr[0] & 0x0Fu;
            w.masked = (w.hdr[1] & 0x80u) != 0u;
            w.need   = (uint8_t)(2u + (len7 == 126u ? 2u : len7 == 127u ? 8u : 0u) + (w.masked ? 4u : 0u));
            if (!w.masked || (w.hdr[0] & 0x70u) != 0u) {
                return Http::kWsErr;   /* a client frame is masked; no extensions were agreed */
            }
            if (w.op >= 8u && (!w.fin || len7 > 125u)) {
                return Http::kWsErr;
            }
            if (w.op < 8u && (w.op == 0u) != w.inMsg) {
                return Http::kWsErr;   /* continuation without a message, or a new message inside one */
            }
            if (w.op != 0u && w.op != 1u && w.op != 2u && w.op != 8u && w.op != 9u && w.op != 10u) {
                return Http::kWsErr;
            }
        }
        if (w.hn < 2u || w.hn < w.need) {
            return 0u;
        }
        const uint8_t len7 = w.hdr[1] & 0x7Fu;
        uint8_t       at   = 2u;
        if (len7 == 126u) {
            w.left = ((uint32_t)w.hdr[2] << 8) | w.hdr[3];
            at     = 4u;
        } else if (len7 == 127u) {
            if (w.hdr[2] | w.hdr[3] | w.hdr[4] | w.hdr[5] | (w.hdr[6] & 0x80u)) {
                return Http::kWsErr;   /* over 2 GB */
            }
            w.left = ((uint32_t)w.hdr[6] << 24) | ((uint32_t)w.hdr[7] << 16) | ((uint32_t)w.hdr[8] << 8) | w.hdr[9];
            at     = 10u;
        } else {
            w.left = len7;
        }
        memcpy(w.mask, w.hdr + at, 4);
        w.mi   = 0u;
        w.ctlN = 0u;
        if (w.op < 8u) {
            w.inMsg = !w.fin;
        }
        return w.left == 0u ? wsEnd(w) : 0u;
    }
    b ^= w.mask[w.mi++ & 3u];
    w.left--;
    uint8_t ev = 0u;
    if (w.op >= 8u) {
        w.ctl[w.ctlN++] = b;
    } else {
        data = b;
        ev   = Http::kWsData;
    }
    return w.left == 0u ? (uint8_t)(ev | wsEnd(w)) : ev;
}

}  // namespace Http
