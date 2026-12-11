#pragma once

#include "StarFormat.hpp"
#include "StarJson.hpp"
#include "StarList.hpp"
#include "StarLocalWorldApi.hpp"
#include "StarMap.hpp"
#include "StarMaybe.hpp"
#include "StarSectorObjectTick.hpp" // W-admit-2: admitOpen / wiringAdmissionEnabled
#include "StarString.hpp"
#include "StarThread.hpp"
#include "StarVector.hpp"
#include "StarWorldGeometry.hpp"
#include "StarWorldRegionPartition.hpp"

#include <atomic>
#include <cstdint>

namespace Star {

// P4 / W5 kickoff — regionalSim mode + Object allowlist + ≥2 sim-owner
// tick harness over LocalWorldApi (World*-free).
//
// OT-493 Cap flip: packaged regionalSim default "on" (path setorial embalado).
// Explicit "off" keeps the legacy serial WorldThread path (I6 / oráculo).
// Hard denylist blocks M7 FU/ISN / network_router (P0 LIVE) from P4 allowlist.
// Live Object::update offload onto OS owner threads still requires Lua
// LocalWorldView wiring (follow-up tip); this tip lands the contract, router,
// and NoAssets parallel owner proof.

enum class RegionalSimMode : uint8_t {
  Off = 0,
  Shadow = 1, // owners/metrics; entity update still WT
  On = 2      // allowlist eligible for owner path (kickoff: harness / residual WT)
};

inline char const* regionalSimModeName(RegionalSimMode mode) {
  switch (mode) {
    case RegionalSimMode::Off:
      return "off";
    case RegionalSimMode::Shadow:
      return "shadow";
    case RegionalSimMode::On:
      return "on";
  }
  return "off";
}

inline RegionalSimMode regionalSimModeFromString(String const& raw) {
  if (raw.equalsIgnoreCase("shadow"))
    return RegionalSimMode::Shadow;
  if (raw.equalsIgnoreCase("on"))
    return RegionalSimMode::On;
  return RegionalSimMode::Off;
}

struct RegionalSimConfig {
  RegionalSimMode mode = RegionalSimMode::On;
  List<String> allowlistNames;
  size_t intentCapPerOwner = LocalWorldIntentQueue::DefaultCapPerStep;

  static RegionalSimConfig fromWorldThreadingJson(Json const& threading) {
    RegionalSimConfig cfg;
    // OT-493 Cap flip: omitted packaged key defaults to "on".
    cfg.mode = regionalSimModeFromString(threading.getString("regionalSim", "on"));
    cfg.intentCapPerOwner = (size_t)threading.getUInt("regionalSimIntentCap", LocalWorldIntentQueue::DefaultCapPerStep);
    if (auto arr = threading.optArray("objectSimAllowlist")) {
      for (auto const& v : *arr) {
        if (v.isType(Json::Type::String))
          cfg.allowlistNames.append(v.toString());
      }
    }
    return cfg;
  }
};

class ObjectSimAllowlist {
public:
  ObjectSimAllowlist() = default;
  explicit ObjectSimAllowlist(List<String> names) : m_names(std::move(names)) {}

  void setNames(List<String> names) { m_names = std::move(names); }
  List<String> const& names() const { return m_names; }
  bool empty() const { return m_names.empty(); }

  // Always-on denylist for P4 (M7 + cross-sector power). Case-insensitive.
  static bool isHardDenied(String const& objectName) {
    String n = objectName.toLower();
    if (n == "network_router")
      return true;
    if (n.beginsWith("isn_"))
      return true;
    if (n.beginsWith("fu_") && (n.contains("battery") || n.contains("reactor") || n.contains("generator")
            || n.contains("thermal") || n.contains("solar") || n.contains("power") || n.contains("capacitor")))
      return true;
    if (n.contains("powerrelay") || n.contains("powernet") || n.contains("powersensor"))
      return true;
    return false;
  }

