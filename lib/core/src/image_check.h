#pragma once
#include <stdint.h>
// True only for a raw ESP8266 image: at least 8 bytes, first byte 0xE9, entry in IRAM.
// Anything else (gzip 1f 8b included) is false: recovery must not write it.
bool imageHeaderOk(const uint8_t* b, uint32_t n);
