#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// "Previous slot" rollback on a board with two app slots whose bootloader never rolls back
// (docs/adr/0011-sdc2-stock-slot-and-fs.md). Pure: the chip glue (src/hal/esp32/app_main.cpp) owns the otadata calls
// through SlotPort and passes observations in. The rule, every boot:
//   boot      first thing, the next boot is pointed at the other slot (we run only because otadata names us;
//             any reset from here on starts the other slot's image: the one this image replaced)
//   step      once Wi-Fi, the clock and our own web server have all been fine for kConfirmS without a break,
//             the next boot is pointed back at us, once per boot
//   handOver  an update was written to the other slot: point at it and never back (the caller restarts)
// So a crash, a watchdog reset, a hang the watchdog catches or a power cut in the first kConfirmS of any boot
// lands in the other slot's image. When that is ours it runs the same rule and keeps itself after kConfirmS.
struct SlotPort {
  virtual ~SlotPort() {}
  virtual bool bootOther() = 0;   // otadata -> the other slot; false = not written (the slot did not verify)
  virtual bool bootSelf() = 0;    // otadata -> the running slot
};

struct GuardIn { uint32_t upS; bool online, timeValid, webOk; };

// Unarmed: boot() could not point at the other slot (empty or not a valid image). Updated: handOver() did; nothing
// points the boot back at us.
enum class GuardSt : uint8_t { Unarmed, Trial, Kept, Updated };

class SlotGuard {
public:
  static constexpr uint32_t kConfirmS = 180;
  explicit SlotGuard(SlotPort& p) : p_(p) {}
  void boot();
  void step(const GuardIn& in);
  bool handOver();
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