  bool isAllowed(String const& objectName) const {
    if (objectName.empty() || isHardDenied(objectName))
      return false;
    for (auto const& allowed : m_names) {
      if (objectName.equalsIgnoreCase(allowed))
        return true;
    }
    return false;
  }

private:
  List<String> m_names;
};

enum class SimOwnerRoute : uint8_t {
  WorldThread = 0,
  SimOwner = 1,
  HardDenied = 2
};

inline SimOwnerRoute routeObjectForRegionalSim(
    RegionalSimMode mode, ObjectSimAllowlist const& allowlist, String const& objectName) {
  if (ObjectSimAllowlist::isHardDenied(objectName))
    return SimOwnerRoute::HardDenied;
  if (mode == RegionalSimMode::Off)
    return SimOwnerRoute::WorldThread;
  if (!allowlist.isAllowed(objectName))
    return SimOwnerRoute::WorldThread;
  // Shadow and On both classify as SimOwner for metrics; live Lua offload is
  // still residual WT until LocalWorldView bindings land.
  return SimOwnerRoute::SimOwner;
}

// W-admit-2 — mode on + wiringAdmissionEnabled uses BindingId protocol (no name).
// Allowlist routeObjectForRegionalSim remains for etapa 4 / flag-off paths.
// Does not call isHardDenied.
inline AdmitDecision wiringAdmitDecision(
    RegionalSimMode mode, bool master, EntityType type, ScriptBindingUse const& use) {
  bool modeOn = (mode != RegionalSimMode::Off) && wiringAdmissionEnabled();
  return admitOpen(modeOn, master, type, use);
}

inline SimOwnerRoute routeObjectForWiringAdmission(
    RegionalSimMode mode, bool master, EntityType type, ScriptBindingUse const& use) {
  auto d = wiringAdmitDecision(mode, master, type, use);
  if (d.sectorOwned)
    return SimOwnerRoute::SimOwner;
  return SimOwnerRoute::WorldThread;
}

struct SimOwnerObjectDescriptor {
  LocalWorldEntityId entityId = 0;
  String name;
  Vec2F position{};
  Vec2U region{};
};

struct SimOwnerTickMetrics {
  uint64_t ownerSteps = 0;
  uint64_t objectsTicked = 0;
  uint64_t intentsAccepted = 0;
  uint64_t intentsRejected = 0;
  uint64_t hardDenied = 0;
  uint64_t worldThreadResidual = 0;
  uint64_t parallelOwnersUsed = 0;
  uint64_t residualDenied = 0; // W-admit-2: +1 per Unsupported object/step
};

// One logical 2×2 region owner step: allowlisted descriptors only, LocalWorldView reads,
// IntentHop mutations → queue (never World*).
class SimOwnerRegionStep {
public:
  SimOwnerRegionStep(Vec2U region, size_t intentCap = LocalWorldIntentQueue::DefaultCapPerStep)
    : m_region(region), m_intents(intentCap) {}

  Vec2U region() const { return m_region; }
  LocalWorldIntentQueue& intents() { return m_intents; }
  LocalWorldIntentQueue const& intents() const { return m_intents; }
  uint64_t ticked() const { return m_ticked; }

  void setView(LocalWorldView const* view) { m_view = view; }

  // Pure local tick: sample tile under entity; optional binding probe via LocalWorldApi.
  // Allow → accepted without queue growth; IntentHop → enqueue; Deny/cap → rejected.
  void tickDescriptor(SimOwnerObjectDescriptor const& obj, String const& probeBinding, uint64_t step) {
    ++m_ticked;
    if (m_view)
      m_view->tile(Vec2I(obj.position.floor()));
    if (probeBinding.empty())
      return;
    auto r = m_intents.enqueueFromBinding(probeBinding, obj.entityId, obj.position, obj.name, step);
    if (r.accepted)
      ++m_intentsAccepted;
    else if (r.rejectedOverCap || r.rejectedDenyClass)
      ++m_intentsRejected;
  }

  uint64_t intentsAccepted() const { return m_intentsAccepted; }
  uint64_t intentsRejected() const { return m_intentsRejected; }

private:
  Vec2U m_region{};
  LocalWorldIntentQueue m_intents;
  LocalWorldView const* m_view = nullptr;
  uint64_t m_ticked = 0;
  uint64_t m_intentsAccepted = 0;
  uint64_t m_intentsRejected = 0;
};

// Partitions allowlisted descriptors across ≥1 region owners and ticks them.
// When parallel=true and ≥2 regions have work, uses one Thread per region.
class SimOwnerObjectTickHarness {
public:
  explicit SimOwnerObjectTickHarness(WorldGeometry geometry, RegionalSimConfig config = {})
    : m_partition(std::move(geometry)), m_config(std::move(config)), m_allowlist(m_config.allowlistNames) {}

  RegionalSimConfig const& config() const { return m_config; }
  ObjectSimAllowlist const& allowlist() const { return m_allowlist; }
  SimOwnerTickMetrics metrics() const { return m_metrics; }

  void setView(LocalWorldView const* view) { m_view = view; }

