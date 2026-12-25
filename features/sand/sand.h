#pragma once
#include "gen_kit.h"

// Sand feature: {"t":"sand"}, falling sand: a 60 x 57 grid of 4 x 4 px cells. A loose shower of grains wanders along
// the top, its colour changing every 12 s (sand-art bands); a grain falls, else slides down a diagonal. Every kSandEpoch
// ticks (2 min) the floor opens at kSandDrain and the pile runs out before the next pour. Drawn in 2 x 2 px quarters
// whose edge blends with the empty neighbours, so the pile has no hard 4 px steps. No keys; fills rows
// 0..227 at kSandTickMs.
static constexpr uint32_t kSandTickMs = 100;
static constexpr uint32_t kSandEpoch = 1200, kSandDrain = 1000;
static constexpr int16_t kSandW = 60, kSandH = 57;
// Cells of item it at Frame.ms (row-major, 0 = empty, else colour << 4 | shade), or nullptr when it has no state
// block (gen_kit.h). Entered mid-epoch, the grid starts empty and the pour goes on from there.
const uint8_t* sandCells(const Item& it, uint32_t ms);
