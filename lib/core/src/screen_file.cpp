#include "screen_file.h"

#include "json_pool.h"

const char* scrErrName(ScrErr e) {
  switch (e) {
    case ScrErr::Ok: return "ok";
    case ScrErr::TooBig: return "too_big";
    case ScrErr::Syntax: return "syntax";
    case ScrErr::Version: return "version";
    case ScrErr::TooMany: return "too_many";
    case ScrErr::Type: return "type";
    case ScrErr::Field: return "field";
    case ScrErr::Color: return "color";
    case ScrErr::Bounds: return "bounds";
  }
  return "?";
}

namespace {
// Worst case: 13 tokens of frame (object, "v", 1, "bg", color, "layout", name, "h12", bool, "c", color, "items",
// array) + 16 rects of 13 tokens.
constexpr int kTok = kJsonTok;
static_assert(kTok >= 13 + kItemsMax * 13, "token array below the 16-rect worst case");

struct Ctx { const char* js; const jsmntok_t* t; };

bool isStr(const Ctx& c, int i, const char* s) { return jsonIsStr(c.js, c.t, i, s); }

// Token array full: TooMany if the open top-level value is "items", else Field (it is not an item).
ScrErr capErr(const Ctx& c, int r) {
  int key = -1, n = 0, until = 0;
  for (int j = 1; j < r; j++) {
    if (until < 0 || c.t[j].start < until) continue;   // inside a top-level value
    if (!(n++ & 1)) { key = j; until = 0; continue; }
    if (c.t[j].type == JSMN_OBJECT || c.t[j].type == JSMN_ARRAY) until = c.t[j].end;   // -1 while open
  }
  return until < 0 && key > 0 && isStr(c, key, "items") ? ScrErr::TooMany : ScrErr::Field;
}

// Integer primitive "-?digits". Field if it is not one, Syntax on a leading zero, Bounds past 6 digits.
ScrErr getInt(const Ctx& c, int i, int32_t* v) {
  const jsmntok_t& k = c.t[i];
  if (k.type != JSMN_PRIMITIVE) return ScrErr::Field;
  int p = k.start;
  bool neg = c.js[p] == '-';
  if (neg) p++;
  if (p >= k.end) return ScrErr::Field;
  if (c.js[p] == '0' && k.end - p > 1 && c.js[p + 1] >= '0' && c.js[p + 1] <= '9') return ScrErr::Syntax;
  if (k.end - p > 6) return ScrErr::Bounds;
  int32_t x = 0;
  for (; p < k.end; p++) {
    char ch = c.js[p];
    if (ch < '0' || ch > '9') return ScrErr::Field;
    x = x * 10 + (ch - '0');
  }
  *v = neg ? -x : x;
  return ScrErr::Ok;
}

ScrErr getBool(const Ctx& c, int i, bool* v) {
  const jsmntok_t& k = c.t[i];
  if (k.type != JSMN_PRIMITIVE) return ScrErr::Field;
  const char* p = c.js + k.start;
  int n = k.end - k.start;
  auto eq = [&](const char* s, int len) { if (n != len) return false; for (int j = 0; j < n; j++) if (p[j] != s[j]) return false; return true; };
  if (eq("true", 4)) { *v = true; return ScrErr::Ok; }
  if (eq("false", 5)) { *v = false; return ScrErr::Ok; }
  return ScrErr::Field;
}

int hexv(char ch) {
  if (ch >= '0' && ch <= '9') return ch - '0';
  if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
  if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
  return -1;
}

// "#RRGGBB" -> RGB565 (low bits dropped).
ScrErr getColor(const Ctx& c, int i, uint16_t* v) {
  const jsmntok_t& k = c.t[i];
  if (k.type != JSMN_STRING) return ScrErr::Field;
  if (k.end - k.start != 7 || c.js[k.start] != '#') return ScrErr::Color;
  int ch[6];
  for (int j = 0; j < 6; j++) { ch[j] = hexv(c.js[k.start + 1 + j]); if (ch[j] < 0) return ScrErr::Color; }
  int r = ch[0] * 16 + ch[1], g = ch[2] * 16 + ch[3], b = ch[4] * 16 + ch[5];
  *v = (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
  return ScrErr::Ok;
}

constexpr uint16_t kT = kKeyT, kX = kKeyX, kY = kKeyY, kW = kKeyW, kH = kKeyH, kC = kKeyC, k12 = kKeyH12, kSize = kKeySize,
                   kSrc = kKeySrc, kMark = kKeyMark;

// "src": a name [a-z0-9_-]{1,11} (Field if not), found in or added to src[] (TooMany past kSrcMax names); *v = 1 + index.
ScrErr getSrc(const Ctx& c, int i, char (*src)[kSrcName], uint8_t* v) {
  const jsmntok_t& k = c.t[i];
  if (k.type != JSMN_STRING) return ScrErr::Field;
  int n = k.end - k.start;
  if (n < 1 || n >= kSrcName) return ScrErr::Field;
  for (int j = 0; j < n; j++) {
    char ch = c.js[k.start + j];
    if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) return ScrErr::Field;
  }
  for (uint8_t s = 0; s < kSrcMax; s++) {
    if (!src[s][0]) {   // first free: the name is new
      for (int j = 0; j < n; j++) src[s][j] = c.js[k.start + j];
      src[s][n] = 0;
    }
    int j = 0;
    while (j < n && src[s][j] == c.js[k.start + j]) j++;
    if (j == n && !src[s][n]) { *v = (uint8_t)(s + 1); return ScrErr::Ok; }
  }
  return ScrErr::TooMany;
}

// The face's defaults for its items (screen_file.h): layout index (-1 none), h12 byte, c when hasC.
struct Top { int8_t layout; uint8_t h12; bool hasC; uint16_t c; };

// name (0-terminated, under kLayoutName) is the string token k.
bool nameIs(const char* name, const Ctx& c, const jsmntok_t& k) {
  int n = k.end - k.start, j = 0;
  while (j < n && j < kLayoutName && name[j] == c.js[k.start + j]) j++;
  return j == n && j < kLayoutName && !name[j];
}

// Slot named by string token i in layout l -> *r; Field if there is no layout or no such slot.
ScrErr getSlot(const Ctx& c, int i, int8_t l, Rect* r) {
  if (c.t[i].type != JSMN_STRING || l < 0) return ScrErr::Field;
  Layout lay = pgmGet(&kLayouts[l]);
  for (uint8_t s = 0; s < lay.n; s++)
    if (nameIs(lay.slot[s].name, c, c.t[i])) { *r = lay.slot[s].r; return ScrErr::Ok; }
  return ScrErr::Field;
}

// Item object at token i (JSMN_OBJECT). Every pair's value is a primitive or string. *dropped: its "t" names no
// component of this build (Ok, the item is left out; *t is that string's token).
ScrErr parseItem(const Ctx& c, int i, Item* it, bool* dropped, int* t, char (*src)[kSrcName], const Top& top) {
  const jsmntok_t& o = c.t[i];
  *dropped = false;
  if (o.type != JSMN_OBJECT) return ScrErr::Field;
  int pairs = o.size;
  // Every value must be one token (no nesting), so pair p sits at i+1+2p.
  for (int p = 0; p < pairs; p++) {
    int vt = c.t[i + 2 + 2 * p].type;
    if (vt != JSMN_PRIMITIVE && vt != JSMN_STRING) return ScrErr::Field;
  }
  // Pass 1: the type decides which keys are allowed.
  int tv = -1;
  for (int p = 0; p < pairs; p++) if (isStr(c, i + 1 + 2 * p, "t")) tv = i + 2 + 2 * p;
  if (tv < 0 || c.t[tv].type != JSMN_STRING) return ScrErr::Field;
  *t = tv;
  uint8_t k = componentFind(c.js + c.t[tv].start, (uint32_t)(c.t[tv].end - c.t[tv].start));
  if (k == kNoComponent) { *dropped = true; return ScrErr::Ok; }   // another build's component: left out, not an error
  Component comp = componentAt(k);
  it->t = k;
  uint16_t need = comp.need, may = comp.may;
  it->x = it->y = it->w = it->h = 0; it->c = 0; it->h12 = kH12Inherit; it->size = 88; it->src = 0;
  uint16_t seen = 0;
  bool inSlot = false;
  Rect sr = {0, 0, 0, 0};
  for (int p = 0; p < pairs; p++) {
    int ki = i + 1 + 2 * p, vi = ki + 1;
    uint16_t bit = 0;
    ScrErr e = ScrErr::Ok;
    // Range-check in int32 before narrowing; the exact on-screen check comes after the loop.
    auto coord = [&](int16_t* f) {
      int32_t n = 0;
      e = getInt(c, vi, &n);
      if (e == ScrErr::Ok && (n < 0 || n > kScreenW || n > kScreenH)) e = ScrErr::Bounds;
      *f = (int16_t)n;
    };
    if (isStr(c, ki, "t")) bit = kT;
    else if (isStr(c, ki, "x")) { bit = kX; coord(&it->x); }
    else if (isStr(c, ki, "y")) { bit = kY; coord(&it->y); }
    else if (isStr(c, ki, "w")) { bit = kW; coord(&it->w); }
    else if (isStr(c, ki, "h")) { bit = kH; coord(&it->h); }
    else if (isStr(c, ki, "c")) { bit = kC; e = getColor(c, vi, &it->c); }
    else if (isStr(c, ki, "h12")) { bit = k12; bool b = false; e = getBool(c, vi, &b); it->h12 = b ? kH12On : kH12Off; }
    else if (isStr(c, ki, "size")) {
      bit = kSize;
      int32_t v = 0;
      e = getInt(c, vi, &v);
      if (e == ScrErr::Ok && v != 76 && v != 88) e = ScrErr::Field;
      it->size = (uint8_t)v;
    } else if (isStr(c, ki, "src")) {
      bit = kSrc;
      if (may & kSrc) e = getSrc(c, vi, src, &it->src);   // only where allowed: no name is kept for a refused key
    } else if (isStr(c, ki, "mark")) {
      bit = kMark;
      const jsmntok_t& v = c.t[vi];
      uint8_t code = 0xFF;
      if (v.type != JSMN_STRING) e = ScrErr::Field;
      else if (comp.mark) code = comp.mark(c.js + v.start, (uint32_t)(v.end - v.start));
      if (e == ScrErr::Ok && code >= 88) e = ScrErr::Field;   // not one of this component's marks
      it->size = code;
    } else if (isStr(c, ki, "slot")) {   // not a component key: any item that has a place may take a slot
      if (inSlot || !(may & (kX | kY))) return ScrErr::Field;
      inSlot = true;
      e = getSlot(c, vi, top.layout, &sr);
      if (e != ScrErr::Ok) return e;
      continue;
    }
    if (bit == 0 || !(may & bit) || (seen & bit)) return ScrErr::Field;
    if (e != ScrErr::Ok) return e;
    seen |= bit;
  }
  if (inSlot) {   // the slot places it, and sizes what has a w, h of its own and gives none
    if (seen & (kX | kY)) return ScrErr::Field;
    if ((may & kW) && !(seen & kW)) it->w = sr.w;
    if ((may & kH) && !(seen & kH)) it->h = sr.h;
    it->x = sr.x; it->y = sr.y;
    seen |= kX | kY | kW | kH;
  }
  if (!(seen & kC) && (need & kC) && top.hasC) { it->c = top.c; seen |= kC; }   // the face's colour
  if (!(seen & k12) && (may & k12)) it->h12 = top.h12;                         // the face's h12, else inherit
  if ((seen & need) != need) return ScrErr::Field;
  if (comp.flags & kCompBoxed) {   // the box the component draws in (a picture's comes from its file at draw time)
    Rect b = comp.box(*it);
    if (inSlot) {   // centred in the slot along the axes it has a key for
      if (may & kX) it->x += sr.x + (sr.w > b.w ? (sr.w - b.w) / 2 : 0) - b.x;
      if (may & kY) it->y += sr.y + (sr.h > b.h ? (sr.h - b.h) / 2 : 0) - b.y;
      b = comp.box(*it);
    }
    it->x = b.x; it->w = b.w; it->h = b.h;
  } else if ((may & (kW | kH)) && (it->w < 1 || it->h < 1)) {
    return ScrErr::Bounds;
  } else if (inSlot && (may & (kW | kH))) {   // a rect, a chart: its own w, h centred in the slot
    it->x = (int16_t)(sr.x + (sr.w > it->w ? (sr.w - it->w) / 2 : 0));
    it->y = (int16_t)(sr.y + (sr.h > it->h ? (sr.h - it->h) / 2 : 0));
  }
  if (inSlot && (it->x < sr.x || it->y < sr.y || it->x + it->w > sr.x + sr.w || it->y + it->h > sr.y + sr.h))
    return ScrErr::Bounds;   // bigger than its slot (a picture's size is not known here: its top-left is in)
  if (it->x < 0 || it->y < 0 || it->x + it->w > kScreenW || it->y + it->h > kScreenH) return ScrErr::Bounds;
  return ScrErr::Ok;
}
}  // namespace

