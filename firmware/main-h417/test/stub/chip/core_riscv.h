/* PC stand-in for the SDK's core_riscv.h: what ch32h417.h needs. The registers keep their addresses, test/port_test.cpp puts memory there. */
#pragma once
#include <stdint.h>
#define __I  volatile const
#define __O  volatile
#define __IO volatile
#define RV_STATIC_INLINE static inline
typedef int32_t s32;
typedef enum { DISABLE = 0, ENABLE = !DISABLE } FunctionalState;
typedef enum { RESET = 0, SET = !RESET } FlagStatus, ITStatus;
typedef enum { NoREADY = 0, READY = !NoREADY } ErrorStatus;
inline void NVIC_EnableIRQ(int) {}
