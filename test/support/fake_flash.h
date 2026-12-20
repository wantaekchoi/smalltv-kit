#pragma once
#include "flash_port.h"

// Host-side NOR flash sector with fault injection.
class FakeFlash : public FlashPort {
public:
  FakeFlash() { for (uint32_t i = 0; i < kWords; i++) cells_[i] = 0xFFFFFFFFu; }

  bool read(uint32_t word, uint32_t* out, uint32_t n) override {
    if (word > kWords || n > kWords - word) return false;
    for (uint32_t i = 0; i < n; i++) out[i] = cells_[word + i];
    return true;
  }

  bool write(uint32_t word, const uint32_t* in, uint32_t n) override {
    if (word > kWords || n > kWords - word) return false;
    ops_++;
    for (uint32_t i = 0; i < n; i++) {
      uint32_t v = in[i];
      if (tearArmed_) { v |= tearMask_; tearArmed_ = false; }  // masked bits stay as they were
      cells_[word + i] &= v;
    }
    return true;
  }

  bool erase() override {
    ops_++;
    if (failArmed_) {
      failArmed_ = false;
      uint32_t k = failAfter_ < kWords ? failAfter_ : kWords;
      for (uint32_t i = 0; i < k; i++) cells_[i] = 0xFFFFFFFFu;
      return false;
    }
    for (uint32_t i = 0; i < kWords; i++) cells_[i] = 0xFFFFFFFFu;
    return true;
  }

  int ops() const { return ops_; }   // write + erase calls so far
  // Next erase() clears only the first `words` words, then returns false.
  void failNextEraseAfter(uint32_t words) { failArmed_ = true; failAfter_ = words; }
  // Next write(): `mask` is OR-ed into the written value, so those bits are not cleared.
  void tearNextWrite(uint32_t mask) { tearArmed_ = true; tearMask_ = mask; }

private:
  uint32_t cells_[kWords];
  bool failArmed_ = false, tearArmed_ = false;
  int ops_ = 0;
  uint32_t failAfter_ = 0, tearMask_ = 0;
};
