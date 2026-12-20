#include <stdio.h>
#include "json_esc.h"

bool jsonEsc(char* out, size_t cap, const char* in) {
  size_t o = 0;
  if (cap == 0) return false;
  for (; *in; in++) {
    unsigned char c = (unsigned char)*in;
    char tmp[7]; size_t n;
    if (c == '"' || c == '\\') { tmp[0] = '\\'; tmp[1] = (char)c; n = 2; }
    else if (c < 0x20 || c == 0x7F) n = (size_t)snprintf(tmp, sizeof tmp, "\\u%04x", c);
    else { tmp[0] = (char)c; n = 1; }
    if (o + n >= cap) { out[o] = 0; return false; }
    for (size_t i = 0; i < n; i++) out[o++] = tmp[i];
  }
  out[o] = 0;
  return true;
}
