#include <unity.h>
#include <string.h>
#include "flight_plan.h"

void setUp() {}
void tearDown() {}

// A made-up site: the line runs due north through a point 2 km east of home (abeam point (2000, 0)).
static const FlightPath kP = {2000, 0, 0};
using FP = FlightPlan;

// An aircraft on that line s metres past abeam, 140 kt north at 2,000 ft.
static FlightFix on(int32_t s, uint32_t id = 0x71aa64, int32_t alt = 2000, int16_t trk = 0, int32_t cross = 0) {
  FlightFix f = {};
  f.id = id; strcpy(f.call, "XUM2598"); f.e = 2000 + cross; f.n = s; f.altFt = alt; f.gsKt = 140; f.trk = trk;
  return f;
}
static FlightFix still(int32_t s, uint32_t id = 0x71aa64, int32_t alt = 2000) { FlightFix f = on(s, id, alt); f.gsKt = 0; return f; }
static FlightFix slow(int32_t s, uint32_t id = 0x71aa64, int32_t alt = 2000) { FlightFix f = on(s, id, alt); f.gsKt = 1; return f; }   // 0.5 m/s
// 2,000 ft = 609.6 m on that line, 2 km east of home: 6 deg up at 5,805 m = s of 5,450 m either way; 5 deg at 6,715 m.
static constexpr int32_t kInM = 5450, kOutM = 6715;

// Feeds one aircraft at now and steps.
static bool poll(FP& p, const FlightFix& f, uint32_t now, bool night = false) { p.onFix(&f, 1, now, kP); return p.step(now, night); }
static bool none(FP& p, uint32_t now) { p.onFix(nullptr, 0, now, kP); return p.step(now, false); }
// Same, then steps again once the correction has faded (a jump between still fixes is blended, not shown).
static bool settle(FP& p, const FlightFix& f, uint32_t now, bool night = false) {
  bool a = poll(p, f, now, night); bool b = p.step(now + FP::kBlendMs, night); return a || b;
}

void sin_table() {
  TEST_ASSERT_EQUAL_INT16(0, sinQ14(0));      TEST_ASSERT_EQUAL_INT16(16384, sinQ14(90));
  TEST_ASSERT_EQUAL_INT16(8192, sinQ14(30));  TEST_ASSERT_EQUAL_INT16(0, sinQ14(180));
  TEST_ASSERT_EQUAL_INT16(-16384, sinQ14(270)); TEST_ASSERT_EQUAL_INT16(-8192, sinQ14(-30));
  TEST_ASSERT_EQUAL_INT16(16384, cosQ14(720)); TEST_ASSERT_EQUAL_INT16(-16384, cosQ14(180));
}

void polar_from_relay_row() {
  int32_t e, n;
  flightPolar(50, 90, 0, 0, &e, &n);     TEST_ASSERT_EQUAL_INT32(5000, e); TEST_ASSERT_EQUAL_INT32(0, n);
  flightPolar(100, 180, 0, 0, &e, &n);   TEST_ASSERT_EQUAL_INT32(0, e);    TEST_ASSERT_EQUAL_INT32(-10000, n);
  flightPolar(0, 0, -300, 450, &e, &n);  TEST_ASSERT_EQUAL_INT32(-300, e); TEST_ASSERT_EQUAL_INT32(450, n);   // rounding offset
  flightPolar(20, 315, 0, 0, &e, &n);    TEST_ASSERT_EQUAL_INT32(-1414, e); TEST_ASSERT_EQUAL_INT32(1414, n);
}

// A relay data centre that is rarely asked hands out minutes-old rows (age 269 s). Such a snapshot may update a
// target already held, but never starts one and never ends one: it says nothing about what is there now.
void old_snapshot_does_not_acquire() {
  FP p; p.step(0, false);
  FlightFix f = still(-1000);
  p.onFix(&f, 1, 10000, kP, 269000);
  TEST_ASSERT_FALSE(p.has);
  TEST_ASSERT_FALSE(p.step(10000, false));
  TEST_ASSERT(p.mode == FlightMode::Clock);
  p.onFix(&f, 1, 20000, kP, 0);   // the same row, fresh, does start one
  TEST_ASSERT_TRUE(p.has);
}

void old_snapshot_does_not_drop_the_target() {
  FP p; p.step(0, false);
  FlightFix f = still(-1000);
  poll(p, f, 10000);
  TEST_ASSERT_TRUE(p.has);
  p.onFix(nullptr, 0, 20000, kP, 269000);   // old and empty: not "gone"
  TEST_ASSERT_TRUE(p.has);
  TEST_ASSERT_FALSE(p.gone);
  FlightFix far = on(-1000, 0x123456);      // old, a different aircraft: nothing changes
  p.onFix(&far, 1, 30000, kP, 269000);
  TEST_ASSERT_EQUAL_UINT32(0x71aa64, p.t.id);
}

// Candidates: an approach seen far back (-25 km, 180 kt = 92.6 m/s) is dead-reckoned every frame, so the preview and
// the entry come on time without another poll. On the line it slows by 0.1 m/s^2 to 145 kt (at 180 s): s at t seconds
// after the poll is -25000 + 92.6 t - 0.05 t^2, so Preview (-16 km) at 103 s and Flight (-5,450 m, 6 deg) at 240 s.
static FlightFix fast(int32_t s, uint32_t id = 0x71aa64) { FlightFix f = on(s, id); f.gsKt = 180; return f; }

// First second (ms) at which the plan is in `m`, stepping every second up to maxS; -1 = never.
static int32_t whenMode(FP& p, FlightMode m, uint32_t fromMs, uint32_t maxS) {
  for (uint32_t t = fromMs; t <= fromMs + maxS * 1000; t += 1000) { p.step(t, false); if (p.mode == m) return (int32_t)(t - fromMs); }
  return -1;
}

