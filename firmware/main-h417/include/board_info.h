/*
 * board_info.h - names and versions. What the boot banner and the `ver` command print.
 */
#pragma once

#include "board_pins.h"   /* BOARD_MCU */

#define BOARD_PRODUCT      "PowerAnalyzer SMU"
#define BOARD_HW_NAME      "Main board"
#define BOARD_HW_REV       "V1.0"
#define BOARD_SHORT_NAME   "H417"

/* Bump the minor on every milestone that lands. M1 (boot, VIO18, console, V5F wake) = 0.1.0. */
#define FW_VERSION_MAJOR   0
#define FW_VERSION_MINOR   1
#ifndef FW_VERSION_PATCH
#define FW_VERSION_PATCH   44
#endif
#define FW_STR_(x)         #x
#define FW_STR(x)          FW_STR_(x)
#define FW_VERSION_STR     FW_STR(FW_VERSION_MAJOR) "." FW_STR(FW_VERSION_MINOR) "." FW_STR(FW_VERSION_PATCH)

#ifndef GIT_HASH
#define GIT_HASH           "nogit"
#endif

#define FW_BUILD_STR       FW_VERSION_STR "+" GIT_HASH
#define FW_BUILT_STR       __DATE__ " " __TIME__
