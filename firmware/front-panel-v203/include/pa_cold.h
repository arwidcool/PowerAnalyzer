/* pa_cold.h - marks cold code and cold const data, as in main-h417.
 *
 * The V203 runs everything from flash (no code RAM split), so these only group code for the size report.
 * Kept so the shared system/ files build unchanged.
 */
#pragma once
#if defined(__GNUC__)
#define PA_COLD      __attribute__((noinline, cold))
#define PA_COLD_DATA
#define PA_HOT       __attribute__((hot))
#else
#define PA_COLD
#define PA_COLD_DATA
#define PA_HOT
#endif
