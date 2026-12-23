#pragma once
#include "render.h"

// Feeds feature (docs/make/adapters.ko.md): up to kSrcMax data sources a screen names with "src" (relay adapters), fetched from
// the self-hosted relay in the device data format, and four ways to draw them (the components): series (line, area, step,
// bar, dot, candle), grid (heat), radial (gauge, ring, donut, pie), text (big, ticker, table). An item's "mark"
// picks the way; else the answer's k=; else the component's first. The relay does all the arithmetic (scaling to
// 0..255, resampling, aggregation, OHLC); the device only draws bytes and a few labels.
//
// Format: "key=value" lines, at most kFeedMax bytes, unknown keys ignored:
//   k=<mark>  d=<hex bytes, one row; up to kFeedRows lines, all as long as the first>  g=<grid columns>
//   b=<baseline byte>  l=<label> t=<big text> c=<change, '-' first = down> u=<unit> r=<low label>|<high label>
//   m=<ticker text, or table rows "left;right|left;right">  a=<age, s>
// Slot i holds the screen's src name i (Screen.src); an item reads slot it.src - 1.
static constexpr uint32_t kFeedMax = 1024;   // body bytes (relay.py MAX_BODY)
static constexpr uint8_t kFeedRows = 4;
static constexpr uint16_t kFeedPoints = 240;   // bytes per row
// ponytail: one shared arena for every slot's bytes and labels (RAM is short: 49,152 B budget); 240 points fit
// for one slot, three slots of ~80. A bigger answer is refused ("full"); give the arena more if screens want it.
static constexpr uint16_t kFeedArena = 512;
enum : uint8_t { kMarkLine = 1, kMarkArea, kMarkStep, kMarkBar, kMarkDot, kMarkCandle, kMarkHeat, kMarkGauge,
                 kMarkRing, kMarkDonut, kMarkPie, kMarkBig, kMarkTicker, kMarkTable, kMarkEnd };
enum : uint8_t { kStrL, kStrT, kStrC, kStrU, kStrR, kStrM, kStrN };   // the labels, in this order after the bytes
struct FeedSlot {
  char name[kSrcName];   // the src name this slot holds ("" = unused)
  bool ok;               // an answer is held
  uint8_t gen;           // bumped on every change: the components' dirty() compares it (Frame part below)
  uint8_t mark;          // k= (kMark*, 0 = none)
  uint8_t rows;          // d= lines
  uint8_t gw;            // g= (grid columns), 0 = none
  uint8_t base;          // b= + 1, 0 = none
  uint16_t cols;         // bytes per row
  uint16_t off, len;     // its part of g_feedArena: rows x cols bytes, then kStrN 0-terminated labels
  uint16_t age;          // seconds the relay said the answer was old
};
extern FeedSlot g_feeds[kSrcMax];
extern uint8_t g_feedArena[kFeedArena];

// One answer into slot i (its name kept, gen bumped). Returns nullptr, or why it was not taken (slot untouched):
// "format" no known key (e.g. "e=cold"), "full" it does not fit the arena next to the other slots.
const char* feedParse(const char* body, uint32_t n, uint8_t i);
void feedClear(uint8_t i);   // forget slot i's answer (its arena part freed)
inline const uint8_t* feedRow(const FeedSlot& s, uint8_t r) { return g_feedArena + s.off + (uint32_t)r * s.cols; }
const char* feedStr(const FeedSlot& s, uint8_t which);   // kStr*: "" when not given

// The frame part: each slot's gen (feature.json "frame": 4).
extern const uint8_t kFrameOff_feeds PROGMEM;
inline uint8_t* frameFeeds(Frame& f) { return f.data + pgm_read_byte(&kFrameOff_feeds); }
inline const uint8_t* frameFeeds(const Frame& f) { return f.data + pgm_read_byte(&kFrameOff_feeds); }
static_assert(kSrcMax <= 4, "the frame part holds a gen per slot");
