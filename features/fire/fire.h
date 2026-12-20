#pragma once
#include "gen_kit.h"

// Fire feature: {"t":"fire"}, cellular fire (the demo-scene fire after Hugo Elias): a 60 x 57 grid of heat 0..255,
// 4 x 4 px cells. Every step a cell becomes the mean of three cells below it and one two below, less a cooling map
// (value noise) that scrolls up with the flames and drifts sideways now and then, so cool patches carve tongues. The
// two bottom rows are flickering embers, cold where slow noise says. Entering the face lights it: a cold grid, the
// flames rise from the bed over the first kFireH steps (gen_kit.h genSim). Drawn in 2 x 2 px quarters that mix
// each cell with its neighbours, so the glow has no hard cell edges. No keys; fills rows 0..227 at kFireTickMs.
static constexpr uint32_t kFireTickMs = 80;
static constexpr int16_t kFireW = 60, kFireH = 57;
// Heat of item it at Frame.ms (row-major), or nullptr when it has no state block (gen_kit.h).
const uint8_t* fireHeat(const Item& it, uint32_t ms);
