#pragma once
#include <stdint.h>

// "Near aircraft" screen logic. Pure: the caller feeds
// each poll of the relay and calls step() every frame; no clock, no I/O, no allocation.
// Positions are metres east/north of home (int32). Angles are degrees, 0 = north, clockwise.

int16_t sinQ14(int32_t deg);   // sin(deg) * 16384, any deg
inline int16_t cosQ14(int32_t deg) { return sinQ14(deg + 90); }

// A relay row (distance d in 0.1 km, bearing b in degrees, both from the query point the relay rounded to
// 0.01 deg) as metres from home. (offE, offN): the rounded query point minus home, in metres.
void flightPolar(uint16_t dHm, int16_t bDeg, int32_t offE, int32_t offN, int32_t* e, int32_t* n);

// The approach line, fitted per site to recorded tracks. Never committed: with the airport known it gives
// home away. (e, n): the point on the line abeam home; hdg: the direction aircraft fly along it.
// none: the map file has no line; each aircraft's own track through home is its line, and onPath asks
// "low, and will pass within kNoPathCrossM of home" (the same along-track distances then apply).
struct FlightPath { int32_t e, n; int16_t hdg; bool none; };

static constexpr int32_t kAltNone = -1;   // altitude unknown or on the ground
// One aircraft of a poll. id: hex if known, else a hash of the callsign, 0 = neither. trk -1 = no track.
// route: the relay's "RKPC-RKSS" (ICAO or IATA, 3-4 each side, the nearest 3 rows only), "" when none.
struct FlightFix { uint32_t id; char call[9]; char route[11]; int32_t e, n; int32_t altFt; uint16_t gsKt; int16_t trk; };

// FNV-1a of the callsign (tools/flight_replay.cpp uses the same); 0 for "" (FlightFix: 0 = no id).
uint32_t flightCallId(const char* call);

enum class FlightMode : uint8_t { Clock, Preview, Flight };

struct FlightPlan {
  // Calibration knobs, chosen from a recording of real approaches; candidates for Settings fields.
  // On the path: within kHalfWidthM of the line, at or below kAltMaxFt, track within kTrkTolDeg of hdg.
  // Along the path (s, metres past the abeam point): Preview from -kPreviewM for one
  // that will be that high at its closest pass (passSeen). Flight while it is high enough above
  // the horizon to be worth looking up for (kInTan). Past abeam and not seen it only gets lower: dropped, never taken.
  static constexpr int32_t kNoPathCrossM = 3000;   // pathless: closest pass to home
  static constexpr int32_t kHalfWidthM = 1500, kAltMaxFt = 5000, kTrkTolDeg = 25;
  static constexpr int32_t kFarM = 34000;   // candidates are kept from this far back (the relay's whole map range)
  static constexpr int32_t kPreviewM = 16000;
  // The map window round home (flight_render.h: 240 x 190 px at 150 m/px, home at its centre), half width and half
  // height in metres, plus kViewMarginM (the icon's half size, 12 px): Flight ends when the drawn point leaves it.
  static constexpr int32_t kViewMarginM = 1800, kViewEM = 18000 + kViewMarginM, kViewNM = 14250 + kViewMarginM;
  // Seen from home: this many metres up per 1,000 m of ground distance. In from tan 6 deg, out under tan 5 deg.
  static constexpr int32_t kInTan = 105, kOutTan = 87;
  static constexpr uint32_t kMinShowMs = 30000;   // Flight stays at least this long (night aside)
  static constexpr uint32_t kStaleMs = 390000;    // no fix arrived for this long = gone: one missed 180 s poll (next fix at 360 s) + 30 s
  static constexpr uint32_t kCooldownMs = 15000;  // after Flight, Clock holds this long
  static constexpr uint32_t kBlendMs = 6000;      // a new fix's correction fades out over this
  static constexpr uint32_t kOldMs = 150000;       // a snapshot older than this (relay cache age) only updates a held target
  static constexpr uint32_t kMaxDrMs = 480000;    // dead reckoning stops this long after the fix was true (kStaleMs + up to 90 s relay age)
  // On the line, prediction slows by this (mm/s^2) down to kFinalKt: the recording's approaches go ~185 kt at -12 km to
  // ~140 kt past abeam. At 180 s polls this halves the p90 error and stops Flight ending early.
  static constexpr int32_t kDecelMms2 = 100, kFinalKt = 145;
  static constexpr int32_t kMatchM = 3000;        // a fix this close to the prediction is the same aircraft
  static constexpr uint32_t kTrailMs = 5000;      // one trail point per this
  static constexpr uint8_t kTrailN = 30;
  static constexpr uint8_t kCandN = 4;

