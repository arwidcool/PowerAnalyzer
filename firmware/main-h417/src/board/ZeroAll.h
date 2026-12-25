/*
 * board/ZeroAll.h - Zero with the output on: one press, and the current that flows now reads 0 in LOW, MID and HIGH
 * (owner 12-25). Each range is measured in turn, the coarse ones first; one the current does not fit is left out and takes the
 * value of the finest range measured. Under a second and a half. Cal::refSet holds the current, Cal::ownSet what MID and
 * HIGH read beside it.
 */
#pragma once

#include <stdint.h>

namespace ZeroAll {

const char *start();   /* nullptr = runs, else why not */
void        cancel();  /* the output goes off */
bool        busy();
void        see(uint8_t r, int32_t na);   /* CapModel: a 1 ms reading in range r, as shown without a zero */
void        task();

/* What the three means give. ok: which were measured. false: none. own[0] stays 0.
 * span: highest less lowest 10 ms mean, nA */
bool result(const bool (&ok)[3], const int32_t (&na)[3], const int32_t (&span)[3], int32_t &ref, int32_t (&own)[3]);

}  // namespace ZeroAll
