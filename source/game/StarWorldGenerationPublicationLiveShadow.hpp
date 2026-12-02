#pragma once

#include "StarWorldGenerationFakeStorage.hpp"
#include "StarWorldGenerationLivePublishBridge.hpp"
#include "StarWorldGenerationLivePublishFakeStorage.hpp"
#include "StarWorldGenerationPublicationPass.hpp"
#include "StarWorldGenerationShadowIntegration.hpp"

#include <cstdint>
#include <utility>

namespace Star {

// H3 consumer of H1 live-publish: Shadow path unchanged. LiveDeferred without
// authorize stays LiveRefused. Authorized LiveDeferred → AuthorizedSandbox
// intent (writesWorldStorage=true) applied via FakeStorage only (physical
// FakeStorage::WritesWorldStorage remains false — no OS WorldStorage).
enum class WorldGenerationPublicationLiveShadowStatus : uint8_t {
  Ok = 0,
  FrontierNotConfirmed = 1,
  PrepareFailed = 2,
  ApplyFailed = 3,
  LiveRefused = 4,
  WroteWorldStorage = 5,
  Busy = 6,
  IntegrationFailed = 7,
  Error = 8,
  AuthorizedSandboxApplied = 9
};

enum class WorldGenerationPublicationLiveShadowStage : uint8_t {
  CaveLiquidPlan = 1,
  FinalizePlan = 2,
  FloraSpawnPlan = 3,
  ReplaceBiomePlan = 4,
  TmxStaticProduct = 5,
  TmxBindingPlan = 6,
  StructureCommandPlan = 7,
  StructureBatchStaging = 8,
  PublicationPass = 9,
  ShadowIoUnit = 10
};

struct WorldGenerationPublicationLiveShadowResult {
  WorldGenerationPublicationLiveShadowStatus status =
      WorldGenerationPublicationLiveShadowStatus::Error;
  WorldGenerationLivePublishIntent intent;
  WorldGenerationPreparedProductId productId = 0;
  // Physical OS WorldStorage write — always false on cloud-safe paths.
  bool writesWorldStorage = false;
  WorldGenerationLivePublishFakeStorageRecord fakeRecord;
};

class WorldGenerationPublicationLiveShadowHarness {
public:
  explicit WorldGenerationPublicationLiveShadowHarness(String worldId)
    : m_integration(std::move(worldId)) {}

  WorldGenerationPreparedSectorStore& store() { return m_store; }
  WorldGenerationPreparedSectorStore const& store() const { return m_store; }
  WorldGenerationLivePublishBridge& bridge() { return m_bridge; }
  WorldGenerationLivePublishBridge const& bridge() const { return m_bridge; }
  WorldGenerationFakeStorage& fakeStorage() { return m_fake; }
  WorldGenerationFakeStorage const& fakeStorage() const { return m_fake; }
  WorldGenerationShadowIntegrationHarness& integration() { return m_integration; }
  WorldGenerationShadowIntegrationHarness const& integration() const {
    return m_integration;
  }
  size_t appliedCount() const { return m_bridge.journalCount(); }

  // Stage a typed StepDelta for any H3 kernel/MD stage and apply Shadow publish.
  WorldGenerationPublicationLiveShadowResult publishStepDelta(
      uint64_t worldEpoch,
      WorldGenerationPreparedProductIdentity identity,
      WorldGenerationPublicationLiveShadowStage stage,
      uint64_t readSetToken,
      uint64_t writeSetToken,
      uint64_t semanticVersion,
      size_t deltaBytes) {
    WorldGenerationPreparedStepDeltaPayload payload;
    payload.stageCode = (uint8_t)stage;
    payload.readSetToken = readSetToken;
    payload.writeSetToken = writeSetToken;
    payload.semanticVersion = semanticVersion;
    payload.deltaBytes = deltaBytes;

    auto product = WorldGenerationPreparedSectorStore::makeStepDelta(identity, payload);
    auto id = m_store.put(std::move(product));
    auto intent = m_bridge.stageAndPrepare(m_store, worldEpoch, id, identity);
    return finishShadow(intent, id);
  }

