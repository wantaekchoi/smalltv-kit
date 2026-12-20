#pragma once
#include "render.h"

// Text in the 1bpp subset font based on DOSGothic (font_ui.h, tools/gen_font.py). UTF-8 in, one line, no wrapping.
// Glyph tables live in flash (PROGMEM) sorted by code point; lookup bisects. Each bit is drawn scale x scale.

struct GlyphU { uint16_t cp; uint8_t w; uint32_t off; };   // 1bpp at 16 px: w px wide, (w+7)/8 bytes per row, 16 rows
// h = drawn cell height, asc = baseline row, space = drawn space width (not the font's 8 per scale: kText32 has 6, so
// "12시간 비 없어요" is 236 px, inside the 240 px screen).
struct FontU { uint8_t h, asc; uint16_t n; const GlyphU* g; const uint8_t* bits; uint8_t scale, space; };
extern const FontU kText16, kText32;   // the same glyphs at 1x and 2x: Hangul 16/32 px wide, Latin and digits 8/16

static constexpr uint8_t kTextMaxChars = 64;     // code points read per string; the rest is ignored

// Sum of advance widths. A code point the font lacks (or bad UTF-8) is 0 wide.
int16_t textWidth(const FontU& f, const char* utf8);
// Cell top-left at (x, y). Only pixels inside area are written: set bits become fg, the rest keep what is in buf.
void drawText(const FontU& f, int16_t x, int16_t y, const char* utf8, uint16_t fg, Rect area, uint16_t* buf);
// The same, written only inside clip as well (a component's box).
void drawTextIn(const FontU& f, int16_t x, int16_t y, const char* utf8, uint16_t fg, Rect clip, Rect area, uint16_t* buf);
