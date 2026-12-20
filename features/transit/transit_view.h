#pragma once
#include <stdint.h>
#include "gen_kit.h"
#include "transit_state.h"

// The transit feature's two components (schema.json): {"t":"transit_map"}, the area's near map (25 m/px, the origin at
// its centre) with its routes, stops, the vehicles moving on along them and the aircraft over it, and {"t":"board"},
// the board stops' departures counting down. One of them a face (they share the face's state block, TransitState). L2.
enum : uint8_t { kViewNone, kViewMap, kViewBoard, kViewAir };   // kViewAir: the takeover's poll, no view
// The block of the transit item on the face now, whatever its ready (feature.cpp loads it), else nullptr.
GenHead* transitBlock();
// Which view is on the face now.
uint8_t transitView();
// The block once loaded, else nullptr.
TransitState* transitState();
