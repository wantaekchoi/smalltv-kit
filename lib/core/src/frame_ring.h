#pragma once
#include <stdint.h>

// One animated frame's cost, for measurement mode (POST /api/measure, GET /api/diag?frames=1; docs/reference/face-budget.ko.md).
// Cycles in units of 256 (ESP.getCycleCount() >> 8), saturating at 0xFFFF = 16.8 M cycles = 105 ms at 160 MHz: the
// largest full frames measured so far are about 60 ms of compute (산수화, Lenia) and 40 ms of SPI, each under it.
// step: the simulation (gen_kit.h genSim init/step); draw: screenRender + overlay over the frame's bands, step taken
// out; push: displayPush. px and bands as drawn; rects: the dirty rectangles; dtMs: since the frame before.
struct FrameCost { uint16_t step, draw, push, px, dtMs; uint8_t bands, rects; };   // 12 B
static_assert(sizeof(FrameCost) == 12, "the RAM sum in docs/reference/budgets.ko.md counts 12 B a frame");

inline uint16_t frameSat16(uint32_t v) { return v > 0xFFFF ? 0xFFFF : (uint16_t)v; }
inline FrameCost frameCost(uint32_t stepCy, uint32_t drawCy, uint32_t pushCy, uint32_t px, uint32_t bands, uint32_t rects,
                           uint32_t dtMs) {
  return {frameSat16(stepCy >> 8), frameSat16(drawCy >> 8), frameSat16(pushCy >> 8), frameSat16(px), frameSat16(dtMs),
          (uint8_t)(bands > 255 ? 255 : bands), (uint8_t)(rects > 255 ? 255 : rects)};
}

// The last N frames. seq counts every frame pushed, so a host poller dedupes by number and sees a gap as lost frames.
// Static RAM (docs/reference/budgets.ko.md; 472 B were free on 11-24): N x 12 + seq 4. N = 20 is 244 B. 20 frames are 1.5 s at
// the fastest tick (불 80 ms, 12.5 frames/s, plus the clock's second); a poll every 0.5 s keeps a 3x margin.
// Measurement mode in all took about 296 B (gate.sh pre 48,680 -> Ultra 48,972, SD Pro 48,976): this ring 244, genSlot
// stepCy 4, g_frameMs 4, g_measure 1, the rest route names and strings. 176 B (SD Pro) stay free for later features;
// N = 16 would give back 48.
template <uint8_t N> struct FrameRing {
  FrameCost e[N];
  uint32_t seq = 0;
  void push(const FrameCost& c) { e[seq % N] = c; seq++; }
  // A new face under measurement: its frames only. seq restarts at 0, so a poller sees it go back (no RAM for an offset).
  void clear() { seq = 0; }
  uint32_t size() const { return seq < N ? seq : N; }
  uint32_t first() const { return seq - size(); }               // the oldest frame kept
  const FrameCost& at(uint32_t s) const { return e[s % N]; }   // frame number s, first() <= s < seq
};
static constexpr uint8_t kFrameRingN = 20;
