#pragma once
#include "gen_kit.h"

// Fish feature: {"t":"fish"}, a school of fish (boids, gen_kit.h) in an aquarium, and the 물고기 face (face.json).
// No keys; it fills genBox() (240 x kPaintH) at half resolution (2 x 2 px). One tick every kFishTickMs. Every kFishEpoch
// ticks (3 min) a new school swims in from one side, a species of its own (fishdraw-style shape from the epoch); ticks
// kFishFeedFrom..kFishFeedTo food sinks from the top and the school gathers on it; from kFishScatter on it scatters and leaves the screen before the next school comes. Entered
// mid-epoch, the school starts inside the tank (gen_kit.h genSim: the face's state starts at the entry tick).
static constexpr uint32_t kFishTickMs = 100;
static constexpr uint32_t kFishEpoch = 1800, kFishFeedFrom = 600, kFishFeedTo = 900, kFishScatter = 1600;
static constexpr uint8_t kFishN = 18;
static constexpr int16_t kFishW = 120, kFishH = 115;   // logical px
// The school of item it at Frame.ms (positions Q4 logical px), or nullptr when it has no state block (gen_kit.h).
const Boid* fishSchool(const Item& it, uint32_t ms);
// Where the food is at epoch tick k (logical px), during feeding.
void fishFood(uint32_t epoch, uint32_t k, int16_t* x, int16_t* y);
