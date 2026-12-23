#pragma once
#include "gen_kit.h"

// Aurora feature: {"t":"aurora"}, northern lights over a snowy ridge. A 32 x 32 tileable noise field made once, at
// compile time (kAuroraField, flash), is read twice per pixel at two drifting offsets; the sum shapes curtains that
// hang from a wavy lower edge and fade upward, over stars. The colour follows the height above that edge, as in the
// sky: a pink fringe, green low, red high. No keys, no state (a pure function of Frame.ms); fills genBox() at half
// resolution, every kAuroraTickMs.
// 200 ms: the curtains drift about 2 px a frame, 10 px/s (as at the former 100 ms), soft edges hide the steps; a
// frame costs a full-screen draw (docs/reference/face-budget.ko.md), so half the frames is half the load.
static constexpr uint32_t kAuroraTickMs = 200;
static constexpr int16_t kAuroraN = 32;
struct AuroraField { uint8_t v[kAuroraN * kAuroraN]; };
extern const AuroraField kAuroraField PROGMEM;
