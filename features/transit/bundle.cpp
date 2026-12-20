#include "bundle.h"

namespace {
constexpr uint8_t kSkipDepth = 4;
struct Cur {
  const char* p; const char* end;
  void ws() { while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }
  bool eat(char c) { ws(); if (p < end && *p == c) { p++; return true; } return false; }
  bool peek(char c) { ws(); return p < end && *p == c; }
  bool num(int32_t* v) {
    ws();
    bool neg = p < end && *p == '-';
    if (neg) p++;
    if (p >= end || *p < '0' || *p > '9') return false;
    int64_t x = 0;
    while (p < end && *p >= '0' && *p <= '9') { if (x < 100000000) x = x * 10 + (*p - '0'); p++; }
    *v = (int32_t)(neg ? -x : x);
    return true;
  }
  // A string into out (cap with its NUL); characters past cap are skipped. No escapes: the relay sends none.
  bool str(char* out, uint8_t cap) {
    if (!eat('"')) return false;
    uint8_t k = 0;
    while (p < end && *p != '"') {
      if (*p == '\\') return false;
      if (k + 1 < cap) out[k++] = *p;
      p++;
    }
    if (cap) out[k] = 0;
    return p < end && *p++ == '"';
  }
  bool skip(uint8_t depth = 0) {   // any value, nested at most kSkipDepth deep (a bundle has 3): no deep recursion
    ws();
    if (p >= end) return false;
    if (*p == '"') { char t[1]; return str(t, 0); }
    if (*p == '[' || *p == '{') {
      if (depth >= kSkipDepth) return false;
      char open = *p, close = open == '[' ? ']' : '}';
      p++;
      if (eat(close)) return true;
      do {
        if (open == '{') { char k[1]; if (!str(k, 0) || !eat(':')) return false; }
        if (!skip((uint8_t)(depth + 1))) return false;
      } while (eat(','));
      return eat(close);
    }
    int32_t v;
    return num(&v);   // the relay sends no true, false or null
  }
};

bool key(Cur& c, char* k, uint8_t cap) { return c.str(k, cap) && c.eat(':'); }
bool is(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }

// A text kept in a slot of s (a repeated text shares its slot): its label id, kLabelNone when empty or no room.
uint8_t text(TransitState* s, const char* t) {
  if (!s || !t[0]) return kLabelNone;
  for (uint8_t i = 0; i < s->nText; i++)
    if (is(s->text[i], t)) return (uint8_t)(kLabelText + i);
  if (s->nText >= kTextSlots) return kLabelNone;
  for (uint8_t i = 0; i <= kTextLen; i++) s->text[s->nText][i] = t[i];
  return (uint8_t)(kLabelText + s->nText++);
}

// A label: a pack id, or a text kept in a slot of s.
bool label(Cur& c, TransitState* s, uint8_t* out) {
  if (c.peek('"')) {
    char t[kTextLen + 1];
    if (!c.str(t, sizeof t)) return false;
    *out = text(s, t);
    return true;
  }
  int32_t v;
  if (!c.num(&v)) return false;
  *out = v >= 0 && v < kLabelMax ? (uint8_t)v : kLabelNone;
  return true;
}

// [[...], ...]: each row through row(c) until ']'; a row that fails to read fails the bundle.
template <class F> bool rows(Cur& c, F row) {
  if (!c.eat('[')) return false;
  if (c.eat(']')) return true;
  do {
    if (!c.eat('[') || !row(c) || !c.eat(']')) return false;
  } while (c.eat(','));
  return c.eat(']');
}
bool ints(Cur& c, int32_t* v, uint8_t n) {
  for (uint8_t i = 0; i < n; i++)
    if ((i && !c.eat(',')) || !c.num(&v[i])) return false;
  return true;
}
}  // namespace

