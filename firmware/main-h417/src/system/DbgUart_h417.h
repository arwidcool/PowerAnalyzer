/*
 * DbgUart_h417.h - the debug console on USART7 (PB6 TX, PB5 RX, [H1] pins 5 and 7), on DMA. Never blocks.
 *
 * TX: write() copies into a ring and returns. DMA1 sends it; its transfer-complete interrupt starts the next
 *     piece. A full ring drops the bytes and counts them: the console never makes the firmware wait.
 * RX: DMA1 fills a ring in circular mode; read() takes from it.
 * Settle: after begin(), TX is held for settle_ms so the debugger's reset burst is over before the first byte.
 *     poll() (called every loop pass) releases it.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace DbgUart {

void     begin(uint32_t baud, uint32_t settle_ms);
void     end();
size_t   write(const char *s, size_t n);   /* bytes queued; the rest dropped and counted */
void     poll();                            /* releases the settle hold; cheap */
bool     txIdle();                          /* ring empty and DMA done */
int      available();
int      read();
uint32_t dropped();
uint32_t sent();
size_t   room();                            /* free bytes in the TX ring (S12 'log' streams by it) */

/* Raw frames (F24 shot): the port for one binary frame, text held back meanwhile so nothing lands inside it.
 * claim() succeeds only with the ring empty and no DMA running; while claimed, write() still queues text in the
 * ring (full = dropped and counted) and it goes out after release(). rawSend() starts DMA straight from the
 * caller's buffer (kept untouched until rawIdle()); false = previous piece still going, or not claimed. */
bool     claim();
bool     rawSend(const uint8_t *p, uint32_t n);   /* n <= 65535 */
bool     rawIdle();
void     release();

}  // namespace DbgUart
