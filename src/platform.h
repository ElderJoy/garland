// Thin layer so the effect engine (fx/, pal/, scene/) also builds on the PC for tests.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#ifdef GARLAND_NATIVE
#define PROGMEM
#define PSTR(s) (s)
#define pgm_read_byte(p)  (*(const uint8_t*)(p))
#define pgm_read_dword(p) (*(const uint32_t*)(p))
#define pgm_read_ptr(p)   (*(void* const*)(p))
#define memcpy_P memcpy
#define strcmp_P strcmp
#define strncpy_P strncpy
#define strlen_P strlen
#define IRAM_ATTR
#else
#include <pgmspace.h>
#ifndef IRAM_ATTR
#define IRAM_ATTR ICACHE_RAM_ATTR
#endif
#endif