  // Confirmed WT-04 frontier → PublicationPass StepDelta → applyShadow.
  WorldGenerationPublicationLiveShadowResult publishConfirmedPass(
      WorldGenerationPublicationPass const& pass,
      uint64_t worldEpoch,
      WorldGenerationPreparedProductIdentity identity,
      uint64_t structureEpoch,
      uint64_t bindingSeed) {
    if (!pass.frontierConfirmed() || !pass.staging().committed()) {
      WorldGenerationPublicationLiveShadowResult result;
      result.status = WorldGenerationPublicationLiveShadowStatus::FrontierNotConfirmed;
      result.writesWorldStorage = false;
      return result;
    }

    uint64_t writeSetToken = 14695981039346656037ull;
    auto mix = [&](uint64_t v) {
      writeSetToken ^= v;
      writeSetToken *= 1099511628211ull;
    };
    mix(structureEpoch);
    mix(bindingSeed);
    mix(pass.stats().batchesApplied);
    mix(pass.stats().commandsApplied);
    mix(pass.stats().deferredDirtyCells);
    mix((uint64_t)pass.deferredDirty().collisionDirty.size());
    mix((uint64_t)pass.deferredDirty().notificationCells.size());
    // A2-MD-07 MD07-PASS-SHADOW-PHASE-TOKEN: compact phaseIndex enters shadow writeSetToken.
    mix(pass.stats().phaseIndex);

    return publishStepDelta(worldEpoch, identity,
        WorldGenerationPublicationLiveShadowStage::PublicationPass,
        structureEpoch, writeSetToken ? writeSetToken : 1, bindingSeed,
        (size_t)pass.stats().deferredDirtyCells * 8u + 32u);
  }

