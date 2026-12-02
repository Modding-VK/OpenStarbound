#pragma once

#include "StarWorldGenerationLivePublishBridge.hpp"
#include "StarWorldGenerationLivePublishWorldStorage.hpp"
#include "StarWorldGenerationPreparedSector.hpp"

#include <cstdint>

// A2 residual R6 — observe/wrap PreparedSectorStore → LivePublishBridge →
// WsInstall (C4 prepared_stream_action). FakeHost cloud-safe + Desktop sameWs.
// Product unchanged. RuntimeWire default OFF. DenseUint32 OFF.
// Ban: authorize-as-install · R2 cite-only-as-Ok · R5 L5 as Prepared Ok ·
// tip H1 product · G-LIVE one-shot alone-as-ACEITA.
// Cite: internal/h0-a2-r6-tip-kickoff-pack-9897baaa-2026-12-01.md

namespace Star {

struct WorldGenerationA2R6PreparedFlags {
  static constexpr bool DenseUint32 = false;
  static constexpr bool RuntimeWireDefaultOn = false;
  static constexpr bool AllowsAuthorizeAsInstall = false;
  static constexpr bool AllowsR2CiteAsOk = false;
  static constexpr bool AllowsR5L5AsPrepared = false;
  static constexpr bool OpensPrograms = false;
  static constexpr bool RequiresGui = false;
};

struct WorldGenerationA2R6PreparedTokens {
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* MissNoHandoff = "HARNESS_MISS_NO_HANDOFF";
  static constexpr char const* MissAuthorizeProxy = "HARNESS_MISS_AUTHORIZE_PROXY";
  static constexpr char const* MissNoSameWs = "HARNESS_MISS_NO_SAME_WS";
  static constexpr char const* MissCiteOnly = "HARNESS_MISS_CITE_ONLY";
  static constexpr char const* MissNoLiveInstall = "HARNESS_MISS_NO_LIVE_INSTALL";
  static constexpr char const* SkipNoAssets = "HARNESS_SKIP_NO_ASSETS";
  static constexpr char const* Probe = "world_generation_a2_r6_prepared_stream_probe";
};

struct WorldGenerationA2R6PreparedStreamAction {
  unsigned handoffReady = 0;
  unsigned preparedStreamAction = 0; // C4
  unsigned sameWs = 0;
  unsigned authorizeProxy = 0; // must 0
  unsigned citeOnlyProxy = 0;  // must 0
  unsigned r5L5Proxy = 0;      // must 0
  unsigned runtimeWire = 0;    // must 0
  unsigned authFlagOnly = 0;
  unsigned writesWorldStorageReady = 0; // must 0 for Ready
  unsigned streamEvidence = 0;
  char const* token = WorldGenerationA2R6PreparedTokens::MissNoHandoff;

  // TIP_OK_R6_SHAPE / ACEITA_R6 predicate (Desktop ORDER; Fake may unit-test shape)
  bool aceitaOk() const {
    return handoffReady >= 1 && preparedStreamAction >= 1 && sameWs >= 1
        && authorizeProxy == 0 && citeOnlyProxy == 0 && r5L5Proxy == 0 && runtimeWire == 0
        && authFlagOnly >= 1 && writesWorldStorageReady == 0 && streamEvidence >= 1
        && token == WorldGenerationA2R6PreparedTokens::Ok
        && !WorldGenerationA2R6PreparedFlags::DenseUint32
        && !WorldGenerationA2R6PreparedFlags::RuntimeWireDefaultOn
        && !WorldGenerationA2R6PreparedFlags::AllowsAuthorizeAsInstall
        && !WorldGenerationA2R6PreparedFlags::AllowsR2CiteAsOk
        && !WorldGenerationA2R6PreparedFlags::AllowsR5L5AsPrepared;
  }
};

// Cloud-safe Fake glue: real PreparedSectorStore + Bridge + WsInstall FakeHost.
class WorldGenerationA2R6PreparedStreamFakeHost {
public:
  WorldGenerationPreparedProductIdentity sampleIdentity() const {
    return WorldGenerationPreparedProductIdentity{{0, 0}, 1, 2, 3};
  }

  // Happy path: Ready → authorize flag → AuthorizedSandbox → WsInstall FakeHost.
  WorldGenerationA2R6PreparedStreamAction runStageAuthorizeWsInstall() {
    WorldGenerationA2R6PreparedStreamAction line;
    line.runtimeWire = WorldGenerationA2R6PreparedFlags::RuntimeWireDefaultOn ? 1u : 0u;

    WorldGenerationPreparedSectorStore store;
    WorldGenerationLivePublishBridge bridge;
    WorldGenerationLivePublishWsInstall install;
    WorldGenerationLivePublishWsFakeHost host;
    auto identity = sampleIdentity();
    auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, 0x45u, 64));

