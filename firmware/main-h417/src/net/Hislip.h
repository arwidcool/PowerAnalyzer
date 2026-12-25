/*
 * net/Hislip.h - HiSLIP 1.0 server (IVI-6.1): VISA resource TCPIP::<ip>::hislip0::INSTR.
 * Two sessions, each a synchronous and an asynchronous connection. Synchronized mode. Locks (exclusive and shared),
 * device clear, serial poll, service request, trigger. PORTABLE.
 */
#pragma once

#include <stdint.h>

#include "net/Net.h"
#include "net/Scpi.h"

namespace Hislip {

constexpr uint8_t kSessions = 2u;

void begin(Net::Slot first, uint32_t (*ms)());   /* uses 2 x kSessions slots from this one on */
void task();
bool locked();                 /* a HiSLIP client holds an exclusive lock: other ports wait */
uint8_t lockOf(const Scpi::Session &s);   /* 0 no lock, 1 this session has it, 2 another */
uint8_t clients();

}  // namespace Hislip
