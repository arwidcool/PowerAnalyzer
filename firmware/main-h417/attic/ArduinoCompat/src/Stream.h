#pragma once
/*
 * Minimal reimplementation of Arduino's Stream class (Print + the
 * available()/read()/peek() input side), used as the base for
 * HardwareSerial and TwoWire so code written against a real Arduino
 * Stream/Serial/Wire object compiles unchanged.
 *
 * NOT implemented (documented gap): find()/findUntil(), readString()/
 * readStringUntil() (would require Arduino's String class, which this
 * project does not provide), parseFloat(). parseInt() covers the common
 * "read a decimal number off the wire" case.
 */

#include "Print.h"

class Stream : public Print {
public:
    virtual int available() = 0;
    virtual int read() = 0;
    virtual int peek() = 0;

    void setTimeout(unsigned long timeoutMs) { timeoutMs_ = timeoutMs; }
    unsigned long getTimeout() const { return timeoutMs_; }

    size_t readBytes(char *buffer, size_t length);
    size_t readBytes(uint8_t *buffer, size_t length) {
        return readBytes(reinterpret_cast<char *>(buffer), length);
    }
    size_t readBytesUntil(char terminator, char *buffer, size_t length);

    long parseInt();

protected:
    unsigned long timeoutMs_ = 1000;

private:
    int timedRead();
};
