/*
 * DbgUart_v203.h - the debug console on UART4 remapped (PA5 TX, PB5 RX, [H3] pins 5 and 7), on DMA. Never blocks.
 * Same contract as main-h417's DbgUart_h417.h.
 *
 * TX: write() copies into a ring and returns. DMA1 ch1 sends it; its transfer-complete interrupt starts the next piece.
 *     A full ring drops the bytes and counts them: the console never makes the firmware wait.
 * RX: DMA1 ch8 fills a ring in circular mode; read() takes from it.
 * Settle: after begin(), TX is held for settle_ms so the debugger's reset burst is over before the first byte.
 * Clock: the baud divider follows PCLK1; board/Clock calls rebaud() when it switches SYSCLK (TX idle).
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace DbgUart {

void     begin(uint32_t baud, uint32_t settle_ms);
void     end();
size_t   write(const char *s, size_t n);   /* bytes queued; the rest dropped and counted */
void     poll();                            /* releases the settle hold; cheap */
bool     txIdle();                          /* ring empty, DMA done, last stop bit out */
int      available();
bool   mayRest();   /* nothing going out or coming in; the next byte wakes the core */
int      read();
uint32_t dropped();
uint32_t sent();
/** New PCLK1: rewrites the divider. Call only with txIdle() true. */
void     pauseTx();                         /* clock switch: stop new DMA bytes */
bool     txPaused();                        /* bytes already in the USART are out */
void     rebaud(uint32_t pclk1_hz);         /* new divider, DMA resumes */
uint32_t baud();

}  // namespace DbgUart
