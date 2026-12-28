/* key_fw.h - key_scan.h on the model chip of key_lines.h, wired as board/Matrix.cpp does it. */
#pragma once
#include "key_lines.h"
#include "key_scan.h"

template <typename H>
struct Pins {
    H   &h;
    void rest() { for (int r = 0; r < R; r++) h.rowPull(r); }
    void letGo() { for (int r = 0; r < R; r++) h.rowOff(r); }
    void drive(uint8_t r) { h.rowOn(r); }
    void pull(bool on) { h.pull(on); }
    uint8_t  low() { return h.low(); }
    uint32_t edge() { return h.edge(); }
    void edges(bool open) { h.open = open; if (open) h.l.flags = 0u; }
    void group(uint8_t n, bool) { h.group(n); }
};

struct Fw {
    alignas(8) unsigned char mem[sizeof(KeyScan<int>) + 64];
    struct Any { template <typename H> static auto &of(void *p) { return *reinterpret_cast<KeyScan<Pins<H>> *>(p); } };
    template <typename H> auto &scan(H &) { return Any::of<H>(mem); }
    template <typename H> auto pusher(H &h) { return [&h](uint8_t r, uint8_t c, uint8_t kind) { h.push(r, c, kind); }; }
    template <typename H> void begin(H &h) { Pins<H>{h}.rest(); scan(h).next = 1u; }
    template <typename H> void tick(H &h) { Pins<H> p{h}; scan(h).tick(p, h.ms(), pusher(h)); }
    template <typename H> void edge(H &h) { Pins<H> p{h}; scan(h).edge(p); }
    template <typename H> void done(H &h) { Pins<H> p{h}; scan(h).done(p, h.ms(), pusher(h), [](uint8_t, uint8_t) {}); }
};
