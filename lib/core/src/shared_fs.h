#pragma once
#include <stdint.h>
#include "asset.h"

// The seller's LittleFS volume, kept mounted and shared (docs/adr/0011-sdc2-stock-slot-and-fs.md): our own files may
// go next to the seller's only after a full backup was read (GET /api/stock/fs) and while the volume keeps room for
// the seller. Never formatted.
//   stock        no backup read yet: we read the volume, never write it
//   shared       our writes are allowed
//   shared_full  free space below kSharedFreeMin: our writes are refused, the seller keeps the rest
// The largest single write of ours is a picture (kAssetMaxFileB, streamed to /asset.tmp next to the old one); after it
// the seller still has 64 KiB for its own config saves.
static constexpr uint32_t kSharedFreeMin = kAssetMaxFileB + 65536;

inline const char* sharedFsName(bool backedUp, uint32_t total, uint32_t used) {
  if (!backedUp) return "stock";
  return used <= total && total - used >= kSharedFreeMin ? "shared" : "shared_full";
}
