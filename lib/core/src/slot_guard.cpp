#include "slot_guard.h"

void SlotGuard::boot() { st_ = p_.bootOther() ? GuardSt::Trial : GuardSt::Unarmed; }

void SlotGuard::step(const GuardIn& in) {
  if (st_ != GuardSt::Trial) return;   // Unarmed: otadata already names us, nothing to confirm
  bool ok = in.online && in.timeValid && in.webOk;
  if (!ok) { ok_ = false; return; }
  if (!ok_) { ok_ = true; okSince_ = in.upS; }
  if (in.upS - okSince_ >= kConfirmS && p_.bootSelf()) st_ = GuardSt::Kept;   // a failed write tries next step
}

bool SlotGuard::handOver() {
  if (!p_.bootOther()) return false;
  st_ = GuardSt::Updated;
  return true;
}
