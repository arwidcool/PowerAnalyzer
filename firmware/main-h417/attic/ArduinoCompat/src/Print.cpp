#include "Print.h"

#include <cstring>

size_t Print::write(const uint8_t *buffer, size_t size) {
    size_t n = 0;
    while (size--) {
        n += write(*buffer++);
    }
    return n;
}

size_t Print::write(const char *str) {
    if (str == nullptr) return 0;
    return write(reinterpret_cast<const uint8_t *>(str), strlen(str));
}

size_t Print::write(const char *buffer, size_t size) {
    return write(reinterpret_cast<const uint8_t *>(buffer), size);
}

size_t Print::print(const char str[]) { return write(str); }

size_t Print::print(char c) { return write(static_cast<uint8_t>(c)); }

size_t Print::print(unsigned char b, int base) { return printNumber(b, base, false); }

size_t Print::print(int n, int base) {
    if (base == 10 && n < 0) {
        return printNumber(static_cast<unsigned long>(-static_cast<long>(n)), 10, true);
    }
    return printNumber(static_cast<unsigned int>(n), base, false);
}

size_t Print::print(unsigned int n, int base) { return printNumber(n, base, false); }

size_t Print::print(long n, int base) {
    if (base == 10 && n < 0) {
        return printNumber(static_cast<unsigned long>(-n), 10, true);
    }
    return printNumber(static_cast<unsigned long>(n), base, false);
}

size_t Print::print(unsigned long n, int base) { return printNumber(n, base, false); }

size_t Print::print(double n, int digits) { return printFloat(n, digits); }

size_t Print::println(const char str[]) {
    size_t n = print(str);
    n += println();
    return n;
}

size_t Print::println(char c) {
    size_t n = print(c);
    n += println();
    return n;
}

size_t Print::println(unsigned char b, int base) {
    size_t n = print(b, base);
    n += println();
    return n;
}

size_t Print::println(int num, int base) {
    size_t n = print(num, base);
    n += println();
    return n;
}

size_t Print::println(unsigned int num, int base) {
    size_t n = print(num, base);
    n += println();
    return n;
}

size_t Print::println(long num, int base) {
    size_t n = print(num, base);
    n += println();
    return n;
}

size_t Print::println(unsigned long num, int base) {
    size_t n = print(num, base);
    n += println();
    return n;
}

size_t Print::println(double num, int digits) {
    size_t n = print(num, digits);
    n += println();
    return n;
}

size_t Print::println(void) {
    return write("\r\n");
}

size_t Print::printNumber(unsigned long n, uint8_t base, bool isNegative) {
    // Big enough for a 32-bit value in base 2 plus sign and NUL.
    char buf[8 * sizeof(long) + 1];
    char *str = &buf[sizeof(buf) - 1];
    *str = '\0';

    if (base < 2) base = 10;

    do {
        char c = static_cast<char>(n % base);
        n /= base;
        *--str = (c < 10) ? (c + '0') : (c - 10 + 'A');
    } while (n);

    if (isNegative) {
        *--str = '-';
    }

    return write(str);
}

size_t Print::printFloat(double number, uint8_t digits) {
    size_t n = 0;

    if (number < 0.0) {
        n += print('-');
        number = -number;
    }

    // Round to the requested number of digits.
    double rounding = 0.5;
    for (uint8_t i = 0; i < digits; ++i) rounding /= 10.0;
    number += rounding;

    unsigned long intPart = static_cast<unsigned long>(number);
    double remainder = number - static_cast<double>(intPart);
    n += print(intPart);

    if (digits > 0) {
        n += print('.');
    }
    while (digits-- > 0) {
        remainder *= 10.0;
        unsigned int digit = static_cast<unsigned int>(remainder);
        n += print(digit);
        remainder -= digit;
    }

    return n;
}
