#include "StarWorldGenerationLivePublishBridge.hpp"

namespace Star {

uint64_t WorldGenerationLivePublishBridge::nextToken(
    WorldGenerationPreparedWorldStoragePath const& path,
    WorldGenerationPreparedPayloadView const& payload) {
  uint64_t h = 14695981039346656037ull;
  auto mix = [&](uint64_t v) {
    h ^= v;
    h *= 1099511628211ull;
  };
  mix(path.worldEpoch);
  mix((uint64_t)(uint32_t)path.sector[0]);
  mix((uint64_t)(uint32_t)path.sector[1]);
  // Content-addressed: omit store productId so discard+reapply of the same
  // step delta keeps a stable publishToken (W04-C).
  mix((uint64_t)path.kind);
  mix(payload.contentToken);
  mix(payload.payloadBytes);
  return h ? h : 1;
}

WorldGenerationLivePublishIntent WorldGenerationLivePublishBridge::prepareFromStaged(
    WorldGenerationPreparedSectorStore const& store,
    WorldGenerationPreparedWorldStoragePath const& path,
    WorldGenerationPreparedProductIdentity const& liveIdentity,
    WorldGenerationLivePublishMode mode) {
  WorldGenerationLivePublishIntent intent;
  intent.path = path;
  intent.mode = mode;
  intent.writesWorldStorage = false;

  auto staged = store.staged(path);
  if (!staged) {
    intent.outcome = WorldGenerationLivePublishOutcome::MissingStaged;
    if (mode == WorldGenerationLivePublishMode::LiveDeferred)
      intent.outcome = WorldGenerationLivePublishOutcome::LiveRefused;
    return intent;
  }
  intent.payload = staged->payload;

  if (mode == WorldGenerationLivePublishMode::LiveDeferred) {
    auto handoff = store.probeHandoff(path.worldEpoch, staged->productId, liveIdentity);
    if (handoff.outcome == WorldGenerationPreparedHandoffOutcome::StaleIdentity) {
      intent.outcome = WorldGenerationLivePublishOutcome::StaleIdentity;
      return intent;
    }
    if (handoff.outcome == WorldGenerationPreparedHandoffOutcome::EmptyPayload) {
      intent.outcome = WorldGenerationLivePublishOutcome::EmptyPayload;
      return intent;
    }
    if (handoff.outcome == WorldGenerationPreparedHandoffOutcome::MissingProduct) {
      intent.outcome = WorldGenerationLivePublishOutcome::LiveRefused;
      return intent;
    }
    if (handoff.outcome == WorldGenerationPreparedHandoffOutcome::NotAuthorized
        || !handoff.payload.installAuthorized) {
      // Unauthorized LiveDeferred remains refused (Desktop HOLD / BR-05).
      intent.outcome = WorldGenerationLivePublishOutcome::LiveRefused;
      intent.payload = handoff.payload.productId ? handoff.payload : intent.payload;
      return intent;
    }

    intent.payload = handoff.payload;
    intent.publishToken = nextToken(path, intent.payload);
    intent.outcome = WorldGenerationLivePublishOutcome::AuthorizedSandbox;
    // Authorized sandbox intent: flag true; physical write is FakeStorage only.
    intent.writesWorldStorage = true;
    return intent;
  }

  auto handoff = store.probeHandoff(path.worldEpoch, staged->productId, liveIdentity);
  if (handoff.outcome == WorldGenerationPreparedHandoffOutcome::StaleIdentity) {
    intent.outcome = WorldGenerationLivePublishOutcome::StaleIdentity;
    return intent;
  }
  if (handoff.outcome == WorldGenerationPreparedHandoffOutcome::NotAuthorized) {
    intent.outcome = WorldGenerationLivePublishOutcome::NotAuthorized;
    return intent;
  }
  if (handoff.outcome == WorldGenerationPreparedHandoffOutcome::EmptyPayload) {
    intent.outcome = WorldGenerationLivePublishOutcome::EmptyPayload;
    return intent;
  }
  if (handoff.outcome == WorldGenerationPreparedHandoffOutcome::MissingProduct) {
    intent.outcome = WorldGenerationLivePublishOutcome::MissingStaged;
    return intent;
  }

  intent.payload = handoff.payload;
  intent.publishToken = nextToken(path, intent.payload);
  intent.outcome = WorldGenerationLivePublishOutcome::Prepared;
  intent.writesWorldStorage = false;
  return intent;
}

bool WorldGenerationLivePublishBridge::applyShadow(WorldGenerationLivePublishIntent intent) {
  if (intent.mode != WorldGenerationLivePublishMode::Shadow)
    return false;
  if (intent.outcome != WorldGenerationLivePublishOutcome::Prepared
      && intent.outcome != WorldGenerationLivePublishOutcome::AppliedShadow)
    return false;
  if (intent.writesWorldStorage)
    return false;

  intent.outcome = WorldGenerationLivePublishOutcome::AppliedShadow;
  intent.writesWorldStorage = false;
  WorldGenerationLivePublishJournalEntry entry;
  entry.intent = std::move(intent);
  entry.appliedShadow = true;
  entry.appliedAuthorizedSandbox = false;
  m_journal[entry.intent.path] = entry;
  return true;
}

bool WorldGenerationLivePublishBridge::recordAuthorizedSandbox(WorldGenerationLivePublishIntent intent) {
  if (intent.mode != WorldGenerationLivePublishMode::LiveDeferred)
    return false;
  if (intent.outcome != WorldGenerationLivePublishOutcome::AuthorizedSandbox
      && intent.outcome != WorldGenerationLivePublishOutcome::AppliedAuthorizedSandbox)
    return false;
  if (!intent.writesWorldStorage || !intent.payload.installAuthorized)
    return false;

  intent.outcome = WorldGenerationLivePublishOutcome::AppliedAuthorizedSandbox;
  intent.writesWorldStorage = true;
  WorldGenerationLivePublishJournalEntry entry;
  entry.intent = std::move(intent);
  entry.appliedShadow = false;
  entry.appliedAuthorizedSandbox = true;
  m_journal[entry.intent.path] = entry;
  return true;
}

Maybe<WorldGenerationLivePublishJournalEntry> WorldGenerationLivePublishBridge::journalEntry(
    WorldGenerationPreparedWorldStoragePath const& path) const {
  auto it = m_journal.find(path);
  if (it == m_journal.end())
    return {};
  return it->second;
}

size_t WorldGenerationLivePublishBridge::journalCount() const {
  return m_journal.size();
}

size_t WorldGenerationLivePublishBridge::discardJournalForSector(Vec2I const& sector) {
  List<WorldGenerationPreparedWorldStoragePath> victims;
  for (auto const& entry : m_journal) {
    if (entry.first.sector == sector)
      victims.append(entry.first);
  }
  for (auto const& path : victims)
    m_journal.remove(path);
  return victims.size();
}

bool WorldGenerationLivePublishBridge::discardJournal(
    WorldGenerationPreparedWorldStoragePath const& path) {
  return m_journal.remove(path);
}

WorldGenerationLivePublishIntent WorldGenerationLivePublishBridge::stageAndPrepare(
    WorldGenerationPreparedSectorStore& store, uint64_t worldEpoch,
    WorldGenerationPreparedProductId id, WorldGenerationPreparedProductIdentity const& liveIdentity) {
  auto staged = store.stageHandoff(worldEpoch, id, liveIdentity);
  WorldGenerationLivePublishIntent intent;
  intent.path = staged.path;
  intent.payload = staged.payload;
  intent.mode = WorldGenerationLivePublishMode::Shadow;
  intent.writesWorldStorage = false;
  if (staged.outcome != WorldGenerationPreparedHandoffOutcome::Ready) {
    if (staged.outcome == WorldGenerationPreparedHandoffOutcome::StaleIdentity)
      intent.outcome = WorldGenerationLivePublishOutcome::StaleIdentity;
    else if (staged.outcome == WorldGenerationPreparedHandoffOutcome::NotAuthorized)
      intent.outcome = WorldGenerationLivePublishOutcome::NotAuthorized;
    else if (staged.outcome == WorldGenerationPreparedHandoffOutcome::EmptyPayload)
      intent.outcome = WorldGenerationLivePublishOutcome::EmptyPayload;
    else
      intent.outcome = WorldGenerationLivePublishOutcome::MissingStaged;
    return intent;
  }
  return prepareFromStaged(store, staged.path, liveIdentity, WorldGenerationLivePublishMode::Shadow);
}

}
