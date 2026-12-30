/* net/ScpiDig.h - the DIGital commands that drive the logic port (app/docs/LOGIC-FIRMWARE-SPEC.md, section 6; board/DigIo.h). */
#pragma once

#include "net/Scpi.h"

namespace ScpiDig {

/** hdr without its '?', arg "" for none. false: not one of these. */
bool unit(Scpi::Session &s, const char *hdr, bool q, char *arg);
void pins(Scpi::Session &s, bool out, bool q, char *arg);   /* DIG:DIR, DIG:OUTP */
bool waited(Scpi::Session &s);                              /* Wait::Dig. true = go on */
void end(Scpi::Session &s);                                 /* the connection is gone or cleared */

}  // namespace ScpiDig
