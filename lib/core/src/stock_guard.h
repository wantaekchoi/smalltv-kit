#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// The way back to the seller firmware on a board that keeps it in the other app slot and whose bootloader never
// rolls back (docs/adr/0011-sdc2-stock-slot-and-fs.md). Pure: the board glue (src/hal/esp32/app_main.cpp) owns the
// otadata calls through SlotPort and passes observations in. The rule:
//   boot      first thing, the next boot is pointed at the seller's slot (we run only because otadata names us;
//             any reset from here on starts the seller firmware)
//   step      once Wi-Fi, the clock and our own web server have all been fine for kConfirmS without a break,
//             the next boot is pointed back at us, once per boot
//   toStock   the web's "back to the seller firmware": point at the seller's slot (the caller restarts)
// So a crash, a watchdog reset, a hang the watchdog catches or a power cut in the first kConfirmS of any boot
// lands in the seller firmware, which never points the boot back at us.
struct SlotPort {
  virtual ~SlotPort() {}
  virtual bool bootStock() = 0;   // otadata -> the seller's slot; false = not written (the slot did not verify)
  virtual bool bootSelf() = 0;    // otadata -> the running slot
};

struct GuardIn { uint32_t upS; bool online, timeValid, webOk; };

// Unarmed: boot() could not point at the seller's slot. Leaving: toStock() did; nothing points the boot back at us.
enum class GuardSt : uint8_t { Unarmed, Trial, Kept, Leaving };

class StockGuard {
public:
  static constexpr uint32_t kConfirmS = 180;
  explicit StockGuard(SlotPort& p) : p_(p) {}
  void boot();
  void step(const GuardIn& in);
  bool toStock();
  GuardSt state() const { return st_; }
  uint32_t okSinceS() const { return okSince_; }
private:
  SlotPort& p_;
  GuardSt st_ = GuardSt::Unarmed;
  bool ok_ = false;
  uint32_t okSince_ = 0;
};

// The probe's answer is ours when its status line is "HTTP/1.x 200": WebServer answers in the request's version
// (Arduino-ESP32 3.3.13 Parsing.cpp), so a HTTP/1.0 request gets "HTTP/1.0 200". `h` holds `n` bytes, no NUL needed.
inline bool httpOk(const char* h, size_t n) {
  return n >= 12 && !memcmp(h, "HTTP/1.", 7) && !memcmp(h + 8, " 200", 4);
}
