#pragma once
#include <stdint.h>
#include "render.h"

// Screen file v1 parser. Pure code: no libc, no allocation. Hard limits (plan Ruling 5):
// body <= kScreenMax bytes, <= kItemsMax items, coordinates inside the 240x240 screen.
// "t" picks a component of the build's table (render.h Component): its need/may decide the keys, kCompOnce allows it
// once. A "t" this build has no component for is left out, not an error (a screen made for another set of features
// still shows); its item must still be an object of single values with a string "t". Key order is free; an unknown
// key is an error.
// Face keys (top level, all optional) are defaults its items inherit, resolved here, so nothing is kept for them:
//   "layout": a built-in layout (kLayouts below); an item's "slot" then names one of its slots instead of x, y: the
//             item's box is centred in the slot and must fit it (a rect without w, h fills it; a picture goes to its
//             top-left).
//   "h12":    for clocks without their own h12 (none here either: the system h12, at draw time, render.h kH12Inherit).
//   "c":      for items that must have a colour (rect, clock) and give none.
enum class ScrErr : uint8_t { Ok, TooBig, Syntax, Version, TooMany, Type, Field, Color, Bounds };
static constexpr uint32_t kScreenMax = 2048;
// Items left out: how many (Screen.dropped too) and where the first kScrDropNames "t" strings are in json.
static constexpr uint8_t kScrDropNames = 4;
struct ScrDrop { uint8_t n; uint16_t at[kScrDropNames]; uint8_t len[kScrDropNames]; };
// A layout: named slots (tools/features.py LAYOUTS writes the table into features_pure.cpp; the schema's $defs
// layout and slot come from the same list). In flash: read with pgmGet.
static constexpr uint8_t kSlotMax = 3, kLayoutName = 8;
struct Slot { char name[kLayoutName]; Rect r; };
struct Layout { char name[kLayoutName]; uint8_t n; Slot slot[kSlotMax]; };
extern const Layout kLayouts[] PROGMEM;
extern const uint8_t kLayoutsN PROGMEM;
// On failure *out (and *drop) are left untouched.
ScrErr screenParse(const char* json, uint32_t n, Screen* out, ScrDrop* drop = nullptr);
// Short name for an API error body: "too_big", "syntax", ...
const char* scrErrName(ScrErr e);
// The default screen: the first built-in face (face_rotate.h kFaces[0].json; docs/screens/chuva12.json by default).
// In flash: copy it to RAM before parsing it on the device.
extern const char kScreenDefault[] PROGMEM;
