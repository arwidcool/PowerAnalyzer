#include "Stream.h"

#include <debug.h> // Delay_Us

// There is no free-running millis() counter available on this SDK (see
// ArduinoCompat/README.md) - Delay_Ms/Delay_Us are one-shot, self-resetting
// SysTick waits, not a running clock. Timeouts here are therefore polled in
// small increments rather than measured against a wall clock; the interval
// is 100us so a 1000ms default timeout takes at most ~10000 polls, plenty
// fine-grained for line-oriented protocols and short enough not to matter
// for a "give up waiting" timeout.
static constexpr uint32_t kPollIntervalUs = 100;

int Stream::timedRead() {
    unsigned long elapsedUs = 0;
    const unsigned long timeoutUs = timeoutMs_ * 1000UL;
    while (true) {
        int c = read();
        if (c >= 0) return c;
        if (elapsedUs >= timeoutUs) return -1;
        Delay_Us(kPollIntervalUs);
        elapsedUs += kPollIntervalUs;
    }
}

size_t Stream::readBytes(char *buffer, size_t length) {
    size_t count = 0;
    while (count < length) {
        int c = timedRead();
        if (c < 0) break;
        buffer[count++] = static_cast<char>(c);
    }
    return count;
}

size_t Stream::readBytesUntil(char terminator, char *buffer, size_t length) {
    size_t count = 0;
    while (count < length) {
        int c = timedRead();
        if (c < 0 || c == terminator) break;
        buffer[count++] = static_cast<char>(c);
    }
    return count;
}

long Stream::parseInt() {
    bool isNegative = false;
    long value = 0;
    int c;

    // Skip anything that isn't a digit or a leading '-'.
    do {
        c = timedRead();
        if (c < 0) return 0;
    } while (c != '-' && (c < '0' || c > '9'));

    if (c == '-') {
        isNegative = true;
        c = timedRead();
    }

    while (c >= '0' && c <= '9') {
        value = value * 10 + (c - '0');
        c = timedRead();
    }

    return isNegative ? -value : value;
}
