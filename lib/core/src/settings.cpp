#include "settings.h"
#include <string.h>
#include "crc32.h"

namespace {
constexpr uint32_t kPayloadWords = (sizeof(Settings) + 3) / 4;
constexpr uint32_t kRecWords = 3 + kPayloadWords + 1;
constexpr uint32_t kV1Bytes = 88;   // tz[48] latE6 lonE6 city[32]: the v1 prefix of Settings
constexpr uint32_t kV2Bytes = 92;   // v1 + bri nightBri nightFrom nightTo
constexpr uint32_t kV3Bytes = 96;   // v2 + rotateMin h12 theme + 1 reserved byte
static_assert(sizeof(Settings) == kV3Bytes + 4, "v4 = v3 + rotateFaces");

// Length of s if 0-terminated within cap bytes, else -1.
int strLen(const char* s, int cap) {
  for (int i = 0; i < cap; i++) if (s[i] == 0) return i;
  return -1;
}
}  // namespace

void settingsDefaults(Settings* s) {
  memset(s, 0, sizeof(*s));
  memcpy(s->tz, "KST-9", 6);
  s->bri = 160; s->nightBri = 40; s->nightFrom = 23; s->nightTo = 7;
#ifdef LOC_LAT_E6
  s->latE6 = LOC_LAT_E6;
#endif
#ifdef LOC_LON_E6
  s->lonE6 = LOC_LON_E6;
#endif
}

SetErr settingsValidate(const Settings& s) {
  int n = strLen(s.tz, (int)sizeof(s.tz));
  if (n < 1) return SetErr::Tz;
  for (int i = 0; i < n; i++) {
    char c = s.tz[i];
    bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
              c == '+' || c == '-' || c == ',' || c == ':' || c == '/' || c == '<' || c == '>' || c == '.';
    if (!ok) return SetErr::Tz;
  }
  if (s.latE6 < -90000000 || s.latE6 > 90000000) return SetErr::Lat;
  if (s.lonE6 < -180000000 || s.lonE6 > 180000000) return SetErr::Lon;
  n = strLen(s.city, (int)sizeof(s.city));
  if (n < 0) return SetErr::City;
  for (int i = 0; i < n; i++) {
    unsigned char c = (unsigned char)s.city[i];
    if (c < 0x20 || c == 0x7F || c == '"' || c == '\\') return SetErr::City;
  }
  if (s.nightFrom > 23 || s.nightTo > 23) return SetErr::Night;
  if (s.rotateMin != 0 && s.rotateMin != 1 && s.rotateMin != 5 && s.rotateMin != 10 && s.rotateMin != 30 &&
      s.rotateMin != 255) return SetErr::Rotate;   // 255: 30 s (face_rotate.h kRotate30s)
  if (s.theme > 2) return SetErr::Theme;   // render.h kThemeAuto, kThemeDark, kThemeLight
  return SetErr::Ok;
}

bool settingsNight(const Settings& s, bool timeValid, uint8_t hour) {
  if (!timeValid || s.nightFrom == s.nightTo) return false;
  return s.nightFrom < s.nightTo ? (hour >= s.nightFrom && hour < s.nightTo)
                                 : (hour >= s.nightFrom || hour < s.nightTo);
}

uint8_t settingsBacklight(const Settings& s, bool timeValid, uint8_t hour) {
  return settingsNight(s, timeValid, hour) ? s.nightBri : s.bri;
}

void SettingsStore::scan() {
  slot_ = -1; seq_ = 0;
  for (int i = 0; i < 2; i++) {
    uint32_t w[kRecWords];
    if (!f_[i]->read(0, w, kRecWords)) continue;
    uint32_t ver = w[1] & 0xFFFFu, len = w[1] >> 16;
    if (w[0] != kMagic) continue;
    if (!(ver == 4 && len == sizeof(Settings)) && !(ver == 3 && len == kV3Bytes) && !(ver == 2 && len == kV2Bytes) && !(ver == 1 && len == kV1Bytes)) continue;
    uint32_t words = 3 + len / 4 + 1;
    if (crc32((const uint8_t*)w, (words - 1) * 4) != w[words - 1]) continue;
    if (slot_ >= 0 && w[2] <= seq_) continue;
    slot_ = i; seq_ = w[2];
    settingsDefaults(&cur_);
    memcpy(&cur_, &w[3], len);   // v1 to v3: the newer fields keep their defaults
  }
}

bool SettingsStore::load(Settings* out) {
  scan();
  if (slot_ < 0) { settingsDefaults(out); return false; }
  *out = cur_;
  return true;
}

bool SettingsStore::save(const Settings& s) {
  scan();
  if (slot_ >= 0 && memcmp(&cur_, &s, sizeof(Settings)) == 0) return false;
  int dst = slot_ == 0 ? 1 : 0;
  uint32_t w[kRecWords];
  w[0] = kMagic;
  w[1] = kVersion | ((uint32_t)sizeof(Settings) << 16);
  w[2] = seq_ + 1;
  memcpy(&w[3], &s, sizeof(Settings));
  w[kRecWords - 1] = crc32((const uint8_t*)w, (kRecWords - 1) * 4);
  bool ok = f_[dst]->erase() && f_[dst]->write(0, w, kRecWords);
  scan();
  return ok;
}
