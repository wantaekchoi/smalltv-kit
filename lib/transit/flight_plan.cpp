#include "flight_plan.h"
#include "render.h"   // PROGMEM, pgm_read_word

namespace {

// sin(0..90 deg) * 16384, rounded.
const uint16_t kSin[91] PROGMEM = {
    0,   286,   572,   857,  1143,  1428,  1713,  1997,  2280,  2563,  2845,  3126,  3406,  3686,  3964,  4240,
 4516,  4790,  5063,  5334,  5604,  5872,  6138,  6402,  6664,  6924,  7182,  7438,  7692,  7943,  8192,  8438,
 8682,  8923,  9162,  9397,  9630,  9860, 10087, 10311, 10531, 10749, 10963, 11174, 11381, 11585, 11786, 11982,
12176, 12365, 12551, 12733, 12911, 13085, 13255, 13421, 13583, 13741, 13894, 14044, 14189, 14330, 14466, 14598,
14726, 14849, 14968, 15082, 15191, 15296, 15396, 15491, 15582, 15668, 15749, 15826, 15897, 15964, 16026, 16083,
16135, 16182, 16225, 16262, 16294, 16322, 16344, 16362, 16374, 16382, 16384};

int32_t absI(int32_t v) { return v < 0 ? -v : v; }

int32_t angDiff(int32_t a, int32_t b) {   // |a - b| on the circle, 0..180
  int32_t d = absI(a - b) % 360;
  return d > 180 ? 360 - d : d;
}

bool sameId(const FlightFix& a, const FlightFix& b) { return a.id != 0 && a.id == b.id; }

}  // namespace

int16_t sinQ14(int32_t deg) {
  deg %= 360;
  if (deg < 0) deg += 360;
  if (deg <= 90) return (int16_t)pgm_read_word(&kSin[deg]);
  if (deg <= 180) return (int16_t)pgm_read_word(&kSin[180 - deg]);
  if (deg <= 270) return (int16_t)-(int16_t)pgm_read_word(&kSin[deg - 180]);
  return (int16_t)-(int16_t)pgm_read_word(&kSin[360 - deg]);
}

uint32_t flightCallId(const char* call) {
  if (!call[0]) return 0;
  uint32_t h = 2166136261u;
  for (; *call; call++) h = (h ^ (uint8_t)*call) * 16777619u;
  return h;
}

void flightPolar(uint16_t dHm, int16_t bDeg, int32_t offE, int32_t offN, int32_t* e, int32_t* n) {
  int32_t m = (int32_t)dHm * 100;
  *e = offE + (int32_t)(((int64_t)m * sinQ14(bDeg) + 8192) >> 14);
  *n = offN + (int32_t)(((int64_t)m * cosQ14(bDeg) + 8192) >> 14);
}

// Along / across the line (e0, n0, hdg): metres past the abeam point, metres to the right of the line.
static int32_t alongOf(int32_t e, int32_t n, int32_t e0, int32_t n0, int16_t hdg) {
  return (int32_t)(((int64_t)(e - e0) * sinQ14(hdg) + (int64_t)(n - n0) * cosQ14(hdg)) >> 14);
}
static int32_t acrossOf(int32_t e, int32_t n, int32_t e0, int32_t n0, int16_t hdg) {
  return (int32_t)(((int64_t)(e - e0) * cosQ14(hdg) - (int64_t)(n - n0) * sinQ14(hdg)) >> 14);
}

int32_t FlightPlan::alongTrk(int32_t e, int32_t n, int16_t trk) const {
  return path.none ? alongOf(e, n, 0, 0, trk) : alongOf(e, n, path.e, path.n, path.hdg);
}

bool FlightPlan::onScreen(int32_t e, int32_t n) { return absI(e) <= kViewEM && absI(n) <= kViewNM; }

int32_t FlightPlan::along(int32_t e, int32_t n) const { return alongTrk(e, n, t.trk); }

bool FlightPlan::onPath(const FlightFix& f, const FlightPath& p) {
  if (f.altFt == kAltNone || f.altFt > kAltMaxFt || f.trk < 0) return false;
  if (p.none) { int32_t c = acrossOf(f.e, f.n, 0, 0, f.trk); return c <= kNoPathCrossM && c >= -kNoPathCrossM; }
  if (angDiff(f.trk, p.hdg) > kTrkTolDeg) return false;
  int32_t c = acrossOf(f.e, f.n, p.e, p.n, p.hdg);
  return c <= kHalfWidthM && c >= -kHalfWidthM;
}