void far_candidate_enters_without_another_poll() {
  FP p; p.step(0, false);
  FlightFix f = fast(-25000);
  p.onFix(&f, 1, 1000, kP);
  int32_t pv = whenMode(p, FlightMode::Preview, 1000, 400);
  TEST_ASSERT_INT32_WITHIN(2000, 103000, pv);
  int32_t fl = whenMode(p, FlightMode::Flight, 1000 + (uint32_t)pv, 400);
  TEST_ASSERT_INT32_WITHIN(2000, 240000, pv + fl);
}

// Two devices, same aircraft, polls 90 s apart: both go to Flight at the same moment (to the second).
void poll_phase_does_not_move_the_entry() {
  FP a, b; a.step(0, false); b.step(0, false);
  // What each sees at its own poll: a at 0 s; b at 103 s, by then at -16 km and slowed to 160 kt (82.3 m/s).
  FlightFix fa = fast(-25000), fb = fast(-16000);
  fb.gsKt = 160;
  a.onFix(&fa, 1, 0, kP);
  int32_t ta = whenMode(a, FlightMode::Flight, 0, 400);
  b.onFix(&fb, 1, 103000, kP);
  int32_t tb = 103000 + whenMode(b, FlightMode::Flight, 103000, 400);
  TEST_ASSERT_INT32_WITHIN(1000, ta, tb);   // steps are 1 s; the same second or the next
}

void candidates_are_replaced_by_each_poll_and_capped() {
  FP p; p.step(0, false);
  FlightFix six[6];
  for (int i = 0; i < 6; i++) six[i] = fast(-30000 + 1000 * i, 0x100 + i);
  p.onFix(six, 6, 0, kP);
  TEST_ASSERT_TRUE(p.has);                      // the one furthest along became the target
  TEST_ASSERT_EQUAL_UINT32(0x105, p.t.id);
  TEST_ASSERT_EQUAL_UINT8(FP::kCandN, p.candN);
  TEST_ASSERT_EQUAL_UINT32(0x104, p.cand[0].f.id);   // nearest the airport first
  TEST_ASSERT_EQUAL_UINT32(0x101, p.cand[3].f.id);
  p.onFix(nullptr, 0, 10000, kP);               // a poll with none of them: they are gone
  TEST_ASSERT_EQUAL_UINT8(0, p.candN);
}

void next_candidate_follows_the_first() {
  FP p; p.step(0, false);
  FlightFix two[2] = {fast(-12000, 0x1), fast(-30000, 0x2)};
  p.onFix(two, 2, 0, kP);
  TEST_ASSERT_EQUAL_UINT32(0x1, p.t.id);
  int32_t exitS = whenMode(p, FlightMode::Flight, 0, 200);
  TEST_ASSERT_GREATER_OR_EQUAL(0, exitS);
  uint32_t t = (uint32_t)exitS;
  while (p.mode != FlightMode::Clock && t < 400000) { t += 1000; p.step(t, false); }   // first one leaves, no poll
  for (; t < 600000 && !(p.has && p.t.id == 0x2); t += 1000) p.step(t, false);
  TEST_ASSERT_TRUE(p.has);
  TEST_ASSERT_EQUAL_UINT32(0x2, p.t.id);        // taken from the list, not from a poll
}

void first_step_latches_clock() {
  FP p; TEST_ASSERT_FALSE(p.step(1000, false));
  TEST_ASSERT(p.mode == FlightMode::Clock); TEST_ASSERT_TRUE(p.started); TEST_ASSERT_FALSE(p.has);
}

// The point of the path rule: an aircraft right over home but high, crossing, or off the line never counts.
void on_path_rules() {
  TEST_ASSERT_TRUE(FP::onPath(on(0), kP));
  TEST_ASSERT_TRUE(FP::onPath(on(0, 1, FP::kAltMaxFt), kP));
  TEST_ASSERT_FALSE(FP::onPath(on(0, 1, FP::kAltMaxFt + 1), kP));
  TEST_ASSERT_FALSE(FP::onPath(on(0, 1, kAltNone), kP));
  TEST_ASSERT_TRUE(FP::onPath(on(0, 1, 2000, 0, FP::kHalfWidthM), kP));
  TEST_ASSERT_FALSE(FP::onPath(on(0, 1, 2000, 0, -FP::kHalfWidthM - 1), kP));
  TEST_ASSERT_TRUE(FP::onPath(on(0, 1, 2000, 360 - FP::kTrkTolDeg), kP));     // wraps through north
  TEST_ASSERT_FALSE(FP::onPath(on(0, 1, 2000, 360 - FP::kTrkTolDeg - 1), kP));
  TEST_ASSERT_FALSE(FP::onPath(on(0, 1, 2000, 180), kP));                       // departing the other way
  TEST_ASSERT_FALSE(FP::onPath(on(0, 1, 2000, -1), kP));                        // no track
  FlightFix over = on(0, 1, 9000); over.e = 0; over.n = 0;                    // straight over home, high
  FP p; p.step(0, false); TEST_ASSERT_FALSE(poll(p, over, 1000)); TEST_ASSERT_FALSE(p.has);
}

