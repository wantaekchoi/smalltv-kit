#pragma once
#include <stdint.h>
#include "render.h"
// ST7789VW 240x240 on HSPI, write-only (no MISO). Pins: board::Display (boards/<name>/board.h, H1);
// backlight active-low. Not on the locked boot path: call only from normalSetup, after the recovery decision.

// MODE3, RESX pulse, init (datasheet order), glass cleared to black, then backlight on at 1 kHz.
void displayBegin(uint32_t spiHz);
// r inside 240x240; px is r.w*r.h RGB565 pixels, row-major, host byte order (swapped on the way out).
void displayBacklight(uint8_t level);   // 0..255 duty, 255 brightest (active-low inverted inside)
void displayPush(const Rect& r, const uint16_t* px);
void displaySetSpiHz(uint32_t spiHz);   // the next transfer runs at this clock
uint32_t displaySpiHz();
