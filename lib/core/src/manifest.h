#pragma once
#include <stdint.h>

// LAN update manifest (ADR-0010): exactly 52 bytes little-endian, no signature. Sent base64 in the
// X-Manifest header; tools/make_manifest.py makes it. fmt 1 (the first version) is refused.
struct Manifest { uint32_t magic, fmt, seq, size; uint8_t sha256[32]; uint32_t flags; };
static constexpr uint32_t kManMagic = 0x34565453 /* 'STV4' */, kManFmt = 2, kManLen = 52;
enum class ManErr : uint8_t { Ok, Base64, Length, Magic, Fmt, Flags, Size, Seq, Board };

// Order: base64 -> length (exactly 52) -> magic -> fmt -> flags 0 -> size (0 < size <= maxSize)
// -> seq (> curSeq). On failure *out is untouched.
ManErr manifestCheck(const char* b64, uint32_t b64Len, uint32_t curSeq, uint32_t maxSize, Manifest* out);
const char* manErrName(ManErr e);
// The board travels next to the 52 bytes, not in them (the format every installed device checks): the
// X-Board header, line 2 of firmware.manifest. True only when sent (len bytes, no NUL needed) equals mine;
// missing or empty is false. The caller checks it before manifestCheck and answers Board on false.
bool manifestBoardOk(const char* sent, uint32_t len, const char* mine);
