#include "transit_state.h"
#include "flight_plan.h"   // sinQ14, cosQ14

namespace {
int32_t rdiv(int32_t a, int32_t b) { return a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b); }
}

bool transitPos(const TransitState& s, const Vehicle& v, uint32_t nowMs, int32_t* x, int32_t* y, int32_t* dx, int32_t* dy) {
  if (v.kind != kOnLine || v.route >= s.nRoute || v.line.a >= s.rStopN[v.route] || v.line.b >= s.rStopN[v.route]) return false;
  const Stop& A = s.stop[s.rStop0[v.route] + v.line.a];
  const Stop& B = s.stop[s.rStop0[v.route] + v.line.b];
  if (A.pt >= s.nPt || B.pt >= s.nPt) return false;
  // Progress Q16 at now: from p (true at atMs) towards 1 over the s seconds left.
  uint32_t dt = nowMs - s.atMs;
  if (dt > 0x7FFFFFFF) dt = 0;
  uint32_t f = (uint32_t)v.line.p * 65536 / 255;
  if (v.line.s == 0 || dt >= (uint32_t)v.line.s * 1000) f = 65536;
  else f += (uint32_t)((uint64_t)(65536 - f) * dt / ((uint32_t)v.line.s * 1000));
  int32_t ma = s.ptM[A.pt], mb = s.ptM[B.pt];
  int32_t L = ma + (int32_t)(((int64_t)(mb - ma) * f) >> 16);
  // the route's points: from the first stop's point on, while the metres run up
  uint16_t lo = s.stop[s.rStop0[v.route]].pt, hi = s.stop[s.rStop0[v.route] + s.rStopN[v.route] - 1].pt;
  if (hi < lo || hi >= s.nPt) return false;
  uint16_t k = lo;
  while (k + 1 < hi && s.ptM[k + 1] < L) k++;
  if (k + 1 > hi) {   // a one-point route
    *x = s.ptX[k]; *y = s.ptY[k];
    if (dx && dy) { *dx = 0; *dy = 0; }
    return true;
  }
  int32_t seg = s.ptM[k + 1] - s.ptM[k], u = seg > 0 ? L - s.ptM[k] : 0;
  if (u < 0) u = 0;
  if (seg > 0 && u > seg) u = seg;
  *x = s.ptX[k] + (seg > 0 ? rdiv((s.ptX[k + 1] - s.ptX[k]) * u, seg) : 0);
  *y = s.ptY[k] + (seg > 0 ? rdiv((s.ptY[k + 1] - s.ptY[k]) * u, seg) : 0);
  if (dx && dy) {
    int32_t sg = mb >= ma ? 1 : -1;   // the way the metres run from a to b
    *dx = sg * (s.ptX[k + 1] - s.ptX[k]);
    *dy = sg * (s.ptY[k + 1] - s.ptY[k]);
  }
  return true;
}

bool transitAirPos(const TransitState& s, const Vehicle& v, uint32_t nowMs, int32_t* x, int32_t* y) {
  if (v.kind != kFree) return false;
  int32_t e = v.free.eDam * 10, n = v.free.nDam * 10;
  if (v.free.trk >= 0 && v.free.gsKt) {
    uint32_t dt = nowMs - s.atMs;
    if (dt > 0x7FFFFFFF) dt = 0;   // a frame just before the bundle came
    if (dt > kAirDrMs) dt = kAirDrMs;
    int64_t d = (int64_t)v.free.gsKt * 1852 * dt / 3600;   // mm: knots are 1,852 m an hour
    e += (int32_t)(d * sinQ14(v.free.trk) / (16384LL * 1000));
    n += (int32_t)(d * cosQ14(v.free.trk) / (16384LL * 1000));
  }
  *x = kMapW / 2 + rdiv(e, kNearMPerPx);
  *y = kMapH / 2 - rdiv(n, kNearMPerPx);
  return *x >= 0 && *x < kMapW && *y >= 0 && *y < kMapH;
}

int32_t transitLeftS(const TransitState& s, const Departure& d, uint32_t nowMs) {
  int32_t since = (int32_t)(nowMs - s.atMs);   // a frame's whole second can fall just before the bundle came
  return departureLeftS(d, since < 0 ? 0u : (uint32_t)since, 0);
}

uint32_t transitLabelOff(const TransitState& s, uint8_t id) {
  uint32_t o = 0;
  for (uint8_t i = 0; i < id && i < s.nLabel; i++) o += (uint32_t)kLabelH * ((s.labelW[i] + 7) / 8);
  return o;
}

const char* transitText(const TransitState& s, uint8_t id) {
  return id >= kLabelText && id - kLabelText < s.nText ? s.text[id - kLabelText] : nullptr;
}
