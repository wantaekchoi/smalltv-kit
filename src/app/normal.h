#pragma once
#include <stdint.h>
#include "frame_ring.h"
// Normal mode: everything after the recovery decision. Not on the locked boot path.
// `boots` is the value BootLedger::onBoot() returned this boot.
void normalSetup(uint32_t boots);
void normalLoop();
const char* normalWifiName();   // "connecting" | "online" | "portal"

// Display numbers for /api/diag (ms, percent).
struct DisplayDiag {
  uint32_t drawLast, drawMax, spi20Full, spi40Full;
  uint8_t busyPct;   // share of the last 10 s spent outside the loop's delay()
  bool timeValid;
};
const DisplayDiag& normalDisplayDiag();

// What is on the glass for /api/diag face: a built-in face's name (face_rotate.h kFaces; the default screen is face 0),
// "file" (the saved /screen.json), or the name of the feature that took the whole screen.
void normalFace(char out[16]);

// Measurement mode (POST /api/measure): face is a built-in face's name (kFaces) or "off"; false for any other name.
// normalMeasureFace: its kFaces index, -1 off. normalFrames: the last frames' costs (frame_ring.h), recorded only on.
bool normalMeasure(const char* face);
int8_t normalMeasureFace();
const FrameRing<kFrameRingN>& normalFrames();