  Maybe<Vec2U> regionFor(Vec2F const& position) const {
    return m_partition.regionForPosition(Vec2I(position.floor()));
  }

  SimOwnerRoute classify(String const& objectName) const {
    return routeObjectForRegionalSim(m_config.mode, m_allowlist, objectName);
  }

  // Returns false if mode Off or not allowlisted / hard-denied / unknown region.
  // Flag-off / etapa 4 path — name allowlist. Server with wiringAdmissionEnabled
  // must call admitOpenMaster instead (W-admit-2).
  bool admit(SimOwnerObjectDescriptor desc) {
    auto route = classify(desc.name);
    if (route == SimOwnerRoute::HardDenied) {
      ++m_metrics.hardDenied;
      return false;
    }
    if (route == SimOwnerRoute::WorldThread) {
      ++m_metrics.worldThreadResidual;
      return false;
    }
    auto region = m_partition.regionForPosition(Vec2I(desc.position.floor()));
    if (!region) {
      ++m_metrics.worldThreadResidual;
      return false;
    }
    desc.region = *region;
    m_pending[*region].append(std::move(desc));
    return true;
  }

  // W-admit-2: BindingId admission. When wiringAdmissionEnabled, never consults
  // the name allowlist / isHardDenied. Flag off → WorldThread (no allowlist fallback).
  bool admitOpenMaster(
      SimOwnerObjectDescriptor desc, bool master, EntityType type, ScriptBindingUse use) {
    auto d = wiringAdmitDecision(m_config.mode, master, type, use);
    if (d.residual)
      ++m_metrics.residualDenied;
    if (!d.sectorOwned) {
      ++m_metrics.worldThreadResidual;
      return false;
    }
    auto region = m_partition.regionForPosition(Vec2I(desc.position.floor()));
    if (!region) {
      ++m_metrics.worldThreadResidual;
      return false;
    }
    desc.region = *region;
    m_pending[*region].append(std::move(desc));
    return true;
  }

  SimOwnerTickMetrics runStep(uint64_t step, bool parallel) {
    List<Vec2U> regions;
    for (auto const& pair : m_pending)
      regions.append(pair.first);

    if (regions.empty()) {
      m_pending.clear();
      return m_metrics;
    }

    auto runRegion = [&](Vec2U const& region) -> SimOwnerTickMetrics {
      SimOwnerTickMetrics local;
      SimOwnerRegionStep owner(region, m_config.intentCapPerOwner);
      owner.setView(m_view);
      if (auto list = m_pending.ptr(region)) {
        for (auto const& obj : *list) {
          // Kickoff probe: Allow binding "material" (no intent growth).
          owner.tickDescriptor(obj, "material", step);
        }
      }
      local.objectsTicked = owner.ticked();
      local.intentsAccepted = owner.intentsAccepted();
      local.intentsRejected = owner.intentsRejected();
      local.ownerSteps = 1;
      return local;
    };

    auto merge = [&](SimOwnerTickMetrics const& local) {
      m_metrics.objectsTicked += local.objectsTicked;
      m_metrics.intentsAccepted += local.intentsAccepted;
      m_metrics.intentsRejected += local.intentsRejected;
      m_metrics.ownerSteps += local.ownerSteps;
    };

    if (parallel && regions.size() >= 2) {
      List<SimOwnerTickMetrics> locals(regions.size());
      List<ThreadFunction<void>> workers;
      std::atomic<size_t> next{0};
      m_metrics.parallelOwnersUsed = regions.size();
      for (size_t i = 0; i < regions.size(); ++i) {
        workers.append(Thread::invoke(strf("SimOwnerRegion-{}", i), [&]() {
          while (true) {
            size_t idx = next.fetch_add(1);
            if (idx >= regions.size())
              break;
            locals[idx] = runRegion(regions[idx]);
          }
        }));
      }
      for (auto& t : workers)
        t.finish();
      for (auto const& local : locals)
        merge(local);
    } else {
      m_metrics.parallelOwnersUsed = regions.size() == 1 ? 1 : 0;
      for (auto const& region : regions)
        merge(runRegion(region));
    }

    m_pending.clear();
    return m_metrics;
  }

private:
  WorldRegionPartition m_partition;
  RegionalSimConfig m_config;
  ObjectSimAllowlist m_allowlist;
  LocalWorldView const* m_view = nullptr;
  HashMap<Vec2U, List<SimOwnerObjectDescriptor>> m_pending;
  SimOwnerTickMetrics m_metrics;
};

} // namespace Star
