/*
 * net/CardOps.h - the card commands of SCPI, MMEM:CAT? and MMEM:DEL: one at a time through net/WebStore, never waited on.
 * PORTABLE. A session starts one, asks done() on each pass, reads the answer and calls end(). A session that goes away
 * in the middle does not keep the card: the operation ends by itself and the store is given back.
 */
#pragma once

#include <stdint.h>

#include "net/WebStore.h"

namespace CardOps {

struct Got {
    WebStore::Res  res;     /* Cancelled: the card was in use too long */
    const char    *why;     /* who had it, or nullptr */
    const uint8_t *buf;     /* List: 32 B directory entries, valid until end() */
    uint32_t       bytes;
};

bool list(const void *who, uint32_t from);              /* files of the root from this one on; false = another one runs */
bool remove(const void *who, const char name83[11]);
bool done(const void *who, Got &g);                     /* false = still running */
void end(const void *who);                              /* also when it still runs: nobody waits for it any more */
bool unitFile(const char name83[11]);                   /* the app, the fonts, the panel's firmware: not to be deleted */
bool active();
void run(uint32_t nowMs);                               /* on each pass while active() */

}  // namespace CardOps
