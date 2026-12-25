#pragma once
#include "gen_kit.h"

// Sand feature: {"t":"sand"}, falling sand: a 60 x 57 grid of 4 x 4 px cells, three layers deep. A loose shower of
// grains wanders along the top of each layer; a grain falls, else slides down a diagonal, the far layer slowest. Every
// kSandCycle ticks (2 min) the floor opens at kSandDrain and the piles run out before the next pour, which picks its
// colours anew (sandPalette). A pour starts when the face comes up. No keys; fills rows 0..227 at kSandTickMs.
static constexpr uint32_t kSandTickMs = 100;
static constexpr uint32_t kSandCycle = 1200, kSandDrain = 1000;
static constexpr int16_t kSandW = 60, kSandH = 57;
static constexpr uint8_t kSandPalettes = 7;
// The palette (0..kSandPalettes - 1) of a pour that starts at Frame.ms.
uint8_t sandPalette(uint32_t ms);
// Cells of item it at Frame.ms (row-major, two bits a layer from the far one up: 0 = empty, else a shade), or nullptr
// when it has no state block (gen_kit.h).
const uint8_t* sandCells(const Item& it, uint32_t ms);
