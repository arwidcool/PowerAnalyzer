/*
 * board_faults.cpp - the table board_faults.h's enum points at. Same shape as the Water Meter boards.
 */
#include "board_faults.h"

namespace {

struct Info {
    const char *name;
    Fault::Sev  sev;
};

/* Index 0 = code 32. Order matches the enum. */
const Info kTable[] = {
    { "v5f_lost", Fault::Error }, /* 32 */
    { "ovp_trip", Fault::Error }, /* 33 */
    { "selftest", Fault::Error }, /* 34 */
    { "ilim_trip", Fault::Error }, /* 35 */
    { "supply_drop", Fault::Error }, /* 36 */
    { "v3f_lost", Fault::Warn }, /* 37 */
    { "fonts", Fault::Warn }, /* 38 */
    { "spi2_stall", Fault::Error }, /* 39 */
    { "discharge_timeout", Fault::Error }, /* 40 */
    { "acq", Fault::Warn }, /* 41 */
};
const uint8_t kTableCount = (uint8_t)(sizeof(kTable) / sizeof(kTable[0]));

/* S16: codes 48-49, apart from kTable so other code blocks can land in between */
const Info kS16[] = {
    { "usb", Fault::Warn },      /* 48 */
    { "usb_link", Fault::Warn }, /* 49 */
};

const Info *lookup(uint8_t code)
{
    if (code < 32u) {
        return nullptr;
    }
    if (code >= 48u && code <= 49u) {   /* S16 */
        return &kS16[code - 48u];
    }
    const uint8_t idx = (uint8_t)(code - 32u);
    return (idx < kTableCount) ? &kTable[idx] : nullptr;
}

}  // namespace

extern "C" const char *faultRuntimeName(uint8_t code)
{
    const Info *i = lookup(code);
    return i ? i->name : "runtime";
}

Fault::Sev faultRuntimeSeverity(uint8_t code)
{
    const Info *i = lookup(code);
    return i ? i->sev : Fault::Error;
}
