#pragma once
#include <stdint.h>
#include "manifest.h"
#include "image_check.h"

// One LAN update upload (ADR-0010): what to write, when to commit, what to answer. The caller hashes,
// writes to the core Updater and commits; this decides. The Updater commits on end() as soon as it holds
// all `size` bytes, so the last image byte is held back here until size, hash and image header have all
// passed: until the commit, any end() the caller makes to abort finds the update unfinished and commits
// nothing.
enum class UpSt : uint8_t { Idle, Rejected, Writing, Done };
enum class UpErr : uint8_t { None, Ok, Header, Manifest, NoFile, Image, Size, Hash, Flash, Aborted, Host };
struct UpSession {
  UpSt st;
  UpErr err;
  ManErr man;             // the manifest error when err == Manifest
  uint32_t seq, size, got;   // from the manifest; bytes received so far
  uint8_t sha[32];        // manifest digest
  uint8_t held;           // the last image byte, written by the caller only after upEnd returned true
  bool (*hdrOk)(const uint8_t*, uint32_t);   // the first chunk's check (upStart)
};

void upReset(UpSession& s);   // Idle, for the next request
// START of the firmware part. Only from Idle: a second part in the same POST keeps the first decision.
// Writing only when headerOk (X-SmallTV: 1) and e == Ok; then m gives seq, size and digest. imageOk checks the first
// chunk: the ESP8266 image header by default, the chip adapter's own on another chip (src/hal/esp32/lan_update.cpp).
void upStart(UpSession& s, bool headerOk, ManErr e, const Manifest& m, bool (*imageOk)(const uint8_t*, uint32_t) = imageHeaderOk);
// A data chunk of n bytes. Returns how many of its first bytes to write now (n, or n - 1 for the chunk
// that completes the image), or -1 when the upload is rejected (now or before): then nothing more is
// hashed or written. When the result is >= 0 the caller hashes all n bytes. The first chunk must pass
// upStart's imageOk; a chunk past the manifest size rejects with Size.
int32_t upChunk(UpSession& s, const uint8_t* b, uint32_t n);
// END of the part: true when got == size and digest == the manifest's; the caller then writes `held` and
// commits, and reports upCommitted or upFail(Flash). Otherwise Rejected with Size or Hash.
bool upEnd(UpSession& s, const uint8_t digest[32]);
void upCommitted(UpSession& s);   // Writing -> Done
// Idle or Writing -> Rejected e (no firmware part, Updater begin/write/commit failed, connection lost).
// A request already decided keeps its first reason.
void upFail(UpSession& s, UpErr e);
// Answer for the request: "ok", "header", "host", a manErrName, "no_file", "image", "size", "hash", "flash",
// "aborted", or "none" before any decision.
const char* upErrName(const UpSession& s);
int upHttpCode(const UpSession& s);   // 200 ok; 403 header, host or seq; 500 flash; 400 the rest