namespace {
int parse(const char* body, uint32_t n, uint16_t v, uint32_t rxMs, TransitState* s, FlightFix* fx, uint8_t fxMax,
          BundleOut* out) {
  Cur c{body, body + n};
  int32_t ver = -1, age = 0, next = kNextDefaultS;
  int got = 0;
  uint8_t nVeh = 0, nAir = 0, nDep = 0, fxN = 0;
  if (s) s->nText = 0;
  if (!c.eat('{')) return -1;
  if (!c.eat('}')) do {
    char k[8];
    if (!key(c, k, sizeof k)) return -1;
    if (is(k, "v")) { if (!c.num(&ver)) return -1; if (ver != v) return -2; }
    else if (is(k, "age")) { if (!c.num(&age)) return -1; }
    else if (is(k, "next")) { if (!c.num(&next)) return -1; }
    else if (is(k, "src")) { char t[16]; if (!c.str(s ? s->src : t, 16)) return -1; }
    else if (is(k, "veh")) {
      bool ok = rows(c, [&](Cur& r) {
        int32_t a[1], b[5];
        uint8_t head;
        if (!ints(r, a, 1) || !r.eat(',') || !label(r, s, &head) || !r.eat(',') || !ints(r, b, 5)) return false;
        if (s && nVeh < kVehMax && a[0] >= 0 && a[0] < kRouteMax && b[0] >= 0 && b[0] < kStopMax && b[1] >= 0 &&
            b[1] < kStopMax && b[2] >= 0 && b[2] <= 255 && b[3] >= 0 && b[3] <= 65535 && b[4] >= 0 && b[4] < 8) {
          Vehicle& x = s->veh[nVeh++];
          x = Vehicle{};
          x.route = (uint8_t)a[0]; x.head = head; x.flags = (uint8_t)b[4]; x.kind = kOnLine;
          x.line.a = (uint8_t)b[0]; x.line.b = (uint8_t)b[1]; x.line.p = (uint8_t)b[2]; x.line.s = (uint16_t)b[3];
          got++;
        }
        return true;
      });
      if (!ok) return -1;
    } else if (is(k, "air")) {
      bool ok = rows(c, [&](Cur& r) {
        int32_t a[5];
        char call[9], rt[11];
        if (!ints(r, a, 5) || !r.eat(',') || !r.str(call, sizeof call) || !r.eat(',') || !r.str(rt, sizeof rt)) return false;
        bool in = a[0] >= -50000 && a[0] <= 50000 && a[1] >= -50000 && a[1] <= 50000 && a[2] >= 0 && a[2] <= 60000 &&
                  a[3] >= 0 && a[3] <= 1000 && a[4] >= -1 && a[4] <= 359;
        if (!in) return true;
        if (fx && fxN < fxMax) {
          FlightFix& f = fx[fxN++];
          f = FlightFix{};
          f.e = a[0]; f.n = a[1]; f.altFt = a[2]; f.gsKt = (uint16_t)a[3]; f.trk = (int16_t)a[4];
          for (uint8_t i = 0; i < sizeof f.call; i++) f.call[i] = call[i];
          for (uint8_t i = 0; i < sizeof f.route; i++) f.route[i] = rt[i];
          f.id = flightCallId(f.call);
        }
        if (s && nAir < kAirMax) {
          Vehicle& x = s->air[nAir++];
          x = Vehicle{};
          x.kind = kFree; x.route = 0xFF; x.head = text(s, call);   // the callsign, the map view's label
          x.free.eDam = (int16_t)(a[0] / 10); x.free.nDam = (int16_t)(a[1] / 10); x.free.trk = (int16_t)a[4];
          x.free.gsKt = (uint16_t)a[3]; x.free.altHft = (int16_t)(a[2] / 100);
        }
        got++;
        return true;
      });
      if (!ok) return -1;
    } else if (is(k, "dep")) {
      bool ok = rows(c, [&](Cur& r) {
        int32_t a[1], b[4];
        uint8_t head;
        if (!ints(r, a, 1) || !r.eat(',') || !label(r, s, &head) || !r.eat(',') || !ints(r, b, 4)) return false;
        if (s && nDep < kDepMax && a[0] >= 0 && a[0] < kRouteMax && b[0] >= 0 && b[0] < kBoardMax && b[1] >= -3600 &&
            b[1] <= 14400 && b[2] >= -3600 && b[2] <= 3600 && b[3] >= 0 && b[3] < 8) {
          s->dep[nDep++] = {(uint8_t)a[0], head, (uint8_t)b[0], (uint8_t)b[3], (int16_t)b[1], (int16_t)b[2]};
          got++;
        }
        return true;
      });
      if (!ok) return -1;
    } else if (!c.skip()) return -1;
  } while (c.eat(','));
  if (!c.eat('}') || ver < 0) return -1;
  if (age < 0 || age > 900) age = 0;
  if (next < kNextMinS) next = kNextMinS;
  if (next > kNextMaxS) next = kNextMaxS;
  if (s) {
    s->nVeh = nVeh; s->nAir = nAir; s->nDep = nDep;
    s->ageS = (uint16_t)age;
    s->atMs = rxMs - (uint32_t)age * 1000;
    if (s->polls < 255) s->polls++;
  }
  if (out) *out = {(uint32_t)next, (uint32_t)age, fxN};
  return got;
}
}  // namespace

int bundleParse(const char* body, uint32_t n, uint16_t v, uint32_t rxMs, TransitState* s, FlightFix* fx, uint8_t fxMax,
                BundleOut* out) {
  int r = parse(body, n, v, rxMs, s, fx, fxMax, out);
  if (r == -1 && s) s->nVeh = s->nAir = s->nDep = 0;   // rows may be half written: none until the next bundle
  return r;
}
