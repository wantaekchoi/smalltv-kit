#pragma once
#include <stdint.h>

// The core's poll schedule (ADR-0005 decision 8, spec 9, research 05/06). A feature that polls owns one PollSlot;
// the core decides when its poll() runs, with three rules in this one place:
//   R1 held: the backlight level in force is 0 (or no network): no poll starts.
//   R2 seen: none of the feature's components is on the screen and it cannot take the screen over: skipped.
//   R3 night: every wait is kNightStretch times longer, multiplied at each check so it lifts the moment night ends.
// One request at a time: while a feature's poll is under way (it returned 0) it alone is called, every loop.
static constexpr uint32_t kNightStretch = 4;

struct PollSlot {
  uint32_t lastMs;   // when its last poll started
  uint32_t waitMs;   // what that poll asked for (0 = at once; a feature sets 0 itself when what it polls for changed, also during its request)
};

inline bool pollDue(uint32_t last, uint32_t wait, uint32_t now, bool night, bool held, bool seen) {
  return !held && seen && now - last >= (night ? wait * kNightStretch : wait);
}

static constexpr uint8_t kPollNone = 0xFF;

// One loop's polls over features 0..n-1. slot(i): its PollSlot* (nullptr = it does not poll); seen(i): R2;
// poll(i): runs it, returns ms to its next poll or 0 while its request is under way. busy: the one under way.
template <class Slot, class Seen, class Poll>
void pollTurn(uint8_t n, uint8_t& busy, uint32_t now, bool night, bool held, Slot slot, Seen seen, Poll poll) {
  if (busy != kPollNone) {
    if (uint32_t w = poll(busy)) {
      if (slot(busy)->waitMs) slot(busy)->waitMs = w;   // 0: changed meanwhile, asked again at once
      busy = kPollNone;
    }
    return;
  }
  for (uint8_t i = 0; i < n; i++) {
    PollSlot* s = slot(i);
    if (!s || !pollDue(s->lastMs, s->waitMs, now, night, held, seen(i))) continue;
    s->lastMs = now;
    if (uint32_t w = poll(i)) s->waitMs = w;
    else { busy = i; s->waitMs = 1; }   // not 0, so a 0 set while it is under way shows
    return;   // one start a loop
  }
}

// How long the loop may sleep before a poll needs it: 1 while a request is under way, else until the first due
// poll (capped by cap; held or nothing seen = cap).
template <class Slot, class Seen>
uint32_t pollSleepMs(uint8_t n, uint8_t busy, uint32_t now, bool night, bool held, Slot slot, Seen seen, uint32_t cap) {
  if (busy != kPollNone) return 1;
  if (held) return cap;
  for (uint8_t i = 0; i < n; i++) {
    PollSlot* s = slot(i);
    if (!s || !seen(i)) continue;
    uint32_t wait = night ? s->waitMs * kNightStretch : s->waitMs, gone = now - s->lastMs;
    if (gone >= wait) return 0;
    if (wait - gone < cap) cap = wait - gone;
  }
  return cap;
}
