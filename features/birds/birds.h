#pragma once
#include "gen_kit.h"

// Birds feature: {"t":"birds"}, a murmuration (boids, gen_kit.h) over a sky whose colour follows the local time:
// night, dawn round sunrise, day, dusk round sunset, with the sun or the moon and stars. No keys; fills genBox() at
// half resolution. Sunrise and sunset come from the device place and the date (sun.h); with no place 06:00 and
// 18:00. Before the clock is set the sky is day. The theme fixed (render.h uiThemeSetting): dark is the night sky, light
// the day sky, all day. Every kBirdsEpoch
// ticks (3 min) the flock flies off the screen at the end and a new one comes in. Entered mid-epoch, the flock starts
// in the sky (gen_kit.h genSim).
static constexpr uint32_t kBirdsTickMs = 100;
static constexpr uint32_t kBirdsEpoch = 1800, kBirdsLeave = 1650;
static constexpr uint8_t kBirdsN = 40;
static constexpr int16_t kBirdsW = 120, kBirdsH = 115;
// The flock of item it at Frame.ms, or nullptr when it has no state block (gen_kit.h).
const Boid* birdsFlock(const Item& it, uint32_t ms);
