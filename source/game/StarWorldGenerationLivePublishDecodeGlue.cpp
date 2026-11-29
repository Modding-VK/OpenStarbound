#include "StarWorldGenerationLivePublishDecodeGlue.hpp"

namespace Star {

WorldGenerationDecodePromotionIdentity WorldGenerationLivePublishDecodeGlue::makeIdentity(
    WorldGenerationLivePublishFakeStorageEnvelope const& env, uint64_t storageEpoch) {
  WorldGenerationDecodePromotionIdentity identity;
  identity.worldEpoch = env.worldEpoch;
  identity.storageEpoch = storageEpoch;
  identity.sector = WorldGenerationLivePublishFakeStorageBridge::sectorKey(env.sector);
  identity.contentVersion = env.contentToken;
  identity.requestTicket = env.publishToken ? env.publishToken : (uint64_t)env.productId;
  return identity;
}

WorldGenerationLivePublishDecodeGlueRecord WorldGenerationLivePublishDecodeGlue::decodeAndPromote(
    WorldGenerationFakeStorage const& storage, WorldGenerationDecodePromotionRegistry& registry,
    uint64_t worldEpoch, Vec2I sector, uint64_t expectedContentToken) {
  WorldGenerationLivePublishDecodeGlueRecord record;
  record.writesWorldStorage = false;

  if (WorldGenerationFakeStorage::WritesWorldStorage) {
    record.outcome = WorldGenerationLivePublishDecodeGlueOutcome::RefusedLiveWrite;
    return record;
  }

  uint64_t storageEpoch = storage.storageEpoch();
  auto bytes = storage.get(worldEpoch, WorldGenerationLivePublishFakeStorageBridge::sectorKey(sector));
  if (!bytes) {
    record.outcome = WorldGenerationLivePublishDecodeGlueOutcome::MissingBytes;
    return record;
  }

  auto env = WorldGenerationLivePublishFakeStorageBridge::decodeTypedTokenBytes(*bytes);
  if (!env) {
    record.outcome = WorldGenerationLivePublishDecodeGlueOutcome::CorruptEnvelope;
    return record;
  }
  if (expectedContentToken != 0 && env->contentToken != expectedContentToken) {
    record.outcome = WorldGenerationLivePublishDecodeGlueOutcome::TokenMismatch;
    return record;
  }

  auto identity = makeIdentity(*env, storageEpoch);
  size_t before = registry.size();
  auto& ticket = registry.request(identity, WorldGenerationDecodeTargetLoad::Prefetch);
  record.reusedExistingTicket = registry.size() == before;

  if (ticket.state() == WorldGenerationDecodePromotionState::PendingDecode) {
    if (!ticket.completeDecode(bytes->size(), env->contentToken)) {
      record.outcome = WorldGenerationLivePublishDecodeGlueOutcome::DecodeFailed;
      return record;
    }
  }

  // Prefetch → Visible without a second producer for the same decode work.
  registry.request(identity, WorldGenerationDecodeTargetLoad::Visible);
  if (!registry.completePromotion(ticket, identity)) {
    if (ticket.state() == WorldGenerationDecodePromotionState::Stale)
      record.outcome = WorldGenerationLivePublishDecodeGlueOutcome::Stale;
    else
      record.outcome = WorldGenerationLivePublishDecodeGlueOutcome::PromoteFailed;
    return record;
  }

  record.outcome = WorldGenerationLivePublishDecodeGlueOutcome::Promoted;
  record.contentToken = ticket.contentToken();
  record.decodedBytes = ticket.decodedBytes();
  record.writesWorldStorage = false;
  return record;
}

}
