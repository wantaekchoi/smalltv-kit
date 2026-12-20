#pragma once
#include <stdint.h>
#include "transit_state.h"

// The area pack (/area.pack on the device's LittleFS), made by studio/area.py from an area file and uploaded to POST
// /api/area-pack. This header is its format's one source (docs/adr/0010-one-model-clean-architecture.md 2.11); the
// golden contract/fixtures/pack/line.pack is checked byte for byte by studio/test_area.py and test/test_transit.
// Little-endian:
//   0 "STVA"  4 format (1)  5 flags (bit 0: an approach line)  6 v (uint16: the relay's "v", crc of the content)
//   8 latE6  12 lonE6 (the origin: both maps' centre)  16 line e  20 line n (int32, metres from the origin)
//   24 line hdg (int16, 0..359)  26 routes R  27 labels L  28 stops S (uint16)  30 points P (uint16)  32 board B
//   33..35 0
//   36 near map: 320 x 320, 2bpp, 80 B a row, MSB first, 25 m/px: 0 land, 1 water, 2 other rail, 3 the area's routes
//   then the wide map: the same at 150 m/px: 0 land, 1 water, 2 roads and runways, 3 the approach line
//   then R x Route (lib/model/transit.h, 6 B: mode, label, dark, light), R x (first stop, stops, first point, points)
//   then S x Stop (4 B: point index, label (0xFF: none, a station another line already names), route), P x (x int16,
//   y int16: near-map pixels, metres along its route uint16), B x board stop label, L x label width (px, 1..112),
//   the L label bitmaps (16 rows of ceil(w/8) bytes, MSB first, one after another), crc32 (crc32.h) of everything
//   before it.
static constexpr uint32_t kPackHeadB = 36;
static constexpr uint8_t kPackFormat = 1;
static constexpr uint32_t kPackMapB = (uint32_t)kMapW * kMapH / 4;
static constexpr uint32_t kPackMaxB = kPackHeadB + 2 * kPackMapB + kRouteMax * 10u + kStopMax * 4u + kPtMax * 6u +
                                      kBoardMax + kLabelMax + (uint32_t)kLabelMax * kLabelH * (kLabelW / 8) + 4;
struct PackHead { int32_t latE6, lonE6, pathE, pathN; int16_t hdg; uint16_t v, stops, pts; uint8_t flags, routes, labels, board; };
// Offsets of the sections after the maps (from the head's counts).
inline uint32_t packTablesOff() { return kPackHeadB + 2 * kPackMapB; }
inline uint32_t packTablesB(const PackHead& h) { return h.routes * 10u + h.stops * 4u + h.pts * 6u + h.board + h.labels; }
// The head's numbers in range: "ok" and *out, else "magic", "format", "range". fileB: the whole file, or 0 to skip.
const char* packHead(const uint8_t* head, uint32_t fileB, PackHead* out);
// A file streamed through add() in any chunking (an upload): end() is packHead plus "size" and "crc".
struct PackCheck {
  uint32_t got = 0, crc = 0;
  uint8_t head[kPackHeadB] = {}, tail[4] = {};
  void add(const uint8_t* p, uint32_t n);
  const char* end(PackHead* out) const;
};
// The tables (packTablesB(h) bytes from packTablesOff()) into s: routes, stops, points, board, label widths; err ok.
// A stop or route that points past the tables is dropped. Returns the bytes of label bitmaps that follow.
uint32_t packTables(TransitState& s, const PackHead& h, const uint8_t* t);
