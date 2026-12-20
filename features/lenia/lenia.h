#pragma once
#include "gen_kit.h"

// Lenia feature: {"t":"lenia"}, continuous cellular life (Bert Chan's Lenia: a smooth ring kernel, a bell-shaped
// growth). A 42 x 40 torus of cells 0..255 under a kernel of radius 9 cells, drawn smooth (bilinear, half resolution)
// over 240 x 224 px in a deep-sea palette. Integers only: kernel weights from a table summing to 4104, growth from a
// table. No keys; fills rows 0..223. One step every kLeniaTickMs; on entering the face, every kLeniaEpoch steps (60 s)
// and whenever life dies out, one Orbium (Lenia's gliding creature) is set down at a new place and heading. The view
// follows the creature (the simulation does not): its centre is drawn at (120, kLeniaEyeY), above the face's clock.
static constexpr uint32_t kLeniaTickMs = 150;
static constexpr uint32_t kLeniaEpoch = 400;
static constexpr int16_t kLeniaW = 42, kLeniaH = 40, kLeniaBoxH = 224, kLeniaEyeY = 85;
// The cells of item it at Frame.ms (row-major kLeniaW x kLeniaH), or nullptr when it has no state block (gen_kit.h).
// cam, if given: the cell drawn at (kScreenW / 2, kLeniaEyeY), Q8 cells (x, y).
const uint8_t* leniaCells(const Item& it, uint32_t ms, int32_t* cam = nullptr);