void preview_then_flight_at_boundaries() {
  FP p; p.step(0, false);
  TEST_ASSERT_FALSE(poll(p, slow(-FP::kPreviewM - 1), 1000)); TEST_ASSERT(p.mode == FlightMode::Clock);   // held, not shown yet
  TEST_ASSERT_TRUE(settle(p, slow(-FP::kPreviewM), 2000));    TEST_ASSERT(p.mode == FlightMode::Preview);   // the held one, moved up by a metre
  FP q; q.step(0, false);
  TEST_ASSERT_TRUE(poll(q, slow(-kInM - 1), 10000)); TEST_ASSERT(q.mode == FlightMode::Preview);
  TEST_ASSERT_TRUE(settle(p, still(-kInM), 20000));      TEST_ASSERT(p.mode == FlightMode::Flight);
}

void straight_to_flight_inside_enter() {
  FP p; p.step(0, false);
  TEST_ASSERT_TRUE(poll(p, still(-1000), 1000)); TEST_ASSERT(p.mode == FlightMode::Flight);
  TEST_ASSERT_EQUAL_UINT32(1000, p.sinceMs);
}

// 140 kt north for 60 s: 140 * 0.514444 * 60 = 4321 m.
void dead_reckoning_moves_with_gs_and_track() {
  FP p; p.step(0, false); poll(p, on(-12000), 1000);
  int32_t e, n; p.pos(61000, &e, &n);
  TEST_ASSERT_EQUAL_INT32(2000, e); TEST_ASSERT_INT32_WITHIN(1, -12000 + 4321, n);
  p.pos(1000 + FP::kMaxDrMs + 50000, &e, &n);                                   // held after kMaxDrMs
  TEST_ASSERT_INT32_WITHIN(1, -12000 + 34570, n);                               // 480 s worth: 140 * 0.514444 * 480
  FP q; q.t = on(-12000); q.t.trk = 90;                                         // set directly: off this path
  q.pos(10000, &e, &n); TEST_ASSERT_INT32_WITHIN(1, 2000 + 720, e); TEST_ASSERT_EQUAL_INT32(-12000, n);
}

// On the line the prediction follows the line, not the reported track, and slows by kDecelMms2 to kFinalKt:
// 180 kt = 92.599 m/s, 145 kt = 74.594 m/s reached after 180.05 s (15,051 m), then constant.
void on_line_prediction_follows_the_line_and_slows() {
  FP p; p.step(0, false);
  FlightFix f = fast(-30000); f.trk = 10;   // 10 deg off the line, still on the path
  p.onFix(&f, 1, 0, kP);
  int32_t e, n; p.pos(60000, &e, &n);
  TEST_ASSERT_EQUAL_INT32(2000, e);                        // stays on the line
  TEST_ASSERT_INT32_WITHIN(2, -30000 + 5376, n);           // 92.599 * 60 - 0.1 * 60^2 / 2
  p.pos(FP::kMaxDrMs, &e, &n);
  TEST_ASSERT_INT32_WITHIN(3, -30000 + 15051 + 22375, n);  // + 74.594 * 299.95
  FlightFix slow = on(-30000);                             // 140 kt, under kFinalKt: no slowing
  FP q; q.step(0, false); q.onFix(&slow, 1, 0, kP); q.pos(60000, &e, &n);
  TEST_ASSERT_INT32_WITHIN(1, -30000 + 4321, n);
}

// A late fix 600 m behind the prediction: the drawn point does not jump, then converges in kBlendMs.
void new_fix_blends_without_jump() {
  FP p; p.step(0, false); poll(p, on(-12000), 0);
  int32_t e0, n0, e1, n1;
  p.pos(60000, &e0, &n0);
  FlightFix late = on(n0 - 600); poll(p, late, 60000);
  p.pos(60000, &e1, &n1);
  TEST_ASSERT_EQUAL_INT32(e0, e1); TEST_ASSERT_EQUAL_INT32(n0, n1);
  p.pos(60000 + FP::kBlendMs / 2, &e1, &n1);   // halfway: 300 m of the 600 m correction left
  TEST_ASSERT_INT32_WITHIN(2, late.n + 300 + 72 * (FP::kBlendMs / 2) / 1000, n1);
  p.pos(60000 + FP::kBlendMs, &e1, &n1);
  TEST_ASSERT_INT32_WITHIN(2, late.n + 72 * FP::kBlendMs / 1000, n1);
}

// The rule: worth looking up for. In from 6 deg above the horizon, out under 5 deg, whatever the map window still shows.
void seen_is_an_angle_above_the_horizon() {
  TEST_ASSERT_TRUE(FP::seen(5805, 0, 2000));    TEST_ASSERT_FALSE(FP::seen(5806, 0, 2000));   // 609.6 m * 1000 / 105
  TEST_ASSERT_TRUE(FP::seen(-3000, -4000, 2000));
  TEST_ASSERT_TRUE(FP::seen(7006, 0, 2000, FP::kOutTan)); TEST_ASSERT_FALSE(FP::seen(7007, 0, 2000, FP::kOutTan));
  TEST_ASSERT_TRUE(FP::seen(0, 0, 100));
  TEST_ASSERT_FALSE(FP::seen(0, 0, kAltNone));                                // on the ground or unknown
  TEST_ASSERT_TRUE(FP::seen(100000, 100000, 60000)); TEST_ASSERT_FALSE(FP::seen(200000, 200000, 60000));   // no overflow
}

void flight_lasts_while_seen() {
  FP p; p.step(0, false); poll(p, still(0), 0);
  TEST_ASSERT(p.mode == FlightMode::Flight);
  TEST_ASSERT_FALSE(settle(p, still(kOutM), 60000)); TEST_ASSERT(p.mode == FlightMode::Flight);
  TEST_ASSERT_TRUE(FP::onScreen(2000, kOutM + 1));                              // still on the map, but too low to see
  TEST_ASSERT_TRUE(settle(p, still(kOutM + 1), 120000)); TEST_ASSERT(p.mode == FlightMode::Clock);
  TEST_ASSERT_FALSE(poll(p, still(kOutM + 1), 180000)); TEST_ASSERT_FALSE(p.has);   // going away: not taken again
}