  // On-path aircraft of the last poll that are not the target and still far back (kFarM): dead-reckoned every
  // frame and taken as the target the moment there is none, so the preview starts when the aircraft gets
  // kPreviewM away, not at the next poll. 4 x 48 B + 1 = 193 B of RAM. A poll replaces the whole list.
  struct Cand { FlightFix f; uint32_t fixMs, rxMs; };
  Cand cand[kCandN] = {};
  uint8_t candN = 0;

  FlightMode mode = FlightMode::Clock;
  bool started = false;
  bool has = false;     // a target is held (t is its last fix)
  bool gone = false;    // the last poll lost it, or it left the path
  FlightFix t{};   // fixMs: when t was true (arrival minus the relay age); rxMs: when it arrived
  uint32_t fixMs = 0, rxMs = 0, blendMs0 = 0, sinceMs = 0, clockSinceMs = 0, trailMs = 0;
  int32_t oE = 0, oN = 0;   // drawn minus new prediction when the last fix came; fades over kBlendMs
  uint8_t trailLen = 0, trailHead = 0;
  int16_t trailE[kTrailN] = {}, trailN[kTrailN] = {};   // decametres, ring; trailHead = next slot

  // A poll came back with these n aircraft (0 is fine). Same target: matched by id, else by distance to
  // its prediction. No target (or Clock/Preview lost it): takes the on-path aircraft with the highest rank().
  // In Flight the target, matched by id, is updated
  // even off the path; anything else that loses it sets 'gone'.
  // ageMs: how old the positions already were when they came (the relay's cache); they are dead-reckoned from
  // nowMs - ageMs, while stale and blending count from nowMs.
  // ageMs > kOldMs: only a matching fix updates the held target; no new target, no 'gone'.
  void onFix(const FlightFix* ac, uint8_t n, uint32_t nowMs, const FlightPath& p, uint32_t ageMs = 0);
  // Every frame. night: inside the night hours (settingsBacklight). Returns true when mode changed.
  // Clock -> Preview | Flight (not at night, kCooldownMs after the last Flight)
  // Preview -> Flight (seen) | Clock (past abeam and not seen, lost, stale, night; no longer to be seen: target kept)
  // In both, a candidate of a higher tier() replaces the target.
  // Flight -> Clock (night at once; once kMinShowMs is up: under kOutTan, drawn off the screen
  //   (onScreen), lost or stale); drops the target. Lost: a fresh poll without it (landed, or out of the relay's
  //   rows). Stale: no fix arrived for kStaleMs, so a target whose data stopped is not dead-reckoned on the screen
  //   for ever.
  bool step(uint32_t nowMs, bool night);
  // Drawn position now: last fix moved on for up to kMaxDrMs (along the line, slowing, when on it; else gs/track),
  // plus the fading correction.
  void pos(uint32_t nowMs, int32_t* e, int32_t* n) const;
  // Metres past the abeam point along the path (negative = still coming).
  int32_t along(int32_t e, int32_t n) const;
  int32_t alongTrk(int32_t e, int32_t n, int16_t trk) const;   // same, for an aircraft with this track (pathless)
  // (e, n) is drawn inside the map window, give or take kViewMarginM.
  static bool onScreen(int32_t e, int32_t n);
  // An aircraft over (e, n) at altFt is at least that high above the horizon, seen from home.
  static bool seen(int32_t e, int32_t n, int32_t altFt, int32_t tan = kInTan);
  // Aircraft i (0 the target, then the candidates) while it is still coming: *s = seconds until it is abeam home.
  // nullptr when there is none, it is lost or stale, past abeam, or has no speed.
  const FlightFix* coming(uint8_t i, uint32_t nowMs, int32_t* s) const;
  // f is low, on the line and flying along it.
  static bool onPath(const FlightFix& f, const FlightPath& p);
  // Trail point i, 0 = oldest, in metres.
  void trail(uint8_t i, int32_t* e, int32_t* n) const;
  void take(const FlightFix& f, uint32_t fixMs, uint32_t rxMs, uint32_t nowMs);   // f becomes the target
  void track(const FlightFix* ac, uint8_t n, uint32_t nowMs, const FlightPath& p, uint32_t ageMs);
  void collect(const FlightFix* ac, uint8_t n, uint32_t nowMs, const FlightPath& p, uint32_t ageMs);
  void promote(uint32_t nowMs);
  // f will be seen at its closest pass: abeam home, at the altitude it has now. False without a speed.
  bool passSeen(const FlightFix& f) const;
  // Which aircraft first: the seen ones (tier 2), those that will be (1), the others still coming (0); in each the
  // furthest along first: the metres past abeam + tier * 2 * kFarM.
  // kNever: further back than kFarM, or past abeam and not seen.
  static constexpr int32_t kNever = INT32_MIN;
  int32_t rank(const FlightFix& f, int32_t e, int32_t n) const;
  static int32_t tier(int32_t rank) { return rank < -kFarM ? -1 : (rank + kFarM) / (2 * kFarM); }

  FlightPath path{};   // copied by onFix; along() uses it
};
