/*
 * board_faults.cpp - the table board_faults.h's enum points at. Same shape as the Water Meter boards.
 */
#include "board_faults.h"
#include "pa_cold.h"

namespace {

struct Info {
    const char *name;
    Fault::Sev  sev;
};

/* Index 0 = code 32. Order matches the enum. */
PA_COLD_DATA const Info kTable[] = {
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
    { "cal", Fault::Warn }, /* 44 */
    { "settings", Fault::Warn }, /* 45 */
    { "pd_refused", Fault::Warn }, /* 46 */
    { "pd_lost", Fault::Error }, /* 47 */
    { "usb", Fault::Warn }, /* 48 */
    { "usb_link", Fault::Warn }, /* 49 */
    { "panel", Fault::Warn }, /* 50 */
    { "trig", Fault::Warn }, /* 51 */
    { "hse_lost", Fault::Error }, /* 52 */
    { "ethernet", Fault::Warn }, /* 53 */
    { "charge_pump", Fault::Error }, /* 54 */
    { "panel_update", Fault::Warn }, /* 55 */
    { "Disturbed. Restart the unit.", Fault::Error }, /* 56: SCPI, console and boot report show this text */
    { "logic", Fault::Warn }, /* 57 */
    { "Off at the limit.", Fault::Error }, /* 58: "At the limit" set to Turn off */
    { "Watchdog. Output off.", Fault::Error }, /* 59: shown as 56 */
};
const uint8_t kTableCount = (uint8_t)(sizeof(kTable) / sizeof(kTable[0]));
static_assert(sizeof(kTable) / sizeof(kTable[0]) == 60u - 32u, "one row per code 32-59, index = code - 32");

const Info *lookup(uint8_t code)
{
    if (code < 32u) {
        return nullptr;
    }
    const uint8_t idx = (uint8_t)(code - 32u);
    return (idx < kTableCount) ? &kTable[idx] : nullptr;
}

}  // namespace

extern "C" PA_COLD const char *faultRuntimeName(uint8_t code)
{
    const Info *i = lookup(code);
    return i ? i->name : "runtime";
}

PA_COLD Fault::Sev faultRuntimeSeverity(uint8_t code)
{
    const Info *i = lookup(code);
    return i ? i->sev : Fault::Error;
}