// The last altitude counts: the same place, higher up, is seen.
void altitude_decides() {
  FP p; p.step(0, false);
  TEST_ASSERT_TRUE(poll(p, slow(-10000, 1, 3000), 0)); TEST_ASSERT(p.mode == FlightMode::Preview);   // 5.1 deg
  TEST_ASSERT_TRUE(poll(p, slow(-10000, 1, 4000), 60000)); TEST_ASSERT(p.mode == FlightMode::Flight);   // 6.8 deg
}

// An aircraft too low to be seen never keeps one that is seen off the screen: in one poll, or held since an earlier one.
void a_seen_aircraft_comes_first() {
  FlightFix two[2] = {still(-1000, 1, 300), still(-4000, 2)};                   // 1 is further along, 2.3 deg up
  FP p; p.step(0, false); p.onFix(two, 2, 0, kP);
  TEST_ASSERT_TRUE(p.step(0, false)); TEST_ASSERT(p.mode == FlightMode::Flight); TEST_ASSERT_EQUAL_UINT32(2, p.t.id);
  FP q; q.step(0, false); poll(q, two[0], 0);
  TEST_ASSERT(q.mode == FlightMode::Clock); TEST_ASSERT_EQUAL_UINT32(1, q.t.id);
  q.onFix(two, 2, 60000, kP);
  TEST_ASSERT_TRUE(q.step(60000, false)); TEST_ASSERT(q.mode == FlightMode::Flight); TEST_ASSERT_EQUAL_UINT32(2, q.t.id);
  TEST_ASSERT_EQUAL_UINT8(1, q.candN); TEST_ASSERT_EQUAL_UINT32(1, q.cand[0].f.id);   // the other one waits
  // Without a poll: 2 flies into view while 1 is held.
  FlightFix far[2] = {slow(-2500, 1, 1000), on(-12000, 2)};                     // 1 will be seen too, much later
  FP r; r.step(0, false); r.onFix(far, 2, 0, kP); r.step(0, false);
  TEST_ASSERT_EQUAL_UINT32(1, r.t.id);
  TEST_ASSERT_INT32_WITHIN(2000, 91000, whenMode(r, FlightMode::Flight, 0, 200));   // (12000 - 5450) / 72.02
  TEST_ASSERT_EQUAL_UINT32(2, r.t.id);
}

// The strip is only for one that will be worth looking up for at its closest pass (2 km east of home on this line, at
// the altitude it has now: 6 deg from 689 ft). A lower one is still counted down for the board.
void strip_only_for_one_that_will_be_seen() {
  FP lo; lo.step(0, false); poll(lo, on(-10000, 1, 500), 0);                    // 4.4 deg at best
  TEST_ASSERT(lo.mode == FlightMode::Clock);
  int32_t s = 0;
  TEST_ASSERT_NOT_NULL(lo.coming(0, 0, &s)); TEST_ASSERT_INT32_WITHIN(1, 138, s);
  TEST_ASSERT_EQUAL_INT32(-1, whenMode(lo, FlightMode::Preview, 0, 200));
  TEST_ASSERT_FALSE(lo.has);                                                    // past: dropped
  FP hi; hi.step(0, false); TEST_ASSERT_TRUE(poll(hi, on(-10000, 1, 2000), 0));
  TEST_ASSERT(hi.mode == FlightMode::Preview);
  TEST_ASSERT_TRUE(whenMode(hi, FlightMode::Flight, 0, 200) > 0);
  FP a, b; a.step(0, false); b.step(0, false);
  poll(a, on(-10000, 1, 688), 0); TEST_ASSERT(a.mode == FlightMode::Clock);
  poll(b, on(-10000, 1, 689), 0); TEST_ASSERT(b.mode == FlightMode::Preview);
  FP still0; still0.step(0, false); poll(still0, still(-10000), 0);              // no speed: nothing to predict
  TEST_ASSERT(still0.mode == FlightMode::Clock);
}

// A low one ahead does not keep the strip from one behind it, and one that comes down too low loses the strip only.
void strip_skips_the_low_one() {
  FlightFix two[2] = {on(-5000, 1, 500), on(-12000, 2)};
  FP p; p.step(0, false); p.onFix(two, 2, 0, kP); p.step(0, false);
  TEST_ASSERT(p.mode == FlightMode::Preview); TEST_ASSERT_EQUAL_UINT32(2, p.t.id);
  FP q; q.step(0, false); poll(q, two[0], 0); q.onFix(two, 2, 1000, kP); q.step(1000, false);   // 1 was held already
  TEST_ASSERT(q.mode == FlightMode::Preview); TEST_ASSERT_EQUAL_UINT32(2, q.t.id);
  FP r; r.step(0, false); poll(r, slow(-10000), 0); TEST_ASSERT(r.mode == FlightMode::Preview);
  TEST_ASSERT_TRUE(poll(r, slow(-9900, 0x71aa64, 500), 60000)); TEST_ASSERT(r.mode == FlightMode::Clock);
  int32_t s; TEST_ASSERT_NOT_NULL(r.coming(0, 60000, &s));
}

