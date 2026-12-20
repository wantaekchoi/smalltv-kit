#pragma once
#include <stdint.h>
#include "flight_plan.h"
#include "transit_state.h"

// The relay's bundle (contract/bundle.schema.json, GET /t) read by hand, row by row, straight into the face's state:
// no token pool (24 rows of 7 values would fill json_pool.h's 224 tokens), no copy of the body. L3.
// Into s (when given): vehicles, aircraft, departures, the texts their labels name, src, age and atMs = rxMs - age.
// Into fx (when given, up to fxMax): the aircraft as FlightFix, metres from the origin, for the takeover.
// Returns the rows taken; -1 when the body is not one whole bundle (cut off, another shape), -2 when its v is not v.
// A row out of range is dropped and the rest stay. *nextS: its next clamped to kNextMinS..kNextMaxS, kNextDefaultS
// without one; *ageS its age.
struct BundleOut { uint32_t nextS, ageS; uint8_t fxN; };
int bundleParse(const char* body, uint32_t n, uint16_t v, uint32_t rxMs, TransitState* s, FlightFix* fx, uint8_t fxMax,
                BundleOut* out);
