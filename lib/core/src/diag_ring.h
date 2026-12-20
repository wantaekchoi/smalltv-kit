#pragma once
#include <stdint.h>

// RTC user memory map, blocks 32..127 (96 words). Blocks 0..31 hold the Updater's eboot command
// (core Esp.cpp comment, SDK API Reference 3.3.23). Word indices below are relative to block 32.
// Fields are written MSB first: "a(16) | b(8)" means a in bits 31..16. Reserved words and spare
// bits are written 0; the CRC covers them. A magic, layout or CRC mismatch clears the region.
struct Field {
  uint8_t shift, bits;
  constexpr uint32_t mask() const { return (bits >= 32 ? 0xFFFFFFFFu : ((1u << bits) - 1)) << shift; }
  constexpr uint32_t get(uint32_t w) const { return (w & mask()) >> shift; }
  constexpr uint32_t put(uint32_t v) const { return (v << shift) & mask(); }
};

namespace rtcmap {
constexpr uint32_t kBlock = 32, kWords = 96, kMagic = 0xD1A6, kLayout = 1;
// word 0: header  magic(16) | layout(8) | spare(8)
constexpr uint32_t wHeader = 0;
constexpr Field fMagic{16, 16}, fLayout{8, 8};
constexpr uint32_t kUsedHeader = 0xFFFFFF00u;
// words 1..8: boot group
constexpr uint32_t wBoot = 1;          // rst(4) | exccause(8) | boot flags(16) | spare(4)
constexpr Field fRst{28, 4}, fExc{20, 8}, fBootFlags{4, 16};
constexpr uint32_t kUsedBoot = 0xFFFFFFF0u;
constexpr uint32_t wEpc1 = 2, wExcvaddr = 3, wSoftResets = 4, wReserved1 = 5;   // 5..8 reserved
// words 9..28: Wi-Fi group
constexpr uint32_t wWifi = 9;          // attempts(16) | head(4) | count(5) | spare(7)
constexpr Field fAttempts{16, 16}, fHead{12, 4}, fCount{7, 5};
constexpr uint32_t kUsedWifi = 0xFFFFFF80u;
constexpr uint32_t wWifiFlags = 10;    // wifi flags(16) | spare(16)
constexpr Field fWifiFlags{16, 16};
constexpr uint32_t kUsedWifiFlags = 0xFFFF0000u;
constexpr uint32_t wDrops = 11;        // 11..26: one drop per word, reason(8) | upS(24)
constexpr Field fDropReason{24, 8}, fDropUpS{0, 24};
constexpr uint32_t wReserved2 = 27;    // 27..94 reserved (27..28 Wi-Fi, 29..94 later tracers)
constexpr uint32_t wCrc = 95;          // crc32 over words 0..94

// Boot flag bits (value of fBootFlags). All per boot except kExcSaved.
constexpr uint32_t kSettingsDefaults = 1u << 0;   // settings load found no valid record
constexpr uint32_t kSettingsSaveFail = 1u << 1;   // a settings save failed to write
constexpr uint32_t kDiagReset = 1u << 2;          // region was invalid or Power On, cleared
constexpr uint32_t kExcSaved = 1u << 3;           // exccause/epc1/excvaddr hold a crash since Power On
constexpr uint32_t kBootFlagsKept = kExcSaved;
constexpr const char* kBootFlagNames[] = {"SETTINGS_DEFAULTS", "SETTINGS_SAVE_FAIL", "DIAG_RESET", "EXC_SAVED"};
// Wi-Fi flag bits (value of fWifiFlags). All per boot.
constexpr uint32_t kPortalOpened = 1u << 0;
constexpr uint32_t kStaEverOnline = 1u << 1;
constexpr uint32_t kNoSavedNet = 1u << 2;   // the SDK had no saved network at boot: the portal opened at once
constexpr const char* kWifiFlagNames[] = {"PORTAL_OPENED", "STA_EVER_ONLINE", "NO_SAVED_NET"};
}  // namespace rtcmap

// Last 16 disconnects. items[] hold packed drop words.
struct DiagRing {
  static constexpr uint32_t kN = 16;
  uint32_t items[kN];
  uint32_t head;       // next slot to write, < kN
  uint32_t count;      // <= kN
  uint32_t attempts;   // WiFi.begin calls; stored saturated to 16 bits
  void clear();
  // Overwrites the oldest. coalesce: skip when the newest slot already has this reason
  // (reconnect retries raise the same disconnect again and again).
  void push(uint32_t upS, uint8_t reason, bool coalesce = false);
  uint32_t size() const { return count < kN ? count : kN; }
  // i = 0 is the most recent; i >= size() is clamped to the oldest.
  uint32_t upS(uint32_t i) const { return rtcmap::fDropUpS.get(at(i)); }
  uint32_t reason(uint32_t i) const { return rtcmap::fDropReason.get(at(i)); }
private:
  uint32_t at(uint32_t i) const;
};

struct DiagState {
  DiagRing ring;
  uint32_t rst, exccause, bootFlags, epc1, excvaddr, softResets, wifiFlags;
  void clear();
};

bool diagLoad(const uint32_t w[rtcmap::kWords], DiagState* s);   // false -> caller clears
void diagStore(const DiagState& s, uint32_t w[rtcmap::kWords]);
// Boot rules: invalid image or Power On (reason 0) -> clear + kDiagReset. Per-boot flags reset.
// Reason 4 (soft restart) counts in softResets. Reason 2 (exception) copies the crash context,
// which then survives later resets until Power On.
void diagBoot(DiagState* s, bool loaded, uint32_t reason, uint32_t exccause, uint32_t epc1, uint32_t excvaddr);