// The strip's aircraft comes down too low and the next one takes over 32 km out: no strip until that one is 16 km away.
void strip_goes_when_the_next_one_is_far() {
  FP p; p.step(0, false);
  FlightFix a[2] = {on(-10000, 1), on(-33000, 2)}, b[2] = {on(-9000, 1, 500), on(-32000, 2)};
  p.onFix(a, 2, 0, kP); p.step(0, false);
  TEST_ASSERT(p.mode == FlightMode::Preview); TEST_ASSERT_EQUAL_UINT32(1, p.t.id);
  p.onFix(b, 2, 15000, kP); p.step(15000, false);
  TEST_ASSERT_EQUAL_UINT32(2, p.t.id); TEST_ASSERT(p.mode == FlightMode::Clock);
  TEST_ASSERT_INT32_WITHIN(2000, 222000, whenMode(p, FlightMode::Preview, 15000, 300));   // 16000 / 72.02
}

// The strip has just come up at 16 km and the next fix is 600 m behind the prediction: it stays up, no blink.
void strip_does_not_blink_at_its_start() {
  FP p; p.step(0, false); poll(p, on(-16100), 0);
  int32_t t = whenMode(p, FlightMode::Preview, 0, 10);
  TEST_ASSERT_TRUE(t > 0);
  FlightFix late = on(-16100 + 72 * t / 1000 - 600);
  p.onFix(&late, 1, (uint32_t)t, kP);
  for (uint32_t ms = (uint32_t)t; ms <= 60000; ms += 50) { p.step(ms, false); TEST_ASSERT(p.mode == FlightMode::Preview); }
}

// Full of low ones further along: the list still keeps the one that is seen.
void the_list_keeps_the_seen_one() {
  FlightFix ac[7];
  for (int i = 0; i < 6; i++) ac[i] = still(-1000 - 100 * i, 0x10 + i, 300);
  ac[6] = still(-4000, 2);
  FP p; p.step(0, false); poll(p, ac[0], 0);
  p.onFix(ac, 7, 60000, kP); p.step(60000, false);
  TEST_ASSERT_EQUAL_UINT32(2, p.t.id); TEST_ASSERT(p.mode == FlightMode::Flight);
}

// What the board shows: each aircraft held or waiting, seconds until its closest pass (140 kt = 72.02 m/s).
void coming_counts_down_to_the_closest_pass() {
  FP p; p.step(0, false);
  int32_t s = 0;
  for (uint8_t i = 0; i <= FP::kCandN; i++) TEST_ASSERT_NULL(p.coming(i, 0, &s));
  FlightFix two[2] = {on(-12000, 1), on(-30000, 2)};
  p.onFix(two, 2, 5500, kP);
  const FlightFix* f = p.coming(0, 5000, &s);                                   // a frame's whole second before the poll
  TEST_ASSERT_NOT_NULL(f); TEST_ASSERT_EQUAL_UINT32(1, f->id); TEST_ASSERT_INT32_WITHIN(1, 166, s);
  f = p.coming(0, 65500, &s); TEST_ASSERT_NOT_NULL(f); TEST_ASSERT_INT32_WITHIN(1, 106, s);
  f = p.coming(1, 5500, &s); TEST_ASSERT_NOT_NULL(f); TEST_ASSERT_EQUAL_UINT32(2, f->id); TEST_ASSERT_INT32_WITHIN(1, 416, s);
  TEST_ASSERT_NULL(p.coming(2, 5500, &s));
  TEST_ASSERT_NULL(p.coming(0, 5500 + 200000, &s));                             // past
  TEST_ASSERT_NULL(p.coming(1, 5500 + FP::kStaleMs, &s));
  FP q; q.step(0, false); poll(q, still(-1000), 0);
  TEST_ASSERT_NULL(q.coming(0, 0, &s));                                          // no speed: no time
  none(q, 1000); TEST_ASSERT_TRUE(q.gone); TEST_ASSERT_NULL(q.coming(0, 1000, &s));
}

// Past abeam an approach turns, descends or drifts off the 1.5 km path while still on the screen. The same
// aircraft (same id) keeps being followed in Flight instead of counting as lost.
void flight_follows_its_aircraft_off_the_path() {
  FP p; p.step(0, false); poll(p, still(0), 0);
  FlightFix turned = still(3000); turned.trk = 60; turned.e = 5000;     // off the line, turned away
  p.onFix(&turned, 1, 60000, kP); p.step(60000, false);
  TEST_ASSERT_FALSE(p.gone); TEST_ASSERT_EQUAL_INT32(5000, p.t.e); TEST_ASSERT(p.mode == FlightMode::Flight);
  FlightFix other = turned; other.id = 0x123456;                         // another aircraft off the path: not it
  p.onFix(&other, 1, 120000, kP);
  TEST_ASSERT_TRUE(p.gone);
}

// Followed off the path, the same aircraft can climb away and stay 5 deg up far off the map: no empty map for it.
void flight_leaves_when_off_the_map() {
  FP p; p.step(0, false); poll(p, still(0), 0);
  FlightFix up = still(-(FP::kViewNM + 1), 0x71aa64, 12000); up.trk = 180;
  TEST_ASSERT_TRUE(FP::seen(up.e, up.n, up.altFt));
  TEST_ASSERT_TRUE(settle(p, up, 60000)); TEST_ASSERT(p.mode == FlightMode::Clock);
}

// A line far from home: aircraft on it are never seen, so neither the strip nor Flight comes.
void far_line_never_takes_the_screen() {
  const FlightPath far = {FP::kViewEM + 2000, 0, 0};
  FP p; p.step(0, false);
  FlightFix f = on(-6000); f.e = far.e;
  p.onFix(&f, 1, 0, far); p.step(0, false);
  TEST_ASSERT_TRUE(p.has);
  for (uint32_t t = 0; t <= 200000; t += 1000) { p.step(t, false); TEST_ASSERT(p.mode == FlightMode::Clock); }
}

