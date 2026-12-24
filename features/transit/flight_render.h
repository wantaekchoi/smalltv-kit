#pragma once
#include "flight_plan.h"
#include "render.h"

// Near-aircraft screen, three parts stacked: the top band (kFlightBandH rows: airline box, flight number, altitude),
// the map window (240 x kFlightH: map, distance rings round home, the target's trail, its icon turned to its track)
// and the bottom band (the route). The map window is redrawn every frame, the bands only when their text changes
// (flightBandsKey). Everything is drawn from the plan; tiles like screenRender (only area is written).
// 20 + 190 + 20 = kSafeH, the rows that stay readable (render.h); the bottom band's background runs on to the last row.
static constexpr int16_t kFlightMPerPx = 150, kFlightBandH = 20, kFlightTop = kFlightBandH, kFlightW = 240, kFlightH = 190;
static constexpr int16_t kFlightCx = 120, kFlightCy = kFlightTop + kFlightH / 2;   // home: the map window's centre
// Rings at 5 and 10 km (33, 66 px), ticks on the outer one; a 15 km ring (100 px) would not fit the window's
// 95 px half height.
static constexpr int16_t kFlightRingKm = 5, kFlightRingN = 2, kFlightTickPx = 6;
static constexpr int16_t kFlightIconPx = 21, kBadgeIconPx = 15, kBadgeH = 24;
// FlightPlan's screen test is this window (home at its centre) plus the icon's half size (drawIcon: size / 2 + 2).
static_assert(FlightPlan::kViewEM == (kFlightW / 2 + kFlightIconPx / 2 + 2) * kFlightMPerPx &&
              FlightPlan::kViewNM == kFlightH / 2 * kFlightMPerPx + FlightPlan::kViewMarginM &&
              FlightPlan::kViewMarginM == (kFlightIconPx / 2 + 2) * kFlightMPerPx, "flight view = the map window");

// The flight number at (x, y): the airline's box, then the digits in c. Returns the x after it.
int16_t flightCall(const char* call, int16_t x, int16_t y, uint16_t c, Rect area, uint16_t* buf);
// "RKPC-RKSS" at (x, y) as "CJU -> GMP"; nothing without a route.
void flightRoute(const char* route, int16_t x, int16_t y, uint16_t c, Rect area, uint16_t* buf);

// tar1090's altitude ramp (orange at 2,000 ft, green at 10,000, magenta at 40,000), lighter for a dark map; light:
// tar1090's own, for the light map. The map, bands and badge follow the theme as uiDay() has it (render.h).
uint16_t flightAltColor(int32_t altFt, bool light = false);

// map: 2bpp, 60 B per row, MSB first (the area pack's wide map, pack.h): 0 land, 1 water, 2 roads, 3 approach line. Its first
// row is the first screen row of area inside the map window (the device reads only the band's rows from the file);
// nullptr = no map, all land. Pixels of area outside the map window are left as they are (the bands' rows).
// stride: bytes per map row; x0: map column under screen column 0 (the screen is a window into a larger map,
// pack.h). The defaults are a map the size of the window.
void flightRender(const FlightPlan& p, uint32_t nowMs, const uint8_t* map, Rect area, uint16_t* buf,
                  uint16_t stride = kFlightW / 4, int16_t x0 = 0);

// The two bands and the hidden rows under them: every pixel of area outside the map window. Top: the callsign's
// ICAO airline prefix in a coloured box (no logos), the rest of it, and the altitude (last fix, to 100 ft:
// "2400 ft") on the right; a callsign without such a prefix is shown whole. Bottom: the route "CJU -> GMP" (IATA
// where known, else as the relay sent it); empty without one. Altitude rather than distance: distance moves every
// frame (dead reckoning) and the rings show it already; altitude changes only with a fix, so the bands stay put
// between polls.
void flightBands(const FlightPlan& p, Rect area, uint16_t* buf);
// Changes exactly when what flightBands draws changes (target, callsign, route, altitude bucket).
uint32_t flightBandsKey(const FlightPlan& p);

// The icon alone, size px wide, turned to trk and centred on (cx, cy), blended over what area holds (the map view's
// aircraft). Nothing clips it but area.
void flightIcon(int32_t cx, int32_t cy, int16_t trk, int16_t size, uint16_t c, Rect area, uint16_t* buf);

// Preview over the clock screen: the top kBadgeH rows become a strip with the icon and the callsign.
void flightBadge(const FlightPlan& p, Rect area, uint16_t* buf);
