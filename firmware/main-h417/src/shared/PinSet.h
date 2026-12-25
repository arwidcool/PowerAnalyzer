/*
 * PinSet.h - mode and alternate function of one pin, straight to the registers (RM chapter 9). The register values are
 * the SDK's GPIO_Init() and GPIO_PinAFConfig() for one pin: test/pinset_test.cpp compares every pin, mode and speed.
 */
#pragma once
#include <stdint.h>

namespace PinSet {

template <typename Reg> inline void field(Reg &r, uint32_t shift, uint32_t mask, uint32_t v)
{
    r = (r & ~(mask << shift)) | (v << shift);
}

/* mode: the SDK's GPIOMode_TypeDef. Bit 4 = output, low nibble = CNF and MODE. */
template <typename Port> inline void mode(Port &p, uint32_t bit, uint32_t mode, uint32_t speed)
{
    uint32_t cfg = mode & 0x0Fu;
    if (mode & 0x10u) {
        cfg |= 1u;
        field(p.SPEED, bit * 2u, 3u, speed);
    }
    if (mode == 0x28u) {          /* GPIO_Mode_IPD */
        p.BCR = 1u << bit;
    } else if (mode == 0x48u) {   /* GPIO_Mode_IPU */
        p.BSHR = 1u << bit;
    }
    field(bit < 8u ? p.CFGLR : p.CFGHR, (bit & 7u) * 4u, 15u, cfg);
}

/* GPIOx_AFLR and GPIOx_AFHR lie in pairs from GPIOA_AFLR on (RM 9.3, 0x40010004). */
template <typename Af> inline void alternate(Af &a, uint32_t port, uint32_t bit, uint32_t af)
{
    field((&a.GPIOA_AFLR)[port * 2u + (bit >> 3)], (bit & 7u) * 4u, 15u, af);
}

}  // namespace PinSet
