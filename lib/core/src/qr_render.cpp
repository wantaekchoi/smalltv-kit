#include "qr_render.h"

void qrRender(const uint8_t* bits, int16_t w, int16_t h, Rect area, uint16_t* buf) {
  int16_t stride = (w + 7) / 8;
  for (int16_t y = 0; y < area.h; y++)
    for (int16_t x = 0; x < area.w; x++) {
      int16_t sx = area.x + x, sy = area.y + y;
      bool dark = sx >= 0 && sy >= 0 && sx < w && sy < h &&
                  (pgm_read_byte(&bits[sy * stride + sx / 8]) & (0x80 >> (sx % 8)));
      buf[y * area.w + x] = dark ? 0x0000 : 0xFFFF;
    }
}