// f moved on for dt ms (at most kMaxDrMs). Off the line: straight along its track at gs. On the line (p): along
// the line, slowing by kDecelMms2 until kFinalKt (approaches slow on the way in).
static void deadReckon(const FlightFix& f, const FlightPath& p, uint32_t dt, int32_t* e, int32_t* n) {
  *e = f.e; *n = f.n;
  if (dt > FlightPlan::kMaxDrMs) dt = FlightPlan::kMaxDrMs;
  if (f.trk < 0) return;
  bool line = !p.none && FlightPlan::onPath(f, p);
  int64_t v0 = (int64_t)f.gsKt * 514444 / 1000, d;   // mm/s; d: mm
  if (!line) d = v0 * dt / 1000;
  else {
    int64_t vf = (int64_t)FlightPlan::kFinalKt * 514444 / 1000, a = FlightPlan::kDecelMms2;
    if (vf > v0) vf = v0;
    int64_t t1 = (v0 - vf) * 1000 / a, tt = (int64_t)dt < t1 ? (int64_t)dt : t1;   // ms until kFinalKt
    d = v0 * tt / 1000 - a * tt * tt / 2000000;
    if ((int64_t)dt > t1) d += vf * ((int64_t)dt - t1) / 1000;
  }
  int16_t dir = line ? p.hdg : f.trk;
  *e += (int32_t)(d * sinQ14(dir) / (16384LL * 1000));
  *n += (int32_t)(d * cosQ14(dir) / (16384LL * 1000));
}

void FlightPlan::pos(uint32_t nowMs, int32_t* e, int32_t* n) const {
  deadReckon(t, path, nowMs - fixMs, e, n);
  uint32_t b = nowMs - blendMs0;
  if (b < kBlendMs) {
    int32_t w = (int32_t)(kBlendMs - b);
    *e += (int32_t)((int64_t)oE * w / (int32_t)kBlendMs);
    *n += (int32_t)((int64_t)oN * w / (int32_t)kBlendMs);
  }
}

void FlightPlan::trail(uint8_t i, int32_t* e, int32_t* n) const {
  uint8_t k = (uint8_t)((trailHead + kTrailN - trailLen + i) % kTrailN);
  *e = trailE[k] * 10; *n = trailN[k] * 10;
}

void FlightPlan::onFix(const FlightFix* ac, uint8_t n, uint32_t nowMs, const FlightPath& p, uint32_t ageMs) {
  track(ac, n, nowMs, p, ageMs);
  if (ageMs <= kOldMs) collect(ac, n, nowMs, p, ageMs);   // an old snapshot starts nothing
}

void FlightPlan::take(const FlightFix& f, uint32_t fMs, uint32_t rMs, uint32_t nowMs) {
  has = true; gone = false; t = f; fixMs = fMs; rxMs = rMs; blendMs0 = trailMs = nowMs; oE = oN = 0;
  trailLen = 0; trailHead = 0;
}

void FlightPlan::track(const FlightFix* ac, uint8_t n, uint32_t nowMs, const FlightPath& p, uint32_t ageMs) {
  path = p;
  uint32_t trueMs = nowMs - ageMs;   // when the fixes were true
  if (has && !gone) {
    int32_t pe, pn;
    pos(trueMs, &pe, &pn);   // matched where the target was at that time
    int16_t best = -1;
    int32_t bestD = kMatchM + 1;
    for (uint8_t i = 0; i < n; i++) {
      int32_t d = absI(ac[i].e - pe) + absI(ac[i].n - pn);   // L1: cheap, and a match is either near or not
      if (sameId(ac[i], t)) { best = i; break; }
      if (ac[i].id != 0 && t.id != 0) continue;   // both known and different: not it, however close
      if (d < bestD) { bestD = d; best = i; }
    }
    // In Flight the same aircraft is followed off the path too (past abeam it turns, descends, drifts): the view
    // stays while it is drawn on the screen (step()).
    if (best >= 0 && (onPath(ac[best], p) || (mode == FlightMode::Flight && sameId(ac[best], t)))) {
      int32_t de, dn, ne, nn;
      pos(nowMs, &de, &dn);                                  // drawn now
      deadReckon(ac[best], p, ageMs, &ne, &nn);                 // the new fix brought to now
      oE = de - ne; oN = dn - nn; blendMs0 = nowMs;          // no jump: the gap fades over kBlendMs
      FlightFix was = t;   // the route comes only while the aircraft is among the relay's nearest 3: keep it
      t = ac[best]; fixMs = trueMs; rxMs = nowMs;
      if (!t.route[0]) for (uint8_t k = 0; k < sizeof t.route; k++) t.route[k] = was.route[k];
      return;
    }
    if (ageMs > kOldMs) return;   // an old snapshot says nothing about what is there now: keep the target, the clock decides
    if (mode == FlightMode::Flight) { gone = true; return; }   // step() leaves after kMinShowMs
    has = false;
  }
  if (ageMs > kOldMs) return;   // ... and starts nothing
  if (has) return;   // Flight with a lost target: no new one until it is back on the clock
  int16_t best = -1;
  int32_t bestS = 0;
  for (uint8_t i = 0; i < n; i++) {
    if (!onPath(ac[i], p)) continue;
    int32_t e, nn;
    deadReckon(ac[i], p, ageMs, &e, &nn);
    int32_t s = alongTrk(e, nn, ac[i].trk);
    if (s < -kFarM || s >= kExitM) continue;
    if (best < 0 || s > bestS) { best = i; bestS = s; }
  }
  if (best < 0) return;
  take(ac[best], trueMs, nowMs, nowMs);
}

