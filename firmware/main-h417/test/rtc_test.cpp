// rtc_test.cpp - host test: the clock runs on for as long as the unit is on (board/RtcRun.h). The panel tells the time once,
// millis() starts again at 0 every 49.7 days. Asked ten times a second as the panel screens do. Build: test/host_tests.bat.
#include <stdint.h>
#include <stdio.h>

#include "board/RtcRun.h"

int main()
{
    int bad = 0;
    static const uint32_t kStart[] = {0u, 12345u, 0xFFFFFF00u};
    for (const uint32_t startMs : kStart) {
        RtcRun         c = {1767225600u, startMs};
        const uint64_t end = 120ull * 86400u * 1000u;   /* 120 days */
        for (uint64_t t = 0; t < end; t += 97u) {
            const uint32_t want = (uint32_t)(1767225600u + t / 1000u), is = c.at((uint32_t)(startMs + t));
            if (is != want) {
                printf("  FAIL after %.1f days: the clock is %ld s off\n", (double)t / 86400000.0, (long)(int32_t)(is - want));
                bad++;
                break;
            }
        }
    }
    printf(bad ? "RTC TEST FAIL\n" : "RTC TEST PASS\n");
    return bad ? 1 : 0;
}
