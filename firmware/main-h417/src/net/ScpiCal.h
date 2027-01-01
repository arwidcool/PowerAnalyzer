/* net/ScpiCal.h - CALibration:GUIDe:..., the guided calibration with any meter (board/CalGuide.h). */
#pragma once

#include "net/Scpi.h"

namespace ScpiCal {

/** hdr without its '?', arg "" for none. false: not one of these. */
bool unit(Scpi::Session &s, const char *hdr, bool q, char *arg);

}  // namespace ScpiCal

/* of net/Scpi.cpp */
namespace ScpiUse {

int16_t number(const char *s, char unit, uint32_t &out, int32_t exp);
char   *item(char *&p);
uint8_t choice(const char *a, const char *list);
void    choiceName(char *d, uint8_t k, const char *list);
char   *dec(char *b, size_t n, bool neg, uint32_t mag, uint8_t digits);
void    more(Scpi::Session &s, uint16_t from, const char *t);

}  // namespace ScpiUse
