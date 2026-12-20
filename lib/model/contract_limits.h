#pragma once
#include <stdint.h>

// Made by tools/contract.py from contract/bundle.schema.json and contract/area.schema.json: edit those.

static constexpr uint16_t kBodyMax = 2048;   // bytes of one bundle
static constexpr uint16_t kTextSlots = 8;   // distinct short texts in one bundle
static constexpr uint16_t kTextLen = 8;   // bytes of one text, without its NUL
static constexpr uint16_t kNextMinS = 10;   // the shortest wait the device takes from next
static constexpr uint16_t kNextMaxS = 300;   // the longest
static constexpr uint16_t kNextDefaultS = 120;   // the wait without one
static constexpr uint16_t kRouteMax = 16;   // routes the device keeps (map routes and board routes)
static constexpr uint16_t kVehMax = 24;   // vehicles on tracks in one bundle
static constexpr uint16_t kAirMax = 8;   // aircraft in one bundle
static constexpr uint16_t kDepMax = 24;   // departures in one bundle
static constexpr uint16_t kBoardMax = 4;   // stops on the board
static constexpr uint16_t kMapRouteMax = 4;   // routes drawn on the map, per mode
static constexpr uint16_t kStopMax = 40;   // stops of the map's routes, all together
static constexpr uint16_t kPtMax = 250;   // track points of the map's routes, all together
static constexpr uint16_t kLabelMax = 64;   // labels in the area pack
