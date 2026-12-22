// The feeds feature's device part: each src name on the screen asked from the self-hosted relay (relay/relay.py
// GET /d/<name>?k=), one at a time over plain HTTP, into its slot; /api/diag fields; the slots' gens each frame.
#include <Arduino.h>
#include <string.h>
#include "feature_api.h"
#include "feeds.h"
#include "feeds_secret.h"   // FEEDS_HOST, FEEDS_TOKEN: feature.py

namespace {
constexpr uint32_t kLimitMs = 8000;           // the whole request; no loop turn waits but the connect (http_get.h)
constexpr uint32_t kEveryMs = 60000;          // a round over the slots (the relay caches; its adapters set the pace)
constexpr uint32_t kNextMs = 300;             // between slots of one round
constexpr uint8_t kBackoffMin[] = {1, 2, 4, 8};

PollSlot g_slot;
uint8_t g_at;                // the slot being asked, or the next one
bool g_asking, g_again;      // g_again: the names changed, the next request starts the round over
uint32_t g_fails, g_okN, g_bytes;
const char* g_err = "none";
int16_t g_code;
char g_asked[kSrcName];     // the name asked for: a screen change meanwhile drops the answer

void path(char* out, size_t cap) { snprintf_P(out, cap, PSTR("/d/%s?k=%s"), g_asked, FEEDS_TOKEN); }   // PSTR: .rodata is RAM

// The screen's src names into the slots: a slot whose name changed forgets its answer and is asked at once.
void tick() {
  const Screen& sc = core::screen();
  bool changed = false;
  for (uint8_t i = 0; i < kSrcMax; i++) {
    if (strncmp(g_feeds[i].name, sc.src[i], kSrcName) == 0) continue;
    memcpy(g_feeds[i].name, sc.src[i], kSrcName);
    feedClear(i);
    changed = true;
  }
  if (changed) { g_slot.waitMs = 0; g_again = true; }
}

// The next named slot from g_at on, or kSrcMax.
uint8_t nextNamed(uint8_t from) {
  for (uint8_t i = from; i < kSrcMax; i++) if (g_feeds[i].name[0]) return i;
  return kSrcMax;
}

uint32_t poll() {
  if (!FEEDS_TOKEN[0]) { g_err = "no_host"; return kEveryMs * 10; }
  if (!g_asking) {
    if (g_again) { g_again = false; g_at = 0; g_fails = 0; }
    g_at = nextNamed(g_at);
    if (g_at >= kSrcMax) { g_at = 0; return kEveryMs; }   // nothing named (R2 keeps it from here without items)
    memcpy(g_asked, g_feeds[g_at].name, kSrcName);
    core::httpStart(FEEDS_HOST, path, kLimitMs);
    g_asking = true;
  }
  char* body = (char*)core::scratch();   // lent: written only in the turn that finishes, parsed in it
  const HttpGet* r = core::httpStep(body);
  if (!r) return 0;
  g_asking = false;
  g_code = r->code;
  bool ok = false;
  const char* why;
  if (r->code != 200) g_err = r->code < 0 ? "net" : "http";
  else if (r->n > kFeedMax) g_err = "too_big";
  else if (strncmp(g_asked, g_feeds[g_at].name, kSrcName) != 0) g_err = "moved";   // asked again on the next round
  else if ((why = feedParse(body, r->n, g_at))) g_err = why;   // "format", "full"
  else ok = true;
  g_bytes = r->n;
  if (ok) { g_err = "ok"; g_okN++; g_fails = 0; }
  else g_fails++;
  uint8_t next = nextNamed((uint8_t)(g_at + 1));
  if (next < kSrcMax) { g_at = next; return kNextMs; }
  g_at = 0;
  return ok || !g_fails ? kEveryMs : kBackoffMin[g_fails < 4 ? g_fails - 1 : 3] * 60000UL;
}

static_assert(core::scratchBytes() >= kFeedMax + 1, "scratch holds the body");

void frame(Frame& f) { for (uint8_t i = 0; i < kSrcMax; i++) frameFeeds(f)[i] = g_feeds[i].gen; }

// ok = answers held now, err = last outcome ("none", "ok", "net", "http", "too_big", "moved", "format", "full", "no_host"),
// code = its HTTP status, fails = failures in a row, oks = answers since boot, bytes = the last body.
void diag(DiagOut& d) {
  uint8_t held = 0;
  for (uint8_t i = 0; i < kSrcMax; i++) held += g_feeds[i].ok;
  d.addP(PSTR(",\"fd_ok\":%u,\"fd_err\":\"%s\",\"fd_code\":%d,\"fd_fails\":%lu,\"fd_oks\":%lu,\"fd_bytes\":%lu"), held, g_err,
        g_code, (unsigned long)g_fails, (unsigned long)g_okN, (unsigned long)g_bytes);
}

uint8_t status(const char** why) {
  if (strcmp(g_err, "none") == 0 || strcmp(g_err, "ok") == 0) return kStatusOk;
  *why = g_err;
  return kStatusWarning;
}
}  // namespace

//                      name     setup    loop  poll  slot     diag  status  frame  step     shows    takeover overlay  overlayBox
SMALLTV_FEATURE(feeds) = {"feeds", nullptr, tick, poll, &g_slot, diag, status, frame, nullptr, nullptr, nullptr, nullptr, {0, 0, 0, 0}};