ScrErr screenParse(const char* json, uint32_t n, Screen* out, ScrDrop* drop) {
  if (n > kScreenMax) return ScrErr::TooBig;
  jsmntok_t* tok = jsonPool();
  int r = jsonParse(json, n);
  Ctx c = {json, tok};
  if (r == JSMN_ERROR_NOMEM) return capErr(c, kTok);
  if (r < 1 || tok[0].type != JSMN_OBJECT || !jsonStructOk(json, tok, r)) return ScrErr::Syntax;
  // Exactly one top-level value: nothing but blanks around it.
  for (int p = 0; p < tok[0].start; p++) if (json[p] > ' ') return ScrErr::Syntax;
  for (uint32_t p = (uint32_t)tok[0].end; p < n; p++) if (json[p] > ' ') return ScrErr::Syntax;

  Screen s;
  s.bg = 0; s.n = 0; s.dropped = 0;
  for (uint8_t q = 0; q < kSrcMax; q++)
    for (uint8_t j = 0; j < kSrcName; j++) s.src[q][j] = 0;
  ScrDrop dr{};
  bool hasV = false, hasBg = false, hasLayout = false, hasH12 = false;
  int items = -1;   // the items array's token: read last, once the face keys are known (key order is free)
  Top top = {-1, kH12Inherit, false, 0};
  int ki = 1;
  for (int p = 0; p < tok[0].size; p++) {
    int vi = ki + 1;
    if (isStr(c, ki, "v")) {
      if (hasV) return ScrErr::Field;
      hasV = true;
      int32_t v = 0;
      ScrErr e = getInt(c, vi, &v);
      if (e != ScrErr::Ok) return e;
      if (v != 1) return ScrErr::Version;
      ki = vi + 1;
    } else if (isStr(c, ki, "bg")) {
      if (hasBg) return ScrErr::Field;
      hasBg = true;
      ScrErr e = getColor(c, vi, &s.bg);
      if (e != ScrErr::Ok) return e;
      ki = vi + 1;
    } else if (isStr(c, ki, "layout")) {
      if (hasLayout || tok[vi].type != JSMN_STRING) return ScrErr::Field;
      hasLayout = true;
      for (uint8_t l = 0; l < pgm_read_byte(&kLayoutsN) && top.layout < 0; l++)
        if (nameIs(pgmGet(&kLayouts[l]).name, c, tok[vi])) top.layout = (int8_t)l;
      if (top.layout < 0) return ScrErr::Field;
      ki = vi + 1;
    } else if (isStr(c, ki, "h12")) {
      if (hasH12) return ScrErr::Field;
      hasH12 = true;
      bool b = false;
      ScrErr e = getBool(c, vi, &b);
      if (e != ScrErr::Ok) return e;
      top.h12 = b ? kH12On : kH12Off;
      ki = vi + 1;
    } else if (isStr(c, ki, "c")) {
      if (top.hasC) return ScrErr::Field;
      top.hasC = true;
      ScrErr e = getColor(c, vi, &top.c);
      if (e != ScrErr::Ok) return e;
      ki = vi + 1;
    } else if (isStr(c, ki, "items")) {
      if (items >= 0 || tok[vi].type != JSMN_ARRAY) return ScrErr::Field;
      items = vi;
      ki = vi + 1;
      while (ki < r && tok[ki].start < tok[vi].end) ki++;   // past the array's tokens
    } else {
      return ScrErr::Field;
    }
  }
  if (!hasV || !hasBg || items < 0) return ScrErr::Field;
  {
    int vi = items;
    int cnt = tok[vi].size;
    if (cnt > kItemsMax) return ScrErr::TooMany;
    int at = vi + 1;
    uint32_t once = 0;   // components seen that may appear once
    static_assert(kNoComponent >= 32, "once holds a bit per component");
    int kept = 0;
    for (int q = 0; q < cnt; q++) {
      Item& it = s.items[kept];
      bool dropped;
      int tv = 0;
      ScrErr e = parseItem(c, at, &it, &dropped, &tv, s.src, top);
      if (e != ScrErr::Ok) return e;
      at += 1 + 2 * tok[at].size;   // parseItem checked that every value is one token
      if (dropped) {
        if (dr.n < kScrDropNames) { dr.at[dr.n] = (uint16_t)tok[tv].start; int l = tok[tv].end - tok[tv].start; dr.len[dr.n] = (uint8_t)(l < 255 ? l : 255); }
        dr.n++;
        continue;
      }
      if (componentFlags(it.t) & kCompOnce) {
        uint32_t bit = 1u << it.t;
        if (once & bit) return ScrErr::Field;
        once |= bit;
      }
      kept++;
    }
    s.n = (uint8_t)kept;
  }
  out->bg = s.bg;
  out->n = s.n;
  out->dropped = dr.n;
  if (drop) *drop = dr;
  for (uint8_t q = 0; q < s.n; q++) out->items[q] = s.items[q];
  for (uint8_t q = 0; q < kSrcMax; q++)
    for (uint8_t j = 0; j < kSrcName; j++) out->src[q][j] = s.src[q][j];
  return ScrErr::Ok;
}
