/*
 * board/RangeTrip.h - F20: MCU_OVERWRITE_MOS (PA11) on TIM1 CH4. The timer drives the pin from boot on.
 *
 * force(): the pin high or low (OC4M forced modes).
 * arm():   the pin follows a compare of the newest current sample against a limit, with no code in between:
 *   DMA2 ch5 (request TIM12 CH1, one per current sample, set up by Acq) copies the sample into TIM1 CH4CVR.
 *   TIM1 counts down from the limit and TIM3 reloads it every CFG_TRIP_RELOAD_CNT clocks: the output only changes on a
 *   counter clock. PWM mode 2: high while counter >= compare, so a sample over the limit
 *   takes the pin low and the comparators have the range.
 * The falling pin is its own interrupt (EXTI line 11, Ads1115's EXTI15_8 handler): it tells Acq and RangeCmp. The next
 * sample, 2 us later, can raise the pin again before the interrupt runs: the fall counts all the same.
 * begin() tests the compare on the pin with the charge pump off, when the range FETs cannot switch. ok() false: no
 * hold is ever taken.
 */
#pragma once

#include <stdint.h>

namespace RangeTrip {

void begin();                  /* pin low, then the compare test */
bool ok();                     /* the compare test passed */
void force(bool high);         /* ISR-safe: one register write; ends a compare */
bool forcedOrHigh();           /* pin level */
void edgeOff();                /* a fall from before now is no trip: after force(true), interrupts off */
void arm();                    /* compare mode, blanked: the pin stays high. Only from force(true) */
void limit(uint16_t code);     /* ISR-safe: trip over this code. 0xFFFF = blanked */
void clearSample();            /* compare register 0: under any limit */
void           sample(uint16_t code);   /* one sample by hand */
volatile void *sampleReg();    /* the DMA's destination */
bool onTimer();                /* the pin is on the timer (verify) */

}  // namespace RangeTrip
