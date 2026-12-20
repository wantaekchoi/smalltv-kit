#include "diag_ring.h"
#include "crc32.h"

using namespace rtcmap;

void DiagRing::clear() {
  for (uint32_t i = 0; i < kN; i++) items[i] = 0;
  head = count = attempts = 0;
}

void DiagRing::push(uint32_t upS, uint8_t reason, bool coalesce) {
  if (coalesce && size() > 0 && this->reason(0) == reason) return;
  head %= kN;
  items[head] = fDropReason.put(reason) | fDropUpS.put(upS);
  head = (head + 1) % kN;
  if (count < kN) count++;
}

uint32_t DiagRing::at(uint32_t i) const {
  if (i >= kN) i = kN - 1;
  return items[((head % kN) + kN - 1 - i) % kN];
}

void DiagState::clear() {
  ring.clear();
  rst = exccause = bootFlags = epc1 = excvaddr = softResets = wifiFlags = 0;
}

static uint32_t crcOf(const uint32_t* w) { return crc32((const uint8_t*)w, wCrc * 4); }

bool diagLoad(const uint32_t w[kWords], DiagState* s) {
  if (crcOf(w) != w[wCrc]) return false;
  if (fMagic.get(w[wHeader]) != kMagic || fLayout.get(w[wHeader]) != kLayout) return false;
  s->rst = fRst.get(w[wBoot]);
  s->exccause = fExc.get(w[wBoot]);
  s->bootFlags = fBootFlags.get(w[wBoot]);
  s->epc1 = w[wEpc1]; s->excvaddr = w[wExcvaddr]; s->softResets = w[wSoftResets];
  s->ring.attempts = fAttempts.get(w[wWifi]);
  s->ring.head = fHead.get(w[wWifi]);   // 4 bits: always < kN
  uint32_t c = fCount.get(w[wWifi]);
  s->ring.count = c < DiagRing::kN ? c : DiagRing::kN;
  s->wifiFlags = fWifiFlags.get(w[wWifiFlags]);
  for (uint32_t i = 0; i < DiagRing::kN; i++) s->ring.items[i] = w[wDrops + i];
  return true;
}

void diagStore(const DiagState& s, uint32_t w[kWords]) {
  for (uint32_t i = 0; i < kWords; i++) w[i] = 0;
  w[wHeader] = fMagic.put(kMagic) | fLayout.put(kLayout);
  w[wBoot] = fRst.put(s.rst) | fExc.put(s.exccause) | fBootFlags.put(s.bootFlags);
  w[wEpc1] = s.epc1; w[wExcvaddr] = s.excvaddr; w[wSoftResets] = s.softResets;
  uint32_t a = s.ring.attempts < 0xFFFFu ? s.ring.attempts : 0xFFFFu;
  w[wWifi] = fAttempts.put(a) | fHead.put(s.ring.head % DiagRing::kN) | fCount.put(s.ring.size());
  w[wWifiFlags] = fWifiFlags.put(s.wifiFlags);
  for (uint32_t i = 0; i < DiagRing::kN; i++) w[wDrops + i] = s.ring.items[i];
  w[wCrc] = crcOf(w);
}

void diagBoot(DiagState* s, bool loaded, uint32_t reason, uint32_t exccause, uint32_t epc1, uint32_t excvaddr) {
  bool reset = !loaded || reason == 0;   // REASON_DEFAULT_RST
  if (reset) s->clear();
  s->bootFlags = (s->bootFlags & kBootFlagsKept) | (reset ? kDiagReset : 0);
  s->wifiFlags = 0;
  s->rst = reason;
  if (reason == 4) s->softResets++;      // REASON_SOFT_RESTART
  if (reason == 2) {                     // REASON_EXCEPTION_RST
    s->exccause = exccause & 0xFFu; s->epc1 = epc1; s->excvaddr = excvaddr;
    s->bootFlags |= kExcSaved;
  }
}
