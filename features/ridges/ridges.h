#pragma once
#include "gen_kit.h"

// Ridges feature: {"t":"ridges"}, an endless ink-wash landscape (산수화) after LingDong-'s shan-shui-inf (MIT,
// licenses/shan-shui-inf-MIT.txt): a planner puts mountains where value noise peaks (a local maximum over a
// threshold, several rows deep), low flat-topped hills, open water and boats in the gaps; each mountain is a grid of
// layers (cos x noise outline, the layers within narrower and lower) drawn as a paper fill that hides what is behind,
// an outline of varying width and texture strokes on its flanks, with trees, houses and a rare pagoda where the
// original's vegetate rules grow them. Pale distant ranges behind scroll at half speed. The scene scrolls left one
// pixel a tick and is a function of the tick alone (Frame.ms): the face's state block (gen_kit.h) only holds the
// tick's plan so the 16-row bands do not plan it again. No block: paper and the distant ranges.
// 400 ms: one pixel is the smallest step a scroll can take, so a longer tick scrolls slower (2.5 px/s, the screen in
// 96 s) rather than in jumps; a frame costs a full-screen draw (docs/reference/face-budget.ko.md), so this halves the load of 200 ms.
static constexpr uint32_t kRidgesTickMs = 400;
// What the plan at tick t holds (tests): objects on the screen and what grows on them. block: kGenStateMax bytes.
struct RidgesCount { uint8_t mount, flat, boat, tree, house, pagoda; };
RidgesCount ridgesCount(uint32_t tick, void* block);
