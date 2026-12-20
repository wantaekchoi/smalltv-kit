#include "boot_ledger.h"

namespace {
constexpr uint32_t kEmpty = 0xFFFFFFFFu;

struct Scan {
  bool ok;
  uint32_t used;        // index of last non-empty word + 1
  uint32_t boots;       // non-empty, non-OK words after the last OK
  bool foreign;         // a word that is not ours, not even torn (ADR-0014)
};

// A torn write only fails to clear some bits, so a torn mark keeps every 1 bit of the mark.
bool ours(uint32_t w) {
  return (w & BootLedger::kBootMark) == BootLedger::kBootMark ||
         (w & BootLedger::kOkMark) == BootLedger::kOkMark;
}

// One bounded pass over the sector. Any word that is neither empty nor OK
// (torn writes) counts as a BOOT, which errs toward recovery.
Scan scan(FlashPort& f) {
  Scan s = {true, 0, 0, false};
  for (uint32_t i = 0; i < FlashPort::kWords; i++) {
    uint32_t w = kEmpty;
    if (!f.read(i, &w, 1)) { s.ok = false; return s; }
    if (w == kEmpty) continue;
    s.used = i + 1;
    if (!ours(w)) s.foreign = true;
    if (w == BootLedger::kOkMark) s.boots = 0; else s.boots++;
  }
  return s;
}
}  // namespace

uint32_t BootLedger::onBoot() {
  Scan s = scan(f_);
  if (!s.ok) return kRecoveryAt;
  if (s.foreign) {  // another firmware's data, not a ledger: start one, this boot counts once
    if (!f_.erase()) return kRecoveryAt;
    s.used = 0; s.boots = 0;
  }
  if (s.used >= FlashPort::kWords) return kRecoveryAt;
  const uint32_t m = kBootMark;
  if (!f_.write(s.used, &m, 1)) return kRecoveryAt;  // append after the last used word; holes are ignored
  return s.boots + 1;
}

void BootLedger::markHealthy() {
  Scan s = scan(f_);
  if (!s.ok) return;
  uint32_t at = s.used;
  if (s.used >= kEraseAt || s.used >= FlashPort::kWords) {
    if (!f_.erase()) return;  // interrupted: leave as is, next boot still terminates
    at = 0;
  }
  const uint32_t ok = kOkMark;
  f_.write(at, &ok, 1);
}
