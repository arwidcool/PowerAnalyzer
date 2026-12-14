#pragma once
/*
 * Minimal reimplementation of Arduino's Print class, for the CH32H417
 * Arduino-compatible HardwareSerial/Wire libraries. Method names, overload
 * set, and semantics deliberately match Arduino core's Print.h so libraries
 * written against a real Arduino's Serial/Wire object compile and behave
 * the same way here.
 *
 * NOT implemented (documented gap, not an oversight): print(const String&),
 * print(const Printable&) - this project has no Arduino String/Printable
 * class. Libraries that print String objects need those types provided
 * separately; everything that prints a plain C string, number, or char
 * works as-is.
 */

#include <cstddef>
#include <cstdint>

#define DEC 10
#define HEX 16
#define OCT 8
#define BIN 2

class Print {
public:
    virtual ~Print() = default;

    // The only method a subclass must implement.
    virtual size_t write(uint8_t b) = 0;
    virtual size_t write(const uint8_t *buffer, size_t size);
    size_t write(const char *str);
    size_t write(const char *buffer, size_t size);

    size_t print(const char str[]);
    size_t print(char c);
    size_t print(unsigned char b, int base = DEC);
    size_t print(int n, int base = DEC);
    size_t print(unsigned int n, int base = DEC);
    size_t print(long n, int base = DEC);
    size_t print(unsigned long n, int base = DEC);
    size_t print(double n, int digits = 2);

    size_t println(const char str[]);
    size_t println(char c);
    size_t println(unsigned char b, int base = DEC);
    size_t println(int n, int base = DEC);
    size_t println(unsigned int n, int base = DEC);
    size_t println(long n, int base = DEC);
    size_t println(unsigned long n, int base = DEC);
    size_t println(double n, int digits = 2);
    size_t println(void);

    // Arduino's Print.flush() is a no-op default on most cores; subclasses
    // (HardwareSerial) override it to actually drain the TX path.
    virtual void flush() {}

private:
    size_t printNumber(unsigned long n, uint8_t base, bool isNegative);
    size_t printFloat(double n, uint8_t digits);
};
