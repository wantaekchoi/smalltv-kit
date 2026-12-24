#pragma once
#include <stdint.h>
#include "gen_kit.h"
#include "transit_state.h"

// The transit feature's two components (schema.json): {"t":"transit_map"}, the area's near map (25 m/px, the origin at
// its centre) with its routes, stops, the vehicles moving on along them and the aircraft over it, and {"t":"board"},
// the board stops' departures counting down, with the aircraft coming. One of them a face (they share the face's state block, TransitState). L2.
enum : uint8_t { kViewNone, kViewMap, kViewBoard, kViewAir };   // kViewAir: the takeover's poll, no view
// What to poll for: the view shown, else aircraft for the takeover when there may be any (air), else nothing. The
// board's answer has no aircraft, so after a good one (restS: the board's wait, else 0) they are asked for first.
inline uint8_t transitWants(uint8_t shown, bool air, uint16_t restS) {
  if (shown == kViewNone) return air ? kViewAir : kViewNone;
  return shown == kViewBoard && air && restS ? (uint8_t)kViewAir : shown;
}
// transitWaitMs with that: the board's aircraft poll at once, then the board's own wait. Keeps *restS.
inline uint32_t transitNextMs(uint8_t asked, uint8_t shown, bool air, bool ok, uint32_t nextS, uint16_t* restS) {
  const uint16_t rest = *restS;
  *restS = ok && asked == kViewBoard ? (uint16_t)nextS : 0;
  const uint8_t w = transitWants(shown, air, *restS);
  return rest && asked == kViewAir && w == kViewBoard ? rest * 1000u : transitWaitMs(asked, w, ok, nextS);
}
// The block of the transit item on the face now, whatever its ready (feature.cpp loads it), else nullptr.
GenHead* transitBlock();
// Which view is on the face now.
uint8_t transitView();
// The block once loaded, else nullptr.
TransitState* transitState();
