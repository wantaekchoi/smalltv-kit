#pragma once
#include <stdint.h>
#include "contract_limits.h"
#include "flight_plan.h"
#include "transit.h"   // lib/model

// What the two transit views keep while one of them is on the screen (docs/adr/0010-one-model-clean-architecture.md
// 2.6): the area pack's tables (features/transit/pack.h fills them) and the last bundle (bundle.h fills it). It lives
// in the face's state block (gen_kit.h, heap, only while shown), never in static RAM. L2: no I/O; the map rows and
// label bitmaps come through the two functions the feature sets.
static constexpr uint32_t kTransitReady = 0x54;   // GenHead.ready once the feature has loaded the pack into the block
static constexpr int16_t kNearMPerPx = 25, kWideMPerPx = 150;
static constexpr int16_t kMapW = 320, kMapH = 320;          // both maps in the pack
static constexpr int16_t kLabelH = 16, kLabelW = 112;       // a label bitmap: 16 rows of ceil(w/8) bytes, MSB first
// What is wrong (the bottom band): nothing, no pack, a bad pack, the relay's area is another version.
enum : uint8_t { kTransitOk, kTransitNoPack, kTransitBadPack, kTransitOtherVer };

struct TransitState {
  // Map rows y .. y + n - 1 of the near map (zoom 0) or the wide map (1) into out; label id's rows r0 .. r0 + n - 1.
  bool (*rows)(uint8_t zoom, int16_t y, int16_t n, uint8_t* out);
  bool (*label)(uint8_t id, uint8_t r0, uint8_t n, uint8_t* out);
  const FlightPlan* plan;    // the takeover's aircraft, for the board's rows; nullptr: none
  uint16_t v, ageS;          // the pack's version; the bundle's age when it came
  uint32_t atMs;             // millis() when the bundle was true (arrival minus age)
  uint8_t err, polls;        // polls: bundles taken since entry (0: "waiting" in the band)
  uint8_t nRoute, nStop, nBoard, nLabel, nVeh, nDep, nAir, nText;
  uint16_t nPt;
  char src[16];
  Route route[kRouteMax];
  uint8_t rStop0[kRouteMax], rStopN[kRouteMax];   // a route's stops: stop[rStop0 .. + rStopN)
  Stop stop[kStopMax];
  int16_t ptX[kPtMax], ptY[kPtMax];   // near-map pixels of the track points
  uint16_t ptM[kPtMax];               // metres along the point's route
  uint8_t board[kBoardMax];           // the board stops' labels
  uint8_t labelW[kLabelMax];          // each label bitmap's width, px
  Vehicle veh[kVehMax];               // on a route's track
  Vehicle air[kAirMax];               // free: aircraft
  Departure dep[kDepMax];
  char text[kTextSlots][kTextLen + 1];   // names the pack lacks (label kLabelText + slot)
};

// A poll that ended (features/transit/feature.cpp): asked is the view it asked for, shown the view on the face now,
// wanted what would be asked now; the rotation may have turned meanwhile.
// Its rows go into the shown view's block only when it asked for that view.
inline bool transitTakes(uint8_t asked, uint8_t shown) { return asked == shown; }
// The wait before the next poll (ms): the bundle's next, the default after a failure, 1 when something else is wanted
// now: it asks for its own at once, whether this poll was good or not (0 would say this one is still under way,
// poll_sched.h). One extra poll a turn at most.
inline uint32_t transitWaitMs(uint8_t asked, uint8_t wanted, bool ok, uint32_t nextS) {
  return asked != wanted ? 1 : (ok ? nextS : kNextDefaultS) * 1000;
}

// Where vehicle v is drawn at nowMs: near-map pixel (*x, *y), and the track there pointed the way it goes (dx, dy;
// 0, 0 on a point-long piece). False when its route or stops are not in the pack.
bool transitPos(const TransitState& s, const Vehicle& v, uint32_t nowMs, int32_t* x, int32_t* y, int32_t* dx = nullptr,
                int32_t* dy = nullptr);
// Where aircraft v (kFree) is drawn at nowMs: its position when the bundle was true moved on along its track at its
// ground speed for at most kAirDrMs (no track: it stays), in near-map pixels (*x, *y). False when that is off the near
// map. The wide map's takeover (FlightPlan) does its own, finer dead reckoning; this is the map view's small glyph.
static constexpr uint32_t kAirDrMs = 120000;
bool transitAirPos(const TransitState& s, const Vehicle& v, uint32_t nowMs, int32_t* x, int32_t* y);
// Seconds left of departure d at nowMs (negative: gone).
int32_t transitLeftS(const TransitState& s, const Departure& d, uint32_t nowMs);
// A label's bitmap bytes before label id (the labels follow each other in the pack).
uint32_t transitLabelOff(const TransitState& s, uint8_t id);
// The text of label id when it is a bundle text, else nullptr.
const char* transitText(const TransitState& s, uint8_t id);
