/*
 * net/Services.h - what the unit offers on the network, on top of net/Net. PORTABLE.
 *
 *   4880 HiSLIP         2 VISA sessions   TCPIP::<ip>::hislip0::INSTR
 *   5025 SCPI socket    3 connections     TCPIP::<ip>::5025::SOCKET
 *   5026 sample stream  1 connection      the USB stream frame: header, codes, flags, with a 64 B header
 *   5024 console        1 connection      the USB command channel: lines in, everything the console prints out
 * Never slows the acquisition: a PC that does not keep up makes the stream skip ahead, and the header says how much.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "net/Net.h"

namespace Services {

/* Where the samples come from: board/Acq on the unit, a generator in the network test. */
struct View {
    uint32_t run, from, done, dma, drops;
    uint8_t  range, lag;
    bool     on;
};
struct Source {
    void (*view)(View &v);
    const uint16_t *codes;     /* CFG_ACQ_RING entries, index = frame number */
    const uint8_t  *flags;
    uint32_t (*ms)();
    uint32_t (*us)();
    void (*console)(char *line);
};

struct Stats {
    uint32_t frames, samples, lost, textDropped;
};

void begin(const Source &src);              /* binds the ports: call once, before Net::link(true) */
void task();
void text(const char *s, size_t n);         /* everything the console prints */
const Stats &stats();
uint8_t scpiClients();
bool    streaming();

extern const Net::Service kServices[];      /* for mDNS */
extern const uint8_t      kServiceCount;

}  // namespace Services
