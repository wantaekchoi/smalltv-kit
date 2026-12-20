#pragma once
#include <stdint.h>
#include "render.h"
// 1bpp bitmap in flash (PROGMEM; row-major, MSB first, (w+7)/8 bytes per row; the setup screen from
// tools/wifi_qr.py) drawn at the screen's top-left into buf (area.w*area.h RGB565): set bits black,
// everything else (also outside w x h) white.
void qrRender(const uint8_t* bits, int16_t w, int16_t h, Rect area, uint16_t* buf);
