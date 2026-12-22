#pragma once
// The Arduino names the device files use, on a host: just enough to compile one src/ or features/*/feature.cpp file into a
// test (#include "../../src/net/screen_api.cpp") and drive its real handlers. A fake keeps only the behaviour a test needs,
// taken from the core named next to it.
#include <stdio.h>
#include <string.h>
#ifndef PROGMEM
#define PROGMEM
#endif
#define PGM_P const char*
#define PSTR(s) (s)
#define F(s) (s)
#define strcpy_P strcpy
#define strcmp_P strcmp
#define memcpy_P memcpy
#define snprintf_P snprintf
