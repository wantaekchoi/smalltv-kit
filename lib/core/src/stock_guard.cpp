#include "stock_guard.h"

void StockGuard::boot() { st_ = p_.bootStock() ? GuardSt::Trial : GuardSt::Unarmed; }

void StockGuard::step(const GuardIn& in) {
  if (st_ != GuardSt::Trial) return;   // Unarmed: otadata already names us, nothing to confirm
  bool ok = in.online && in.timeValid && in.webOk;
  if (!ok) { ok_ = false; return; }
  if (!ok_) { ok_ = true; okSince_ = in.upS; }
  if (in.upS - okSince_ >= kConfirmS && p_.bootSelf()) st_ = GuardSt::Kept;   // a failed write tries next step
}

bool StockGuard::toStock() {
  if (!p_.bootStock()) return false;
  st_ = GuardSt::Leaving;
  return true;
}
