#pragma once
#include "render.h"

// Companion feature (docs/adr/0005-feature-modules.md): {"t":"companion"} ("tomato", its old name, reads the same),
// a small TV (the TV buddy) that walks round the screen edge. Not in custom_features: not in the image, and a screen file's
// companion item is left out.
// With /companion.stv (asset.h, the kAssetFeature slot, feature.json) the companion is that file instead, walking the same edge in the same box, its frames
// on the same tick (pose = assetFrameAt). Without it, the built-in sprite below.
// Companion sprite (sprite_companion.h, tools/gen_sprite.py): kCompanionPoses frames of kCompanionPx x kCompanionPx, 2bpp
// (0 transparent, 1 body, 2 line). Poses: 0..2 idle (1 bobs down, 2 blinks), 3 hover (a wave), 4 click (arms out), 5 excited (jump).
static constexpr int16_t kCompanionPx = 36;
static constexpr uint8_t kCompanionPoses = 6;
// The companion walks counter-clockwise round the screen edge, feet to the edge: along the bottom to the right
// (rot 0), up the right wall (rot 90), along the top to the left (180), down the left wall (270); rot is the
// sprite turned counter-clockwise by that many degrees. One tick every kCompanionTickMs (Frame.ms / kCompanionTickMs), kCompanionStepPx per tick, a new pose every kCompanionPoseTicks ticks; every kCompanionCycle poses
// (about 40 s) it also does hover, excited, click once.
static constexpr uint32_t kCompanionTickMs = 200;
static constexpr int16_t kCompanionStepPx = 2;
static constexpr uint8_t kCompanionPoseTicks = 2;
static constexpr uint8_t kCompanionCycle = 100;
static constexpr int16_t kCompanionMaxX = kScreenW - kCompanionPx, kCompanionMaxY = kSafeH - kCompanionPx;   // box x, y run 0..max: a sprite, so above kSafeH
static constexpr int32_t kCompanionPerimeter = 2 * (kCompanionMaxX + kCompanionMaxY);   // px per lap; a lap takes perimeter / step ticks
static_assert(kCompanionMaxX % kCompanionStepPx == 0 && kCompanionMaxY % kCompanionStepPx == 0, "every side must be a whole number of steps");
struct CompanionPlace { int16_t x, y; uint16_t rot; uint8_t pose; };  // box top-left, rot 0/90/180/270, pose 0..5
CompanionPlace companionPlace(uint32_t tick);
