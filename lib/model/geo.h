#pragma once
#include <stdint.h>

// Flat-earth metres for the few tens of km a screen covers (the error at 34 km is under 0.1 %). L1.
// cosQ14: cos(the reference latitude) * 16384. E6: degrees * 1e6; 1e-6 deg of latitude is 0.111195 m.
inline int64_t geoRdiv(int64_t a, int64_t b) { return a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b); }
inline int32_t geoNorthM(int32_t latE6, int32_t refLatE6) {
  return (int32_t)geoRdiv((int64_t)(latE6 - refLatE6) * 111195, 1000000);
}
inline int32_t geoEastM(int32_t lonE6, int32_t refLonE6, int16_t cosQ14) {
  return (int32_t)geoRdiv((int64_t)(lonE6 - refLonE6) * 111195 * cosQ14, (int64_t)16384 * 1000000);
}
// Squared distance in m^2 (no root on the device: compare with a squared limit).
inline int64_t geoDist2(int32_t e, int32_t n) { return (int64_t)e * e + (int64_t)n * n; }