void flight_holds_min_show_then_leaves() {
  FP p; p.step(0, false); poll(p, still(0), 0);
  TEST_ASSERT(p.mode == FlightMode::Flight);
  TEST_ASSERT_FALSE(settle(p, still(FP::kViewNM + 1), FP::kMinShowMs - FP::kBlendMs - 1));   // out of sight but too soon
  TEST_ASSERT(p.mode == FlightMode::Flight);
  TEST_ASSERT_TRUE(p.step(FP::kMinShowMs, false));
  TEST_ASSERT(p.mode == FlightMode::Clock); TEST_ASSERT_FALSE(p.has);
  TEST_ASSERT_EQUAL_UINT32(FP::kMinShowMs, p.clockSinceMs);
}

void hysteresis_band_holds() {
  FP p; p.step(0, false); poll(p, still(-kInM), 0);
  TEST_ASSERT_FALSE(settle(p, still(kInM + 1000), 100000)); TEST_ASSERT(p.mode == FlightMode::Flight);
  TEST_ASSERT_FALSE(settle(p, still(-kInM - 500), 160000)); TEST_ASSERT(p.mode == FlightMode::Flight);  // backing off a bit
}

void lost_from_poll_leaves_after_min_show() {
  FP p; p.step(0, false); poll(p, still(0), 0);
  TEST_ASSERT_FALSE(none(p, 20000)); TEST_ASSERT_TRUE(p.gone); TEST_ASSERT(p.mode == FlightMode::Flight);
  TEST_ASSERT_TRUE(p.step(FP::kMinShowMs, false)); TEST_ASSERT(p.mode == FlightMode::Clock);
}

void stale_after_missed_polls() {
  FP p; p.step(0, false); poll(p, still(0), 0);
  TEST_ASSERT_FALSE(p.step(FP::kStaleMs - 1, false)); TEST_ASSERT(p.mode == FlightMode::Flight);   // one or two failed polls
  TEST_ASSERT_TRUE(p.step(FP::kStaleMs, false));      TEST_ASSERT(p.mode == FlightMode::Clock);
}

void preview_lost_goes_back_to_clock() {
  FP p; p.step(0, false); poll(p, slow(-10000), 0);
  TEST_ASSERT(p.mode == FlightMode::Preview);
  FlightFix up = slow(-9000); up.altFt = FP::kAltMaxFt + 500;                    // climbed off the path (go-around)
  TEST_ASSERT_TRUE(poll(p, up, 60000)); TEST_ASSERT(p.mode == FlightMode::Clock); TEST_ASSERT_FALSE(p.has);
}

void cooldown_after_flight() {
  FP p; p.step(0, false); poll(p, still(0), 0);
  p.step(FP::kStaleMs, false); TEST_ASSERT(p.mode == FlightMode::Clock);           // stale: left at kStaleMs
  uint32_t t = FP::kStaleMs + 1000;
  TEST_ASSERT_FALSE(poll(p, still(-2000, 2), t)); TEST_ASSERT(p.mode == FlightMode::Clock); TEST_ASSERT_TRUE(p.has);
  TEST_ASSERT_FALSE(p.step(FP::kStaleMs + FP::kCooldownMs - 1, false));
  TEST_ASSERT_TRUE(p.step(FP::kStaleMs + FP::kCooldownMs, false)); TEST_ASSERT(p.mode == FlightMode::Flight);
}

void other_aircraft_does_not_steal() {
  FP p; p.step(0, false); poll(p, still(-3000), 0);
  FlightFix two[2] = {still(-3000), still(500, 0x123456)};
  p.onFix(two, 2, 60000, kP); p.step(60000, false);
  TEST_ASSERT_EQUAL_HEX32(0x71aa64, p.t.id);
  FlightFix swap[2] = {still(500, 0x123456), still(-2500)};                      // id wins over order and distance
  p.onFix(swap, 2, 120000, kP);
  TEST_ASSERT_EQUAL_HEX32(0x71aa64, p.t.id); TEST_ASSERT_EQUAL_INT32(-2500, p.t.n);
}

// The relay names the route only for its nearest 3: a later fix without one keeps the one the target had.
void route_survives_a_fix_without_it() {
  FP p; p.step(0, false);
  FlightFix f = still(-3000); strcpy(f.route, "RKPC-RKSS");
  poll(p, f, 0);
  FlightFix g = still(-2900); poll(p, g, 60000);
  TEST_ASSERT_EQUAL_INT32(-2900, p.t.n); TEST_ASSERT_EQUAL_STRING("RKPC-RKSS", p.t.route);
  strcpy(g.route, "RKPK-RKSS"); poll(p, g, 120000);
  TEST_ASSERT_EQUAL_STRING("RKPK-RKSS", p.t.route);
}

void picks_the_one_furthest_along() {
  FP p; p.step(0, false);
  FlightFix two[2] = {still(-12000, 1), still(-5000, 2)};
  p.onFix(two, 2, 0, kP); p.step(0, false);
  TEST_ASSERT_EQUAL_UINT32(2, p.t.id); TEST_ASSERT(p.mode == FlightMode::Flight);
  FP q; q.step(0, false); TEST_ASSERT_FALSE(poll(q, still(kInM + 1, 3), 0)); TEST_ASSERT_FALSE(q.has);   // past and out of sight
  TEST_ASSERT_TRUE(poll(q, still(kInM, 3), 60000)); TEST_ASSERT(q.mode == FlightMode::Flight);           // past, still seen
}

