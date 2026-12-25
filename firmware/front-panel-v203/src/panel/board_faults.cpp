/* board_faults.cpp - names of the runtime faults (include/board_faults.h). */
#include "board_faults.h"

#include "pa_cold.h"
#include "system/Fault.h"

extern "C" PA_COLD const char *faultRuntimeName(uint8_t code)
{
    switch (code) {
        case FAULT_HSE_LOST: return "hse_lost";
        default: return "runtime";
    }
}
