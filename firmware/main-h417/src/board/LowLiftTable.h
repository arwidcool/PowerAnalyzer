/* LowLiftTable.h - made by simulations/low-gate-smooth-2026-12-27/scripts/table.py. DAC codes on top of the set voltage, one value
 * every 25 us, the first CFG_LIFT_LEAD_US before the pins: kLift for 1024 uA through the 200 R, a row for each output voltage
 * (1, 4, 8, 12, 15 V), plus kLiftFixed whatever the current: the gate charge of the 200 R bypass. */
#pragma once

#include <stdint.h>

#include "board_config.h"
#include "pa_cold.h"

constexpr uint32_t kLiftN = 40u, kLiftRows = 5u;
constexpr uint32_t kLiftPeak = 4275u, kLiftFixedPeak = 68u;   /* the largest of each */
/* All four in fast memory: interrupts read them, and a read of the flash while a page is filled stops the core (26.1002, 26.1459) */
/* VSET codes of those voltages, and 65536 x 256 / the distance to the next */
constexpr uint16_t              kLiftAt[kLiftRows]       = {4413u, 16982u, 33740u, 50499u, 63068u};
constexpr uint32_t              kLiftInv[kLiftRows - 1u] = {1335u, 1001u, 1001u, 1335u};
constexpr int16_t               kLiftFixed[kLiftN]       = {27, 57, 68, 54, 32, 8, -17, -43, -66, -84, -97, -102, -100, -91, -77, -57, -36, -13, 7, 23, 35, 43, 46, 46, 44, 40, 36, 32, 28, 21, 14, 9, 4, 2, 1, 0, 0, 0, 0, 0};
constexpr int16_t               kLift[kLiftRows][kLiftN] = {
    {519, 1349, 2292, 3177, 3849, 4160, 4158, 3899, 3435, 2821, 2103, 1329, 537, -234, -948, -1569, -2058, -2386, -2539, -2530, -2401, -2208, -2000, -1801, -1624, -1466, -1320, -1172, -1007, -808, -586, -365, -185, -74, -27, -13, -9, -6, -4, -2},
    {530, 1331, 2188, 2968, 3627, 3979, 4047, 3863, 3467, 2905, 2221, 1460, 663, -129, -874, -1532, -2060, -2425, -2612, -2631, -2514, -2310, -2071, -1835, -1619, -1427, -1253, -1085, -910, -713, -505, -305, -148, -56, -18, -8, -5, -3, -2, -1},
    {503, 1369, 2403, 3359, 4036, 4275, 4156, 3756, 3150, 2408, 1595, 765, -33, -760, -1381, -1866, -2193, -2353, -2357, -2235, -2031, -1793, -1567, -1377, -1227, -1108, -1008, -911, -800, -660, -494, -320, -170, -73, -29, -14, -9, -6, -4, -2},
    {533, 1324, 2138, 2832, 3404, 3651, 3620, 3361, 2922, 2352, 1695, 993, 283, -401, -1025, -1555, -1959, -2218, -2325, -2300, -2169, -1967, -1727, -1478, -1243, -1033, -854, -702, -567, -434, -305, -186, -93, -37, -13, -5, -3, -1, 0, 0},
    {523, 1290, 2007, 2571, 3098, 3269, 3143, 2784, 2258, 1628, 950, 273, -360, -913, -1359, -1673, -1843, -1871, -1776, -1590, -1353, -1106, -883, -705, -578, -501, -463, -446, -427, -384, -314, -223, -132, -64, -28, -14, -8, -5, -3, -2},
};
