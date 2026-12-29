/* Made by tools/recharge_table.py from the web app's tables, do not edit. For every 2 us: MID codes at 0 in LOW, and MID codes a LOW code x 4096.
 * Under the measured charge by 1.50 mA at most, never over it. */
#pragma once
#include <stdint.h>

namespace Recharge {
inline constexpr int16_t kTab[24][2] = {
    {4195, 2881}, {3665, 2774}, {3222, 2664}, {2839, 2558}, {2500, 2452}, {2146, 2359}, {1845, 2267}, {1556, 2174},
    {1245, 2093}, {972, 2011}, {706, 1934}, {419, 1861}, {193, 1788}, {-36, 1719}, {-240, 1648}, {-488, 1590},
    {-654, 1526}, {-841, 1462}, {-1089, 1415}, {-1209, 1355}, {-1400, 1301}, {-1609, 1258}, {-1746, 1208}, {-1886, 1157}};
}