  // Unauthorized LiveDeferred → LiveRefused (intent writes false).
  WorldGenerationPublicationLiveShadowResult refuseLiveDeferred(
      uint64_t worldEpoch,
      WorldGenerationPreparedProductIdentity identity,
      uint64_t contentToken,
      size_t payloadBytes) {
    auto product = WorldGenerationPreparedSectorStore::makeTerrainFields(
        identity, contentToken, payloadBytes);
    auto id = m_store.put(std::move(product));
    auto staged = m_store.stageHandoff(worldEpoch, id, identity);
    WorldGenerationPublicationLiveShadowResult result;
    result.productId = id;
    result.writesWorldStorage = false;
    if (staged.outcome != WorldGenerationPreparedHandoffOutcome::Ready) {
      result.status = WorldGenerationPublicationLiveShadowStatus::PrepareFailed;
      result.intent.path = staged.path;
      result.intent.payload = staged.payload;
      result.intent.mode = WorldGenerationLivePublishMode::LiveDeferred;
      result.intent.outcome = WorldGenerationLivePublishOutcome::LiveRefused;
      return result;
    }
    result.intent = m_bridge.prepareFromStaged(
        m_store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
    if (result.intent.outcome != WorldGenerationLivePublishOutcome::LiveRefused
        || result.intent.writesWorldStorage) {
      result.status = result.intent.writesWorldStorage
          ? WorldGenerationPublicationLiveShadowStatus::WroteWorldStorage
          : WorldGenerationPublicationLiveShadowStatus::Error;
      return result;
    }
    result.status = WorldGenerationPublicationLiveShadowStatus::LiveRefused;
    return result;
  }

  // Authorized LiveDeferred → AuthorizedSandbox intent + FakeStorage apply.
  // Intent.writesWorldStorage=true; physical OS write stays false.
  WorldGenerationPublicationLiveShadowResult publishAuthorizedLiveDeferred(
      uint64_t worldEpoch,
      WorldGenerationPreparedProductIdentity identity,
      uint64_t contentToken,
      size_t payloadBytes) {
    auto product = WorldGenerationPreparedSectorStore::makeTerrainFields(
        identity, contentToken, payloadBytes);
    auto id = m_store.put(std::move(product));
    WorldGenerationPublicationLiveShadowResult result;
    result.productId = id;
    result.writesWorldStorage = false;
    if (!m_store.authorizeLiveInstall(id)) {
      result.status = WorldGenerationPublicationLiveShadowStatus::PrepareFailed;
      return result;
    }
    auto staged = m_store.stageHandoff(worldEpoch, id, identity);
    if (staged.outcome != WorldGenerationPreparedHandoffOutcome::Ready) {
      result.status = WorldGenerationPublicationLiveShadowStatus::PrepareFailed;
      result.intent.path = staged.path;
      result.intent.payload = staged.payload;
      result.intent.mode = WorldGenerationLivePublishMode::LiveDeferred;
      return result;
    }
    result.intent = m_bridge.prepareFromStaged(
        m_store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
    if (result.intent.outcome != WorldGenerationLivePublishOutcome::AuthorizedSandbox
        || !result.intent.writesWorldStorage || !result.intent.payload.installAuthorized) {
      result.status = WorldGenerationPublicationLiveShadowStatus::PrepareFailed;
      return result;
    }
    result.fakeRecord = WorldGenerationLivePublishFakeStorageBridge::applyAuthorizedSandbox(
        m_bridge, m_fake, result.intent, &m_store);
    if (result.fakeRecord.outcome != WorldGenerationLivePublishFakeStorageOutcome::Committed
        || result.fakeRecord.writesWorldStorage) {
      result.status = result.fakeRecord.writesWorldStorage
          ? WorldGenerationPublicationLiveShadowStatus::WroteWorldStorage
          : WorldGenerationPublicationLiveShadowStatus::ApplyFailed;
      return result;
    }
    auto entry = m_bridge.journalEntry(result.intent.path);
    if (!entry || !entry->appliedAuthorizedSandbox
        || entry->intent.outcome != WorldGenerationLivePublishOutcome::AppliedAuthorizedSandbox
        || !entry->intent.writesWorldStorage) {
      result.status = WorldGenerationPublicationLiveShadowStatus::ApplyFailed;
      return result;
    }
    result.intent = entry->intent;
    // Physical OS WorldStorage remains false; intent flag stays true.
    result.writesWorldStorage = false;
    result.status = WorldGenerationPublicationLiveShadowStatus::AuthorizedSandboxApplied;
    return result;
  }

  // Confirmed pass → authorize StepDelta → LiveDeferred FakeStorage sandbox.
  WorldGenerationPublicationLiveShadowResult publishConfirmedPassAuthorizedSandbox(
      WorldGenerationPublicationPass const& pass,
      uint64_t worldEpoch,
      WorldGenerationPreparedProductIdentity identity,
      uint64_t structureEpoch,
      uint64_t bindingSeed) {
    WorldGenerationPublicationLiveShadowResult result;
    result.writesWorldStorage = false;
    if (!pass.frontierConfirmed() || !pass.staging().committed()) {
      result.status = WorldGenerationPublicationLiveShadowStatus::FrontierNotConfirmed;
      return result;
    }

    uint64_t writeSetToken = 14695981039346656037ull;
    auto mix = [&](uint64_t v) {
      writeSetToken ^= v;
      writeSetToken *= 1099511628211ull;
    };
    mix(structureEpoch);
    mix(bindingSeed);
    mix(pass.stats().batchesApplied);
    mix(pass.stats().commandsApplied);
    mix(pass.stats().deferredDirtyCells);
    // A2-MD-07 MD07-PASS-SHADOW-PHASE-TOKEN: keep AuthorizedSandbox token in lockstep.
    mix(pass.stats().phaseIndex);

    WorldGenerationPreparedStepDeltaPayload payload;
    payload.stageCode = (uint8_t)WorldGenerationPublicationLiveShadowStage::PublicationPass;
    payload.readSetToken = structureEpoch;
    payload.writeSetToken = writeSetToken ? writeSetToken : 1;
    payload.semanticVersion = bindingSeed;
    payload.deltaBytes = (size_t)pass.stats().deferredDirtyCells * 8u + 32u;

    auto product = WorldGenerationPreparedSectorStore::makeStepDelta(identity, payload);
    auto id = m_store.put(std::move(product));
    result.productId = id;
    if (!m_store.authorizeLiveInstall(id)) {
      result.status = WorldGenerationPublicationLiveShadowStatus::PrepareFailed;
      return result;
    }
    auto staged = m_store.stageHandoff(worldEpoch, id, identity);
    if (staged.outcome != WorldGenerationPreparedHandoffOutcome::Ready) {
      result.status = WorldGenerationPublicationLiveShadowStatus::PrepareFailed;
      result.intent.path = staged.path;
      result.intent.payload = staged.payload;
      return result;
    }
    result.intent = m_bridge.prepareFromStaged(
        m_store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
    if (result.intent.outcome != WorldGenerationLivePublishOutcome::AuthorizedSandbox
        || !result.intent.writesWorldStorage) {
      result.status = WorldGenerationPublicationLiveShadowStatus::PrepareFailed;
      return result;
    }
    result.fakeRecord = WorldGenerationLivePublishFakeStorageBridge::applyAuthorizedSandbox(
        m_bridge, m_fake, result.intent, &m_store);
    if (result.fakeRecord.outcome != WorldGenerationLivePublishFakeStorageOutcome::Committed
        || result.fakeRecord.writesWorldStorage) {
      result.status = result.fakeRecord.writesWorldStorage
          ? WorldGenerationPublicationLiveShadowStatus::WroteWorldStorage
          : WorldGenerationPublicationLiveShadowStatus::ApplyFailed;
      return result;
    }
    auto entry = m_bridge.journalEntry(result.intent.path);
    if (!entry || !entry->appliedAuthorizedSandbox) {
      result.status = WorldGenerationPublicationLiveShadowStatus::ApplyFailed;
      return result;
    }
    result.intent = entry->intent;
    result.writesWorldStorage = false;
    result.status = WorldGenerationPublicationLiveShadowStatus::AuthorizedSandboxApplied;
    return result;
  }

  // After Shadow apply: ingest WT-04 frontier into IO-03/IO-05 shadow unit.
  WorldGenerationPublicationLiveShadowStatus deliverIoAfterShadow(
      WorldGenerationPublicationPass const& pass,
      Vec2U sector,
      uint64_t tilesContentVersion,
      ByteArray tilesBytes) {
    if (!pass.frontierConfirmed())
      return WorldGenerationPublicationLiveShadowStatus::FrontierNotConfirmed;
    // Require at least one applied shadow journal entry before IO unit.
    if (m_bridge.journalCount() == 0)
      return WorldGenerationPublicationLiveShadowStatus::ApplyFailed;

    auto status = m_integration.ingestPublicationFrontier(
        pass, sector, tilesContentVersion, std::move(tilesBytes));
    if (status != WorldGenerationShadowIntegrationStatus::Ok)
      return WorldGenerationPublicationLiveShadowStatus::IntegrationFailed;
    status = m_integration.commitCheckpointUnit();
    if (status != WorldGenerationShadowIntegrationStatus::Ok)
      return WorldGenerationPublicationLiveShadowStatus::IntegrationFailed;
    status = m_integration.deliverInitialPacket();
    if (status != WorldGenerationShadowIntegrationStatus::Ok)
      return WorldGenerationPublicationLiveShadowStatus::IntegrationFailed;
    return WorldGenerationPublicationLiveShadowStatus::Ok;
  }

private:
  WorldGenerationPublicationLiveShadowResult finishShadow(
      WorldGenerationLivePublishIntent intent, WorldGenerationPreparedProductId id) {
    WorldGenerationPublicationLiveShadowResult result;
    result.intent = intent;
    result.productId = id;
    result.writesWorldStorage = intent.writesWorldStorage;
    if (intent.writesWorldStorage) {
      result.status = WorldGenerationPublicationLiveShadowStatus::WroteWorldStorage;
      return result;
    }
    if (intent.outcome != WorldGenerationLivePublishOutcome::Prepared) {
      result.status = WorldGenerationPublicationLiveShadowStatus::PrepareFailed;
      return result;
    }
    if (!m_bridge.applyShadow(intent)) {
      result.status = WorldGenerationPublicationLiveShadowStatus::ApplyFailed;
      return result;
    }
    auto entry = m_bridge.journalEntry(intent.path);
    if (!entry || !entry->appliedShadow || entry->intent.writesWorldStorage) {
      result.status = entry && entry->intent.writesWorldStorage
          ? WorldGenerationPublicationLiveShadowStatus::WroteWorldStorage
          : WorldGenerationPublicationLiveShadowStatus::ApplyFailed;
      result.writesWorldStorage = entry ? entry->intent.writesWorldStorage : false;
      return result;
    }
    result.intent = entry->intent;
    result.writesWorldStorage = false;
    result.status = WorldGenerationPublicationLiveShadowStatus::Ok;
    return result;
  }

  WorldGenerationPreparedSectorStore m_store;
  WorldGenerationLivePublishBridge m_bridge;
  WorldGenerationFakeStorage m_fake;
  WorldGenerationShadowIntegrationHarness m_integration;
};

}
