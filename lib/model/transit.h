#pragma once
#include <stdint.h>
#include "contract_limits.h"

// What moves near the device, in one model for every mode (docs/adr/0010-one-model-clean-architecture.md 2.2).
// L1: no I/O, no clock, no framework header. The wire form is contract/bundle.schema.json; the relay's twin is
// relay/model.py. Labels (route names, headsigns, stop names) never travel as text: a label id is a bitmap in the area
// pack, and a name the pack lacks (a trip only the real-time feed has, a callsign) is one of the bundle's short ASCII
// texts, id kLabelText + its slot.

// GTFS route_type 0-4 in the order of the device's mode table, then aircraft.
enum Mode : uint8_t { kModeTram, kModeSubway, kModeRail, kModeBus, kModeFerry, kModeAir, kModeCount };

static constexpr uint8_t kLabelNone = 0xFF;
static constexpr uint8_t kLabelText = 0xF0;   // 0xF0 + slot: the bundle's text slot (kTextMax of them)

// Flags (Departure.flags, Vehicle.flags): real-time data, estimated from the timetable, cancelled.
static constexpr uint8_t kFlagLive = 1, kFlagEst = 2, kFlagCancel = 4;

struct Route {        // 6 B
  uint8_t mode;       // Mode
  uint8_t label;      // label id
  uint16_t dark, light;   // RGB565 for the dark and the light theme
};

struct Stop {         // 4 B
  uint16_t pt;        // track point index of its route (map view), 0xFFFF on none (a board stop)
  uint8_t label;
  uint8_t route;      // route index, 0xFF for a board stop
};

struct Departure {    // 8 B
  uint8_t route, head, stop, flags;   // route index, headsign label, board stop index, kFlag*
  int16_t dueS;       // the timetable's time, seconds after the bundle was true
  int16_t delayS;     // predicted delay, seconds
};

// Where a vehicle is: on its route's track between stops a and b (p/255 of the way, s seconds to b), or free
// (aircraft): metres east and north of the area's origin in decametres, track, ground speed, altitude.
enum VehicleKind : uint8_t { kOnLine, kFree };
struct Vehicle {      // 16 B
  uint8_t route, head, flags, kind;
  uint16_t ageS;      // how old the observation was when the bundle was true
  union {
    struct { uint8_t a, b, p, pad; uint16_t s; } line;
    struct { int16_t eDam, nDam, trk; uint16_t gsKt; int16_t altHft; } free;   // trk -1: none; alt in 100 ft
  };
};

static_assert(sizeof(Route) == 6 && sizeof(Stop) == 4 && sizeof(Departure) == 8 && sizeof(Vehicle) == 16,
              "the model's device sizes (ADR-0010 2.2)");

// Seconds left until a departure, counted on the device: due + delay - seconds since it arrived - the bundle's age.
inline int32_t departureLeftS(const Departure& d, uint32_t sinceRxMs, uint16_t ageS) {
  return (int32_t)d.dueS + d.delayS - (int32_t)(sinceRxMs / 1000) - ageS;
}