    if (!store.authorizeLiveInstall(id)) {
      line.token = WorldGenerationA2R6PreparedTokens::MissNoHandoff;
      return line;
    }
    line.authFlagOnly = 1;

    auto staged = store.stageHandoff(1, id, identity);
    if (staged.outcome != WorldGenerationPreparedHandoffOutcome::Ready) {
      line.token = WorldGenerationA2R6PreparedTokens::MissNoHandoff;
      return line;
    }
    line.handoffReady = 1;
    line.writesWorldStorageReady = staged.writesWorldStorage ? 1u : 0u;
    line.streamEvidence = 1;

    auto intent = bridge.prepareFromStaged(
        store, staged.path, identity, WorldGenerationLivePublishMode::LiveDeferred);
    if (intent.outcome != WorldGenerationLivePublishOutcome::AuthorizedSandbox) {
      line.token = WorldGenerationA2R6PreparedTokens::MissNoLiveInstall;
      return line;
    }

    WorldGenerationLivePublishWsOffer offer;
    offer.backupPath = "M:/fake/a2-r6-backup";
    offer.backupCopyVerified = true;
    auto rec = install.apply(&bridge, &host, intent, offer);
    if (rec.verdict != WorldGenerationLivePublishWsVerdict::InstalledLive
        || !rec.installedToLive) {
      line.token = WorldGenerationA2R6PreparedTokens::MissNoLiveInstall;
      return line;
    }

    line.preparedStreamAction = 1;
    line.sameWs = 1; // single FakeHost for the stream
    line.token = WorldGenerationA2R6PreparedTokens::Ok;
    return line;
  }

  WorldGenerationA2R6PreparedStreamAction markAuthorizeProxy() const {
    WorldGenerationA2R6PreparedStreamAction line;
    line.handoffReady = 1;
    line.authFlagOnly = 0;
    line.authorizeProxy = 1;
    line.sameWs = 1;
    line.streamEvidence = 1;
    line.token = WorldGenerationA2R6PreparedTokens::MissAuthorizeProxy;
    return line;
  }

  WorldGenerationA2R6PreparedStreamAction markCiteOnly() const {
    WorldGenerationA2R6PreparedStreamAction line;
    line.handoffReady = 1;
    line.citeOnlyProxy = 1;
    line.sameWs = 1;
    line.streamEvidence = 1;
    line.authFlagOnly = 1;
    line.token = WorldGenerationA2R6PreparedTokens::MissCiteOnly;
    return line;
  }

  WorldGenerationA2R6PreparedStreamAction markR5L5Proxy() const {
    WorldGenerationA2R6PreparedStreamAction line;
    line.handoffReady = 0;
    line.preparedStreamAction = 0;
    line.r5L5Proxy = 1;
    line.sameWs = 1;
    line.authFlagOnly = 1;
    line.streamEvidence = 0;
    line.token = WorldGenerationA2R6PreparedTokens::MissNoLiveInstall;
    return line;
  }

  WorldGenerationA2R6PreparedStreamAction markNoSameWs() const {
    WorldGenerationA2R6PreparedStreamAction line;
    line.handoffReady = 1;
    line.preparedStreamAction = 1;
    line.sameWs = 0;
    line.authFlagOnly = 1;
    line.streamEvidence = 1;
    line.token = WorldGenerationA2R6PreparedTokens::MissNoSameWs;
    return line;
  }

  WorldGenerationA2R6PreparedStreamAction skipNoAssets() const {
    WorldGenerationA2R6PreparedStreamAction line;
    line.token = WorldGenerationA2R6PreparedTokens::SkipNoAssets;
    return line;
  }

  // Ready handoff alone: writesWorldStorage must stay 0.
  WorldGenerationA2R6PreparedStreamAction readyHandoffWritesFalse() {
    WorldGenerationA2R6PreparedStreamAction line;
    WorldGenerationPreparedSectorStore store;
    auto identity = sampleIdentity();
    auto id = store.put(WorldGenerationPreparedSectorStore::makeTerrainFields(identity, 0x45u, 64));
    if (!store.authorizeLiveInstall(id)) {
      line.token = WorldGenerationA2R6PreparedTokens::MissNoHandoff;
      return line;
    }
    auto staged = store.stageHandoff(1, id, identity);
    line.handoffReady = staged.outcome == WorldGenerationPreparedHandoffOutcome::Ready ? 1u : 0u;
    line.writesWorldStorageReady = staged.writesWorldStorage ? 1u : 0u;
    line.authFlagOnly = 1;
    line.token = line.handoffReady && line.writesWorldStorageReady == 0
        ? WorldGenerationA2R6PreparedTokens::MissNoLiveInstall
        : WorldGenerationA2R6PreparedTokens::MissNoHandoff;
    return line;
  }
};

}
