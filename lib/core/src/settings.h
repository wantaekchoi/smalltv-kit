#pragma once
#include <stdint.h>
#include "flash_port.h"

// Settings record v4: v1 fields + brightness and night hours (v2) + face rotation (v3) + rotation's faces (v4). Strings
// are 0-terminated. h12 took the first reserved byte, theme the next: a v3 record from before them reads 0 = 24-hour and
// auto, so no new version. rotateFaces made the record longer, hence v4.
struct Settings {
  char tz[48];     // POSIX TZ
  int32_t latE6;   // micro-degrees
  int32_t lonE6;
  char city[32];
  uint8_t bri;        // 0..255, 0 = off (same range as nightBri)
  uint8_t nightBri;   // 0..255, used only inside the night hours
  uint8_t nightFrom;  // local hour 0..23
  uint8_t nightTo;    // local hour 0..23; equal to nightFrom = no night
  uint8_t rotateMin;  // face rotation every 1, 5, 10 or 30 minutes, 255 = every 30 seconds; 0 = off (face_rotate.h)
  uint8_t h12;        // 1 = 12-hour clock for clock items without their own h12 (Frame.h12); 0 = 24-hour
  uint8_t theme;      // kThemeAuto 0 (light from sunrise to sunset), kThemeDark 1, kThemeLight 2 (render.h uiTheme)
  uint8_t facesHash;  // the face list rotateFaces was saved under (face_rotate.h rotateHash); was a reserved 0
  uint32_t rotateFaces;   // bit i = kFaces[i] is in the rotation; 0 = every face. Read it with rotateFacesOf
};

void settingsDefaults(Settings* s);   // tz "KST-9", LOC_LAT_E6/LOC_LON_E6 (0 if undefined), city "", bri 160, night 40 from 23 to 7, rotation off over every face, 24-hour, theme auto

enum class SetErr { Ok, Tz, Lat, Lon, City, Bri, Night, Rotate, Theme };
SetErr settingsValidate(const Settings& s);

// Inside the night hours (nightFrom..nightTo, wraps midnight)? No clock yet (timeValid false) or
// nightFrom == nightTo -> false. hour is local, 0..23. Also gates the near-aircraft screen (FlightPlan::step).
bool settingsNight(const Settings& s, bool timeValid, uint8_t hour);
// Backlight level now: nightBri inside the night hours, else bri.
uint8_t settingsBacklight(const Settings& s, bool timeValid, uint8_t hour);

// Two sectors used alternately. Record = magic u32, version u16, len u16, seq u32,
// payload, crc32 u32 (crc over magic..payload), written from word 0.
// Versions 1 (T4), 2, 3 and 4 are read; v1 to v3 come back with the newer fields at their defaults (v3: every face in
// the rotation) and are not rewritten (the next save puts a v4 in the other sector). Any other version is neither read nor erased.
class SettingsStore {
public:
  static constexpr uint32_t kMagic = 0x53545631, kVersion = 4;   // 'STV1'
  SettingsStore(FlashPort& a, FlashPort& b) : f_{&a, &b} {}
  bool load(Settings* out);         // newest valid record; none -> defaults, false
  bool save(const Settings& s);     // unchanged -> no write, false; else seq+1 into the other sector
  uint32_t seq() const { return seq_; }
  int slot() const { return slot_; }   // -1 = no valid record
private:
  void scan();
  FlashPort* f_[2];
  Settings cur_{};
  uint32_t seq_ = 0;
  int slot_ = -1;
};
