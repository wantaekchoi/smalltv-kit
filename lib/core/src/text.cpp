#include "text.h"
#include "font_ui.h"

namespace {

constexpr uint16_t kBad = 0xFFFF;   // not a code point any table holds

// Decodes one UTF-8 sequence (BMP only) and advances p; never steps past the terminating 0.
uint16_t nextCp(const char*& p) {
  uint8_t c = (uint8_t)*p++;
  if (c < 0x80) return c;
  uint8_t more = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : 0;
  uint16_t cp = more == 1 ? (c & 0x1F) : (c & 0x0F);
  for (uint8_t i = 0; i < more; i++) {
    uint8_t d = (uint8_t)*p;
    if ((d & 0xC0) != 0x80) return kBad;
    cp = (uint16_t)((cp << 6) | (d & 0x3F));
    p++;
  }
  if (!more || cp < (more == 1 ? 0x80 : 0x800)) return kBad;   // overlong forms are not that character
  return cp;
}

// Index of cp in f.g, or -1.
int16_t findGlyph(const FontU& f, uint16_t cp) {
  int16_t lo = 0, hi = (int16_t)f.n - 1;
  while (lo <= hi) {
    int16_t mid = (int16_t)((lo + hi) / 2);
    uint16_t m = pgm_read_word(&f.g[mid].cp);
    if (m == cp) return mid;
    if (m < cp) lo = (int16_t)(mid + 1);
    else hi = (int16_t)(mid - 1);
  }
  return -1;
}

// Advance of cp; *gi = glyph index, or -1 when nothing is drawn (space, missing).
int16_t advance(const FontU& f, uint16_t cp, int16_t* gi) {
  *gi = -1;
  if (cp == ' ') return f.space;
  *gi = findGlyph(f, cp);
  return *gi < 0 ? 0 : (int16_t)(pgm_read_byte(&f.g[*gi].w) * f.scale);
}

}  // namespace

int16_t textWidth(const FontU& f, const char* utf8) {
  int16_t w = 0, gi;
  for (uint8_t i = 0; *utf8 && i < kTextMaxChars; i++) w = (int16_t)(w + advance(f, nextCp(utf8), &gi));
  return w;
}

void drawText(const FontU& f, int16_t x, int16_t y, const char* utf8, uint16_t fg, Rect area, uint16_t* buf) {
  drawTextIn(f, x, y, utf8, fg, area, area, buf);
}

void drawTextIn(const FontU& f, int16_t x, int16_t y, const char* utf8, uint16_t fg, Rect clip, Rect area, uint16_t* buf) {
  int16_t gi;
  clip = clipRect(clip, area);
  for (uint8_t i = 0; *utf8 && i < kTextMaxChars && x < clip.x + clip.w; i++) {
    int16_t w = advance(f, nextCp(utf8), &gi);
    if (gi >= 0) {
      Rect gr = {x, y, w, f.h};
      Rect r = clipRect(gr, clip);
      uint32_t stride = (w / f.scale + 7u) / 8u;
      const uint8_t* bits = f.bits + pgm_read_dword(&f.g[gi].off);
      for (int32_t py = r.y; py < r.y + r.h; py++) {
        const uint8_t* row = bits + (uint32_t)((py - y) / f.scale) * stride;
        for (int32_t px = r.x; px < r.x + r.w; px++) {
          int32_t gx = (px - x) / f.scale;
          if (pgm_read_byte(row + gx / 8) & (0x80 >> (gx % 8))) buf[(py - area.y) * area.w + (px - area.x)] = fg;
        }
      }
    }
    x = (int16_t)(x + w);
  }
}
