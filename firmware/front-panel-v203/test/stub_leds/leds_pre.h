/* leds_pre.h - forced include for test/leds_test.cpp and the real board files it links: MSVC has no __attribute__. */
#pragma once
#define __attribute__(x)
#define _ALLOW_KEYWORD_MACROS
