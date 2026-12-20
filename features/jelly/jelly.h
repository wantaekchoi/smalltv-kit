#pragma once
#include "render.h"

// Jelly feature (docs/adr/0005-feature-modules.md): {"t":"jelly"} and the 해파리 face (face.json). jelly: no keys; it fills
// the usable screen (240 x kJellyBoxH from the top) with its own background and swims across it (jellyPlace).
// Glowing jellyfish (sprite_jelly.h, tools/gen_jelly.py). Drawn at half resolution: one logical pixel is 2x2
// screen pixels, 120 x 116 logical over 240 x kJellyBoxH (the swim and the plankton keep to the first 115). Each kJellyTickMs tick shows the next of kJellyFrames pulse
// frames (bell + oral arms from the sheet, 9 thread tentacles from tables) along a diagonal crossing, bottom
// left to top right, tilted about 38 degrees, over a navy-to-violet dithered background with drifting plankton.
// Colours add (saturating), so it reads as see-through light. Tick 0 is mid screen (the studio).
static constexpr uint32_t kJellyTickMs = 100;
static constexpr uint8_t kJellyFrames = 12;
static constexpr int16_t kJellyBoxH = kPaintH;   // the picture fills every row (render.h)
// Pulse frame, pivot (middle of the bell, logical px Q4) and tilt (cos, sin Q12) at a tick.
struct JellyPlace { uint8_t frame; int16_t x, y, c, s; };
JellyPlace jellyPlace(uint32_t tick);
// Centre of logical pixel (lx, ly) -> upright sprite canvas coordinates, Q8 (rotation about the pivot).
void jellyUV(const JellyPlace& p, int16_t lx, int16_t ly, int32_t* u, int32_t* v);