void no_id_matches_by_distance() {
  FP p; p.step(0, false); poll(p, on(-5000, 0), 0);
  TEST_ASSERT(p.mode == FlightMode::Flight);
  FlightFix next = on(-5000 + 4321 + 400, 0);                                    // 400 m off the prediction
  p.onFix(&next, 1, 60000, kP);
  TEST_ASSERT_FALSE(p.gone); TEST_ASSERT_EQUAL_INT32(next.n, p.t.n);
  FlightFix far = on(next.n + 4321 + FP::kMatchM + 1000, 0);
  p.onFix(&far, 1, 120000, kP);
  TEST_ASSERT_TRUE(p.gone);                                                        // Flight: lost, not swapped
}

// Both ids known and different: another aircraft right at the prediction is not the target.
void other_id_at_the_prediction_is_not_the_target() {
  FP p; p.step(0, false); poll(p, still(-5000, 0x71aa64), 0);
  TEST_ASSERT(p.mode == FlightMode::Flight);
  FlightFix other = still(-5000, 0x71bb00);
  p.onFix(&other, 1, 60000, kP);
  TEST_ASSERT_TRUE(p.gone); TEST_ASSERT_EQUAL_HEX32(0x71aa64, p.t.id);
}

// The relay may answer from its cache: a fix ageMs old. It counts from when it was true, not when it came.
// 140 kt = 72.02 m/s; 89 s = 6,410 m.
void aged_fix_is_dead_reckoned_from_its_own_time() {
  FP p; p.step(0, false);
  FlightFix f = on(-12000);
  p.onFix(&f, 1, 100000, kP, 89000);
  int32_t e, n; p.pos(100000, &e, &n);
  TEST_ASSERT_INT32_WITHIN(2, -12000 + 6410, n);
}

void aged_fix_after_a_fresh_one_does_not_jump_and_ends_true() {
  FP p; p.step(0, false);
  FlightFix a = on(-16000);                       // true at t = 0
  p.onFix(&a, 1, 0, kP); p.step(0, false);
  // At t = 90 s the relay answers from a cache filled at t = 1 s: where the aircraft was then.
  FlightFix b = on(-16000 + 72);
  int32_t e0, n0, e1, n1;
  p.pos(90000, &e0, &n0);
  p.onFix(&b, 1, 90000, kP, 89000);
  p.pos(90000, &e1, &n1);
  TEST_ASSERT_INT32_WITHIN(1, n0, n1);           // no jump at the fix
  p.pos(90000 + FP::kBlendMs, &e1, &n1);
  TEST_ASSERT_INT32_WITHIN(3, -16000 + 72 + 6410 + 432, n1);   // true position at 96 s: fix + 95 s of 140 kt
  // A fresh answer next: still continuous.
  FlightFix c = on(-16000 + 12964);               // true at t = 180 s
  p.pos(180000, &e0, &n0);
  p.onFix(&c, 1, 180000, kP, 0);
  p.pos(180000, &e1, &n1);
  TEST_ASSERT_INT32_WITHIN(1, n0, n1);
  TEST_ASSERT_TRUE(p.has && !p.gone);
}

// Gone counts from when a fix arrived, not from how old it was: an 89 s old fix plus one missed poll is
// still held (the next poll is due 360 s after the last one arrived).
void stale_counts_from_arrival() {
  FP p; p.step(0, false);
  FlightFix f = still(-5000);
  p.onFix(&f, 1, 0, kP, 89000); p.step(0, false);
  TEST_ASSERT(p.mode == FlightMode::Flight);
  p.step(360000, false);
  TEST_ASSERT_TRUE(p.has);
  TEST_ASSERT(p.mode == FlightMode::Flight);
}

void millis_wrap() {
  FP p; uint32_t t0 = 0xFFFFFFF0u;
  p.step(t0, false); poll(p, still(0), t0);
  TEST_ASSERT(p.mode == FlightMode::Flight);
  TEST_ASSERT_FALSE(p.step(t0 + FP::kMinShowMs - 1, false));
  none(p, t0 + 100);
  TEST_ASSERT_TRUE(p.step(t0 + FP::kMinShowMs, false)); TEST_ASSERT(p.mode == FlightMode::Clock);
}

void night_never_switches_and_ends_flight() {
  FP p; p.step(0, false);
  TEST_ASSERT_FALSE(poll(p, still(-10000), 0, true)); TEST_ASSERT(p.mode == FlightMode::Clock);
  TEST_ASSERT_FALSE(poll(p, still(0), 1000, true));   TEST_ASSERT(p.mode == FlightMode::Clock);
  TEST_ASSERT_TRUE(settle(p, still(0), 2000, false)); TEST_ASSERT(p.mode == FlightMode::Flight);   // night over
  TEST_ASSERT_TRUE(p.step(9000, true));               TEST_ASSERT(p.mode == FlightMode::Clock);    // no min show at night
}

void trail_every_5s_capped() {
  FP p; p.step(0, false); poll(p, on(-15000), 0);
  TEST_ASSERT_EQUAL_UINT8(1, p.trailLen);
  for (uint32_t t = 1000; t <= 4000; t += 1000) p.step(t, false);
  TEST_ASSERT_EQUAL_UINT8(1, p.trailLen);
  p.step(5000, false); TEST_ASSERT_EQUAL_UINT8(2, p.trailLen);
  int32_t e, n; p.trail(1, &e, &n); TEST_ASSERT_INT32_WITHIN(10, -15000 + 360, n);
  for (uint32_t t = 10000; t <= 400000; t += 5000) p.step(t, false);
  TEST_ASSERT_EQUAL_UINT8(FP::kTrailN, p.trailLen);
  int32_t e0, n0, e1, n1; p.trail(0, &e0, &n0); p.trail(FP::kTrailN - 1, &e1, &n1);
  TEST_ASSERT_TRUE(n1 > n0);                                                      // oldest first
  FP q; q.step(0, false); poll(q, on(-15000), 0); q.step(5000, false);
  q.has = false; poll(q, on(-14000, 9), 6000);                                    // new target: trail restarts
  TEST_ASSERT_EQUAL_UINT8(1, q.trailLen);
}

