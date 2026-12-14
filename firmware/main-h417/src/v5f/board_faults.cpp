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
    { "sense", Fault::Warn }, /* 42 */
    { "rails", Fault::Warn }, /* 43 */
    /* S15-PD: rows 44-45 placeholders until S14 merges */
    { "runtime", Fault::Error }, /* 44 */
    { "runtime", Fault::Error }, /* 45 */
    { "pd_refused", Fault::Warn }, /* 46 */
    { "pd_lost", Fault::Error }, /* 47 */
    /* S15-PD end */
};
const uint8_t kTableCount = (uint8_t)(sizeof(kTable) / sizeof(kTable[0]));

/* S17/S18: codes 50-51, a table of their own (codes 42-49 belong to other tasks). */
const Info kPanelLogic[] = {
    { "panel", Fault::Warn }, /* 50 */
    { "trig", Fault::Warn }, /* 51 */
};

const Info *lookup(uint8_t code)
{
    if (code == 50u || code == 51u) {
        return &kPanelLogic[code - 50u];
    }
    if (code < 32u) {
        return nullptr;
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
