#pragma once
/* Shared basic types, so the portable code also builds on a PC for tests. */
#ifdef __SWITCH__
#include <switch.h>
#else
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef int64_t s64;
#endif
#include <stdbool.h>
#include <stddef.h>

#define APP_NAME    "Savequill"
#define APP_VERSION "1.1.2"
#define APP_CREDIT  "Made by Modforge."