// No approach line in the map file: the aircraft's own track is the line, through home. Low, within
// kNoPathCrossM of passing over home, coming closer: same rules along its track.
static const FlightPath kNone = {0, 0, 0, true};
static FlightFix toward(int32_t e, int32_t n, int16_t trk, int32_t alt = 2000) {
  FlightFix f = {}; f.id = 7; strcpy(f.call, "ABC1"); f.e = e; f.n = n; f.altFt = alt; f.gsKt = 1; f.trk = trk;
  return f;
}
static void pollNone(FP& p, const FlightFix& f, uint32_t now) { p.onFix(&f, 1, now, kNone); p.step(now, false); p.step(now + FP::kBlendMs, false); }

void no_path_coming_toward_home() {
  FP p;
  pollNone(p, toward(0, -12000, 0), 0);                 // 12 km south, flying north: Preview
  TEST_ASSERT_EQUAL(FlightMode::Preview, p.mode);
  pollNone(p, toward(1000, -5000, 0), 60000);           // 5 km out, passing 1 km east of home: Flight
  TEST_ASSERT_EQUAL(FlightMode::Flight, p.mode);
  pollNone(p, toward(1000, 6000, 0), 120000);           // 6 km past home: 5.7 deg up, still seen
  TEST_ASSERT_EQUAL(FlightMode::Flight, p.mode);
  pollNone(p, toward(1000, 17000, 0), 180000);          // 17 km past: out (kMinShowMs is up)
  TEST_ASSERT_EQUAL(FlightMode::Clock, p.mode);
}

void no_path_ignores_away_high_and_wide() {
  FP p;
  pollNone(p, toward(0, -12000, 180), 0);               // flying away from home
  TEST_ASSERT_EQUAL(FlightMode::Clock, p.mode); TEST_ASSERT_FALSE(p.has);
  pollNone(p, toward(0, -6000, 0, 20000), 60000);       // above kAltMaxFt
  TEST_ASSERT_EQUAL(FlightMode::Clock, p.mode);
  pollNone(p, toward(4000, -6000, 0), 120000);          // will pass 4 km off home (> kNoPathCrossM)
  TEST_ASSERT_EQUAL(FlightMode::Clock, p.mode);
  pollNone(p, toward(0, -6000, -1), 180000);            // no track: cannot tell coming from going
  TEST_ASSERT_EQUAL(FlightMode::Clock, p.mode);
  pollNone(p, toward(-2000, -2000, 45), 240000);        // diagonal, straight at home: taken
  TEST_ASSERT_EQUAL(FlightMode::Flight, p.mode);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(sin_table);
  RUN_TEST(polar_from_relay_row);
  RUN_TEST(first_step_latches_clock);
  RUN_TEST(on_path_rules);
  RUN_TEST(preview_then_flight_at_boundaries);
  RUN_TEST(straight_to_flight_inside_enter);
  RUN_TEST(dead_reckoning_moves_with_gs_and_track);
  RUN_TEST(on_line_prediction_follows_the_line_and_slows);
  RUN_TEST(new_fix_blends_without_jump);
  RUN_TEST(flight_holds_min_show_then_leaves);
  RUN_TEST(seen_is_an_angle_above_the_horizon);
  RUN_TEST(flight_lasts_while_seen);
  RUN_TEST(altitude_decides);
  RUN_TEST(a_seen_aircraft_comes_first);
  RUN_TEST(strip_only_for_one_that_will_be_seen);
  RUN_TEST(strip_skips_the_low_one);
  RUN_TEST(strip_goes_when_the_next_one_is_far);
  RUN_TEST(strip_does_not_blink_at_its_start);
  RUN_TEST(the_list_keeps_the_seen_one);
  RUN_TEST(coming_counts_down_to_the_closest_pass);
  RUN_TEST(flight_follows_its_aircraft_off_the_path);
  RUN_TEST(flight_leaves_when_off_the_map);
  RUN_TEST(far_line_never_takes_the_screen);
  RUN_TEST(hysteresis_band_holds);
  RUN_TEST(lost_from_poll_leaves_after_min_show);
  RUN_TEST(stale_after_missed_polls);
  RUN_TEST(preview_lost_goes_back_to_clock);
  RUN_TEST(cooldown_after_flight);
  RUN_TEST(other_aircraft_does_not_steal);
  RUN_TEST(route_survives_a_fix_without_it);
  RUN_TEST(picks_the_one_furthest_along);
  RUN_TEST(no_id_matches_by_distance);
  RUN_TEST(other_id_at_the_prediction_is_not_the_target);
  RUN_TEST(aged_fix_is_dead_reckoned_from_its_own_time);
  RUN_TEST(aged_fix_after_a_fresh_one_does_not_jump_and_ends_true);
  RUN_TEST(stale_counts_from_arrival);
  RUN_TEST(millis_wrap);
  RUN_TEST(night_never_switches_and_ends_flight);
  RUN_TEST(far_candidate_enters_without_another_poll);
  RUN_TEST(poll_phase_does_not_move_the_entry);
  RUN_TEST(candidates_are_replaced_by_each_poll_and_capped);
  RUN_TEST(next_candidate_follows_the_first);
  RUN_TEST(old_snapshot_does_not_acquire);
  RUN_TEST(old_snapshot_does_not_drop_the_target);
  RUN_TEST(trail_every_5s_capped);
  RUN_TEST(no_path_coming_toward_home);
  RUN_TEST(no_path_ignores_away_high_and_wide);
  return UNITY_END();
}
