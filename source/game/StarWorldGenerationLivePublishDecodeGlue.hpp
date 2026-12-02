#pragma once

#include <cstdint>

#include "StarWorldGenerationDecodePromotion.hpp"
#include "StarWorldGenerationFakeStorage.hpp"
#include "StarWorldGenerationLivePublishFakeStorage.hpp"

namespace Star {

// H1 m25 cloud-safe glue (contrato H2): FakeStorage envelope H1LPFS01 →
// DecodePromotion completeDecode + completePromotion. Never writes WorldStorage.

enum class WorldGenerationLivePublishDecodeGlueOutcome : uint8_t {
  Promoted = 0,
  MissingBytes,
  CorruptEnvelope,
  DecodeFailed,
  PromoteFailed,
  Stale,
  TokenMismatch,
  RefusedLiveWrite
};

struct WorldGenerationLivePublishDecodeGlueRecord {
  WorldGenerationLivePublishDecodeGlueOutcome outcome =
      WorldGenerationLivePublishDecodeGlueOutcome::MissingBytes;
  uint64_t contentToken = 0;
  size_t decodedBytes = 0;
  bool reusedExistingTicket = false;
  // Always false — FakeStorage + DecodePromotion are shadow-only.
  bool writesWorldStorage = false;
};

class WorldGenerationLivePublishDecodeGlue {
public:
  static WorldGenerationDecodePromotionIdentity makeIdentity(
      WorldGenerationLivePublishFakeStorageEnvelope const& env, uint64_t storageEpoch);

  // loadAndVerify path → Prefetch request → completeDecode → Visible promote.
  // Asserts FakeStorage::WritesWorldStorage == false; never touches live WS.
  static WorldGenerationLivePublishDecodeGlueRecord decodeAndPromote(
      WorldGenerationFakeStorage const& storage, WorldGenerationDecodePromotionRegistry& registry,
      uint64_t worldEpoch, Vec2I sector, uint64_t expectedContentToken = 0);
};

}