// The others on the path in this poll, nearest the airport first, up to kCandN. The target itself (just
// matched or taken: same fix) is not one.
void FlightPlan::collect(const FlightFix* ac, uint8_t n, uint32_t nowMs, const FlightPath& p, uint32_t ageMs) {
  candN = 0;
  int32_t sOf[kCandN];
  for (uint8_t i = 0; i < n; i++) {
    if (!onPath(ac[i], p)) continue;
    if (has && ac[i].id == t.id && ac[i].e == t.e && ac[i].n == t.n) continue;
    int32_t e, nn;
    deadReckon(ac[i], p, ageMs, &e, &nn);
    int32_t s = alongTrk(e, nn, ac[i].trk);
    if (s < -kFarM || s >= kExitM) continue;
    uint8_t k;
    if (candN < kCandN) k = candN++;
    else if (s > sOf[kCandN - 1]) k = kCandN - 1;   // full: the furthest back falls off
    else continue;
    while (k > 0 && sOf[k - 1] < s) { sOf[k] = sOf[k - 1]; cand[k] = cand[k - 1]; k--; }
    sOf[k] = s; cand[k] = {ac[i], nowMs - ageMs, nowMs};
  }
}

// No target: the candidate furthest along that is still within reach becomes it. Gone, stale or past
// kExitM ones are dropped.
void FlightPlan::promote(uint32_t nowMs) {
  int8_t best = -1;
  int32_t bestS = 0;
  uint8_t w = 0;
  for (uint8_t i = 0; i < candN; i++) {
    const Cand& c = cand[i];
    if (nowMs - c.rxMs >= kStaleMs) continue;
    int32_t e, nn;
    deadReckon(c.f, path, nowMs - c.fixMs, &e, &nn);
    int32_t s = alongTrk(e, nn, c.f.trk);
    if (s >= kExitM) continue;
    if (w != i) cand[w] = c;
    if (best < 0 || s > bestS) { best = (int8_t)w; bestS = s; }
    w++;
  }
  candN = w;
  if (best < 0) return;
  take(cand[best].f, cand[best].fixMs, cand[best].rxMs, nowMs);
  for (uint8_t i = (uint8_t)best; i + 1 < candN; i++) cand[i] = cand[i + 1];
  candN--;
}

bool FlightPlan::step(uint32_t nowMs, bool night) {
  if (!started) { started = true; clockSinceMs = nowMs - kCooldownMs; }
  if (!has && candN) promote(nowMs);
  bool valid = has && !gone && nowMs - rxMs < kStaleMs;
  int32_t e = 0, n = 0, s = 0;
  if (has) {
    pos(nowMs, &e, &n);
    s = along(e, n);
    if (trailLen == 0 || nowMs - trailMs >= kTrailMs) {
      trailE[trailHead] = (int16_t)(e / 10); trailN[trailHead] = (int16_t)(n / 10);
      trailHead = (uint8_t)((trailHead + 1) % kTrailN);
      if (trailLen < kTrailN) trailLen++;
      trailMs = nowMs;
    }
  }
  switch (mode) {
    case FlightMode::Clock:
      if (has && (!valid || s >= kExitM)) { has = false; return false; }
      if (night || !valid || nowMs - clockSinceMs < kCooldownMs) return false;
      if (s >= -kEnterM) { mode = FlightMode::Flight; sinceMs = nowMs; return true; }
      if (s >= -kPreviewM) { mode = FlightMode::Preview; return true; }
      return false;
    case FlightMode::Preview:
      if (night || !valid || s >= kExitM) { mode = FlightMode::Clock; has = false; return true; }
      if (s >= -kEnterM) { mode = FlightMode::Flight; sinceMs = nowMs; return true; }
      return false;
    case FlightMode::Flight:
      // Off the screen counts past abeam, or once off the path: one still coming on the path but drawn off the window
      // (a line far from home) would leave, be taken again after kCooldownMs and come back, over and over; one that
      // turned away short of abeam (followed off the path, track()) would never reach it.
      if (night || ((!valid || ((s >= 0 || !onPath(t, path)) && !onScreen(e, n))) && nowMs - sinceMs >= kMinShowMs)) {
        mode = FlightMode::Clock; clockSinceMs = nowMs; has = false; return true;
      }
      return false;
  }
  return false;
}
