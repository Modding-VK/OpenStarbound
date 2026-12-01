#pragma once

#include "StarWorldGenerationLivePublishBridge.hpp"
#include "StarWorldGenerationLivePublishWorldStorage.hpp"

namespace Star {

// H1 G2-B + H1-RW-1-a draft: single runtime entry LivePublish→WsInstall.
// RW1-a: Options.enabled default ON (product posture). Explicit setEnabled(false)
// still no-ops tryApply. Never DenseUint32. Not H4 L5 ComputeLiveInstall.
// WorldServer call site remains OUT of RW1-a (see RW1-b). This header is the
// only call-site API for the wire.

struct WorldGenerationLivePublishRuntimeWireOptions {
  // Master gate. RW1-a default true → tryApply may mutate host when authorized.
  bool enabled = true;
};

enum class WorldGenerationLivePublishRuntimeWireDecision : uint8_t {
  Disabled = 0,
  Applied = 1,
  Refused = 2,
  RolledBack = 3
};

struct WorldGenerationLivePublishRuntimeWireResult {
  WorldGenerationLivePublishRuntimeWireDecision decision =
      WorldGenerationLivePublishRuntimeWireDecision::Disabled;
  bool flagEnabled = false;
  WorldGenerationLivePublishWsRecord record;
};

class WorldGenerationLivePublishRuntimeWire {
public:
  explicit WorldGenerationLivePublishRuntimeWire(
      WorldGenerationLivePublishRuntimeWireOptions options = {})
    : m_options(options) {}

  WorldGenerationLivePublishRuntimeWireOptions const& options() const noexcept {
    return m_options;
  }

  void setEnabled(bool enabled) noexcept {
    m_options.enabled = enabled;
  }

  WorldGenerationLivePublishWsInstall& install() noexcept {
    return m_install;
  }

  WorldGenerationLivePublishWsInstall const& install() const noexcept {
    return m_install;
  }

  // Single runtime call site. When !enabled (explicit off), returns Disabled
  // and does not invoke WsInstall::apply (host unchanged). RW1-a default on.
  WorldGenerationLivePublishRuntimeWireResult tryApply(WorldGenerationLivePublishBridge* bridge,
      WorldGenerationLivePublishWsHost* host, WorldGenerationLivePublishIntent intent,
      WorldGenerationLivePublishWsOffer const& offer) {
    WorldGenerationLivePublishRuntimeWireResult out;
    out.flagEnabled = m_options.enabled;
    if (!m_options.enabled) {
      out.decision = WorldGenerationLivePublishRuntimeWireDecision::Disabled;
      out.record.path = intent.path;
      out.record.backupPath = offer.backupPath;
      out.record.verdict = WorldGenerationLivePublishWsVerdict::RefusedUnauthorized;
      out.record.installedToLive = false;
      out.record.writesWorldStorage = false;
      m_last = out;
      return out;
    }

    out.record = m_install.apply(bridge, host, std::move(intent), offer);
    if (out.record.verdict == WorldGenerationLivePublishWsVerdict::InstalledLive)
      out.decision = WorldGenerationLivePublishRuntimeWireDecision::Applied;
    else if (out.record.verdict == WorldGenerationLivePublishWsVerdict::RolledBack)
      out.decision = WorldGenerationLivePublishRuntimeWireDecision::RolledBack;
    else
      out.decision = WorldGenerationLivePublishRuntimeWireDecision::Refused;
    m_last = out;
    return out;
  }

  WorldGenerationLivePublishRuntimeWireResult tryRollback(WorldGenerationLivePublishWsHost* host) {
    WorldGenerationLivePublishRuntimeWireResult out;
    out.flagEnabled = m_options.enabled;
    if (!m_options.enabled) {
      out.decision = WorldGenerationLivePublishRuntimeWireDecision::Disabled;
      out.record.verdict = WorldGenerationLivePublishWsVerdict::RefusedUnauthorized;
      m_last = out;
      return out;
    }
    out.record = m_install.rollback(host);
    out.decision = out.record.verdict == WorldGenerationLivePublishWsVerdict::RolledBack
        ? WorldGenerationLivePublishRuntimeWireDecision::RolledBack
        : WorldGenerationLivePublishRuntimeWireDecision::Refused;
    m_last = out;
    return out;
  }

  WorldGenerationLivePublishRuntimeWireResult const& lastResult() const noexcept {
    return m_last;
  }

  static char const* decisionName(WorldGenerationLivePublishRuntimeWireDecision d) noexcept {
    switch (d) {
      case WorldGenerationLivePublishRuntimeWireDecision::Disabled:
        return "Disabled";
      case WorldGenerationLivePublishRuntimeWireDecision::Applied:
        return "Applied";
      case WorldGenerationLivePublishRuntimeWireDecision::Refused:
        return "Refused";
      case WorldGenerationLivePublishRuntimeWireDecision::RolledBack:
        return "RolledBack";
    }
    return "Unknown";
  }

private:
  WorldGenerationLivePublishRuntimeWireOptions m_options;
  WorldGenerationLivePublishWsInstall m_install;
  WorldGenerationLivePublishRuntimeWireResult m_last;
};

}
