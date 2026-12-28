/*
 * net/WebStore.cpp - see WebStore.h.
 */
#include "net/WebStore.h"

#include <string.h>

#include "board_config.h"
#include "pa_cold.h"

namespace {

const WebStore::Port *s_port;
uint8_t               s_holder;
uint8_t               s_q[CFG_WEB_STORE_QUEUE];   /* waiting holders, oldest first */
uint8_t               s_qN;

void unqueue(uint8_t who)
{
    uint8_t k = 0;
    for (uint8_t i = 0; i < s_qN; i++) {
        if (s_q[i] != who) {
            s_q[k++] = s_q[i];
        }
    }
    s_qN = k;
}

bool ok83(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '~' || c == '!' || c == '#' ||
           c == '$' || c == '%' || c == '&' || c == '(' || c == ')' || c == '@' || c == '^' || c == '{' || c == '}';
}

}  // namespace

namespace WebStore {

PA_COLD void attach(const Port *p) { s_port = p; }
const Port  *port() { return s_port; }

bool take(uint8_t who)
{
    if (s_holder == who) {
        return true;
    }
    bool queued = false;
    for (uint8_t i = 0; i < s_qN; i++) {
        queued = queued || s_q[i] == who;
    }
    if (!queued && s_qN < CFG_WEB_STORE_QUEUE) {
        s_q[s_qN++] = who;
    }
    if (s_holder != kNobody || s_qN == 0u || s_q[0] != who) {
        return false;   /* someone else first */
    }
    unqueue(who);
    s_holder = who;
    return true;
}

void give(uint8_t who)
{
    if (s_holder == who) {
        s_holder = kNobody;
    }
    unqueue(who);
}

uint8_t position(uint8_t who)
{
    if (s_holder == who) {
        return 0u;
    }
    for (uint8_t i = 0; i < s_qN; i++) {
        if (s_q[i] == who) {
            return (uint8_t)(i + 1u);
        }
    }
    return 0xFFu;
}

PA_COLD const char *waitText(uint8_t w)
{
    static const char *const kT[] = {"", "clip", "font load", "panel update", "card test", "card not ready"};
    return w < sizeof(kT) / sizeof(kT[0]) ? kT[w] : "card";
}

uint8_t holder() { return s_holder; }

PA_COLD bool name83(const char *s, size_t n, char out[11])
{
    memset(out, ' ', 11);
    size_t i = 0, k = 0;
    for (; i < n && s[i] != '.'; i++) {
        const char c = (s[i] >= 'a' && s[i] <= 'z') ? (char)(s[i] - 32) : s[i];
        if (k == 8u || !ok83(c)) {
            return false;
        }
        out[k++] = c;
    }
    if (k == 0u) {
        return false;
    }
    if (i == n) {
        return true;
    }
    for (i++, k = 8u; i < n; i++) {
        const char c = (s[i] >= 'a' && s[i] <= 'z') ? (char)(s[i] - 32) : s[i];
        if (k == 11u || !ok83(c)) {
            return false;
        }
        out[k++] = c;
    }
    return k > 8u;
}

PA_COLD const char *type83(const char name[11])
{
    static const struct {
        char        ext[4];
        const char *type;
    } kT[] = {
        {"HTM", "text/html; charset=utf-8"}, {"JS ", "text/javascript"}, {"CSS", "text/css"},
        {"WSM", "application/wasm"},         {"WF2", "font/woff2"},      {"TXT", "text/plain; charset=utf-8"},
        {"VER", "application/json"},         {"ICO", "image/x-icon"},
    };
    for (const auto &t : kT) {
        if (memcmp(name + 8, t.ext, 3) == 0) {
            return t.type;
        }
    }
    return nullptr;
}

PA_COLD void text83(const char name[11], char *out)
{
    size_t k = 0;
    for (size_t i = 0; i < 8u && name[i] != ' '; i++) {
        out[k++] = name[i];
    }
    if (name[8] != ' ') {
        out[k++] = '.';
        for (size_t i = 8; i < 11u && name[i] != ' '; i++) {
            out[k++] = name[i];
        }
    }
    out[k] = '\0';
}

}  // namespace WebStore
