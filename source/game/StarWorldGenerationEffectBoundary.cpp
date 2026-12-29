#include "StarWorldGenerationEffectBoundary.hpp"

#include <cstring>

namespace Star {
namespace {

constexpr WorldGenerationEffectBoundary kCatalog[] = {
    {"base-tiles-apply", "BaseTiles", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "applyWorldGenerationBaseTile with materials already resolved; no WorldServer/Lua"},
    {"base-tiles-compare", "BaseTiles", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Diagnostic field compare; never memcmp padding"},
    {"composite-context-capture", "CompositeContext", WorldGenerationEffectKind::PreparedDependency, false, false, true,
        false, "Owner-thread capture of selectors/static inputs/BaseTiles identity"},
    {"composite-context-reconstruct", "CompositeContext", WorldGenerationEffectKind::PureKernel, false, false, false,
        false, "Materialize POD selectors + BaseTiles identity from admitted composite; no RNG/Assets/live mutation"},
    {"composite-config-float-read", "CompositeContext", WorldGenerationEffectKind::PreparedDependency, false, false, false,
        false, "Call site: admitted Json configFloat; Worker-safe on captured snapshot"},
    {"composite-custom-terrain-weight", "CompositeContext", WorldGenerationEffectKind::PreparedDependency, false, false,
        false, false, "Call site: admitted customTerrainWeighting; Worker-safe geometry-only"},
    {"composite-prepared-static-reconstruct", "CompositeContext", WorldGenerationEffectKind::PreparedDependency, false,
        false, false, false, "Call site: Json flags + custom-terrain cardinality; no tree/polygon copy"},
    {"effect-boundary-enforce", "EffectBoundary", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Role gate for catalogued ops; refuses Worker AuthoritativeCallback/owner-thread/script/live"},
    {"sector-shadow-admit", "SectorShadow", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Ledger admit of private BaseTiles array; discard without publication"},
    {"sector-shadow-discard", "SectorShadow", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Owner discards private array; does not write live tiles"},
    {"candidate-sequence-compare", "VAL-02", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Diagnostic placement id/position/priority/itemKind/payload compare"},
    {"biome-item-compare", "VAL-02", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "SupportedPayload BiomeItem compare without Root/Assets"},
    {"planet-snapshot-compare", "VAL-02", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Planet seed/size/config + sector matrix digests; NoAssets; not terrestrial A/B"},
    {"planet-sector-matrix", "VAL-02", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Regular sector grid beyond first 2x2 shadow; no Root/Steam assets"},
    {"planet-mods-fingerprint", "VAL-02", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Ordered fixture mod keys → fingerprint; empty is NoAssets zero"},
    {"planet-shadow-overlay", "VAL-02", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Route-shadow admissions overlaid on planet matrix; no live publish"},
    {"streaming-ab-compare", "VAL-02", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "NoAssets A/B of scenario/transcript/shadow(+planet overlay); not wall-clock"},
    {"streaming-ab-shadow-plan", "VAL-02", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Route-shadow plan equality for streaming A/B; no live publish"},
    {"streaming-wallclock-ab", "VAL-01", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Wall-clock A/B sample via liveWork; Desktop/Root assets; empty work never claims"},
    {"streaming-noassets-basetiles-livework", "VAL-01", WorldGenerationEffectKind::PreparedDependency, false, false, true,
        false, "Streaming-real m25 STR-A: liveWork→SectorShadow BaseTiles 32x32 NoAssets digest; no publish"},
    {"streaming-scenario-prefetch-bridge", "VAL-01", WorldGenerationEffectKind::PreparedDependency, false, false, true,
        false, "STR-D2: StreamingScenario/RouteShadow→H2 applyStreamPrefetchRoute; plan-only no install"},
    {"prefetch-ws-vivo-install", "VAL-01", WorldGenerationEffectKind::PreparedDependency, false, false, true,
        false, "PrefetchPlan/Scenario→queueSectorPrefetch→generateQueue→BaseTiles; Live WS Desktop-only"},
    {"perlin-sample-initialized", "Perlin", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Initialized Perlin tables are const for sampling; no mutable cache"},
    {"perlin-uninitialized-copy", "Perlin", WorldGenerationEffectKind::PreparedDependency, false, false, false, true,
        "Copy of Uninitialized preserves metadata; do not sample until initialized"},
    {"world-tile-assign-biome-transition", "WorldTile", WorldGenerationEffectKind::PreparedDependency, false, false,
        false, false, "operator= copies biomeTransition; sectors generated from copies keep it"},
    {"sky-parameters-horizon-clouds", "SkyParameters", WorldGenerationEffectKind::PreparedDependency, false, false, false,
        true, "Default LookupDefaults ctor omits horizonClouds; fixtures must assign"},
    {"terrain-selector-base-height", "TerrainSelectorParameters", WorldGenerationEffectKind::PreparedDependency, false,
        false, false, true, "Default leaves baseHeight unset until owner assignment"},
    {"assets-hot-reload", "Assets", WorldGenerationEffectKind::AuthoritativeCallback, false, false, true, false,
        "Owner/Root lifecycle invalidates lookup bindings; not a worker kernel"},
    {"root-load-mods", "Root", WorldGenerationEffectKind::AuthoritativeCallback, true, false, true, false,
        "May run patch scripts through audited Assets API; never on generation workers"},
    {"placement-queue-take", "PlacementQueue", WorldGenerationEffectKind::AuthoritativeCallback, false, false, true,
        false, "Owner retires IDs before promise fulfill; workers receive IDs only"},
    {"worker-pool-handoff", "WorkerPool", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Stale/Cancelled/Failed retire private outputs; no live-world publish"},
    {"block-info-kernel", "BlockInfo", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Separated blockInfo math; customTerrainWeighting still may touch Assets on normal path"},
    {"custom-terrain-capture", "CustomTerrain", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Root-free geometry capture; normal adapter may still consult Assets"},
    {"base-tile-liquid-subkernel", "BaseTiles", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Scalar liquid decision with materials resolved; Keep preserves prior liquid"},
    {"base-tile-lookup-catalog", "BaseTiles", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Sealed response catalog; miss does not write; owner chooses legacy path"},
    {"selector-context-capture", "SelectorContext", WorldGenerationEffectKind::PreparedDependency, false, false, true,
        false, "Admit POD selector parameters before RNG; invalid identity refuses without seed"},
    {"region-selector-snapshot", "SelectorContext", WorldGenerationEffectKind::PreparedDependency, false, false, false,
        false, "Private region selector trees; not shared CacheSelector LRU across workers"},
    {"memory-ledger-admit", "Memory", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Opt-in ledger tryReserve/admit; default game singleton remains off"},
    {"memory-ledger-refuse", "Memory", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Refuse leaves no live resource; no live-world side effect"},
    {"memory-pressure-sample", "Memory", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Owner-local pressure metrics; not eviction/cancel of live buffers"},
    {"distribution-bundle-share", "Distribution", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Const shared snapshots after one equivalent copy; queue/promises stay on owner"},
    {"planning-scratch-reuse", "Planning", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Scratch reuse only without MicroDungeonNames inputs; preserves copy history"},
    {"planning-name-share", "Planning", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Share chosen dungeon name only after selection; diagnostic compare of order/IDs"},
    {"json-object-capture", "Json", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Immutable JsonObject buckets/keys; omission when over capture limit"},
    {"json-variant-enqueue", "Json", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Enumerate variant Json refs without allItems/toJson or BiomeItem copy"},
    {"payload-buffer-reserve", "Payload", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Reserve candidate/plan buffers before allocate; growth keeps both charged"},
    {"lookup-source-binding", "Lookup", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Root/Assets clocks + material versions; refused binding writes nothing"},
    {"lookup-source-stale", "Lookup", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Stale after apply requires discard of private output; not silent fallback"},
    {"task-preparation-abandon", "Tasks", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Abandon before handoff discards filled private shadow; no publish"},
    {"task-producer-failure", "Tasks", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Failed producer retires private output; owner observes Failed outcome"},
    {"task-invalidate", "Tasks", WorldGenerationEffectKind::AuthoritativeCallback, false, false, true, false,
        "Owner invalidate yields Cancelled; workers must not publish cancelled work"},
    {"world-region-liquids-default", "WorldRegion", WorldGenerationEffectKind::PreparedDependency, false, false, false,
        true, "WorldRegion() leaves regionLiquids unset; contract tests may omit the object"},
    {"immutable-array-view", "Memory", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Const view over admitted backing; no allocator/mutation from readers"},
    {"sector-shadow-matches", "SectorShadow", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Identity-only matches check; not commit authorization"},
    {"streaming-pass-harness", "VAL-01", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Synthetic pass harness with virtual clock; not real streaming benchmark"},
    {"streaming-scenario-route-save", "VAL-01", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Fixed route/save/config/seed fingerprints + origin classification; not live A/B"},
    {"streaming-multipass-driver", "VAL-01", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Multi-pass windows + observe transcript over PassHarness; not live A/B"},
    {"route-shadow-ledger", "SectorShadow", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Private shadows along VAL-01 route beyond first four-sector matrix; no publish"},
    {"route-shadow-multipass-apply", "SectorShadow", WorldGenerationEffectKind::PreparedDependency, false, false, true,
        false, "applyOrigin during multipass driver; FIFO beyond four-sector; no publish"},
    {"terrestrial-builder-capture", "Terrestrial", WorldGenerationEffectKind::PreparedDependency, false, false, false,
        false, "Minimal-asset terrestrial layout vs pre-snapshot reference; Root opt-in"},
    {"terrestrial-builder-failure", "Terrestrial", WorldGenerationEffectKind::PreparedDependency, false, false, false,
        false, "Failure path leaves database usable; no live publish"},
    {"rng-explicit-sequence", "RNG", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Explicit seeds/sequences verified; selection/order unchanged"},
    {"rng-automatic-seed-overflow", "RNG", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Automatic seed multiply made unsigned modular; not a license to change selection"},
    {"microdungeon-plan-candidates", "MicroDungeon", WorldGenerationEffectKind::PreparedDependency, false, false, true,
        false, "Owner builds candidates/plans; workers get immutable inputs only"},
    {"microdungeon-plan-apply", "MicroDungeon", WorldGenerationEffectKind::AuthoritativeCallback, false, true, true,
        false, "Factory apply on owner before tile post-process; promise once"},
    {"base-tile-observation-replay", "BaseTiles", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Diagnostic observation replay; does not call live resolver"},
    {"base-tile-input-adapter", "BaseTiles", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Preserves query/write order and partial state across exceptions"},
    {"composite-vs-region-sample", "CompositeContext", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Diagnostic equality of composite samples vs real region builder"},
    {"sector-shadow-template-stale", "SectorShadow", WorldGenerationEffectKind::PreparedDependency, false, false, true,
        false, "matches fails after templateRevision bump; payload until owner discard"},
    {"temporary-storage-copy", "Temporary", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Value-copy of five input containers then move into validator; no element re-copy"},
    {"container-factor-query", "Container", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Const capacity/count queries; no allocator/hash/order change"},
    {"memory-envelope-classify", "Memory", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Schema of ledger classes/metrics; not admission consumer or world cancel"},
    {"memory-atomic-opt-in", "Memory", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Typed opt-in mutex check/charge; default singleton stays off"},
    {"memory-composite-basetiles", "Memory", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Composite reserve array+template before copy/dispatch; cache consumes tokens"},
    {"memory-variable-retry", "Memory", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Pure producer atomic status/retry; no Lua/world replay on bad_alloc"},
    {"memory-capacity-signal", "Memory", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Release/shrink marker for retry poll; not mailbox/wakeup"},
    {"base-tiles-identity-ticket", "BaseTiles", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Per-admission ticket; not content key or commit authorization"},
    {"lookup-real-readers", "Lookup", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Production readers vs independent body; NoMod hue contract preserved"},
    {"assets-clear-cache", "Assets", WorldGenerationEffectKind::AuthoritativeCallback, false, false, true, false,
        "May refresh content without version bump; owner/Assets thread only"},
    {"assets-stop-wakeup", "Assets", WorldGenerationEffectKind::AuthoritativeCallback, false, false, true, false,
        "Stop publishes under mutex and wakes waiters; not a generation worker"},
    {"root-reload-rebuild", "Root", WorldGenerationEffectKind::AuthoritativeCallback, true, false, true, false,
        "Reload rebuilds databases; distinct from hotReload retention"},
    {"root-loadmods-deferred", "Root", WorldGenerationEffectKind::AuthoritativeCallback, true, false, true, false,
        "loadMods(false) defers sources until reload; audited Assets path only"},
    {"block-info-static-inputs", "BlockInfo", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Lazy getFloat over retained immutable Json; fail only when consulted"},
    {"real-sector-sampling", "Sampling", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Root/layout/Constant/FlatSurface/LRU real arrays; metadata-controlled"},
    {"worker-cache-thread-local", "WorkerCache", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Thread-local private cache until thread exit; not shared live world"},
    {"hash-collision-gate", "VAL-02", WorldGenerationEffectKind::PureKernel, false, false, false, false,
        "Negative hash-wrap control before eliminating copies; selection gate"},
    {"config-lazy-json", "Config", WorldGenerationEffectKind::PreparedDependency, false, false, false, false,
        "Lazy Json branches preserve failure paths; Root-free custom terrain compose"},
    {"sector-shadow-ocean", "SectorShadow", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Ocean BaseTiles via composite+shadow; private array until discard"},
    {"sector-shadow-island", "SectorShadow", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "IslandSurface under composite+shadow; ledger pressure independent"},
    {"sector-shadow-noise-cache", "SectorShadow", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Private Cache/Perlin tree; exclusive selector caches"},
    {"placement-queue-append", "PlacementQueue", WorldGenerationEffectKind::AuthoritativeCallback, false, false, true, false,
        "Owner assigns monotonic IDs; workers never hold the queue"},
    {"dependency-identity", "DAG-01", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Stable placement/task identities; not deep context/assets"},
    {"pass-continuation", "DAG-04", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Pass continuation/advance opt-in; not executive mailbox"},
    {"pass-conclusion-mailbox", "DAG-04", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Pass-local conclusion post/consume/react; not H1 ExecutiveMailbox or WorldThread"},
    {"memory-admission-diagnostic", "Memory", WorldGenerationEffectKind::PreparedDependency, false, false, true, false,
        "Consumer of admission.lastAdvice beyond envelope-classify; not cancel/OOM"},
};

bool sameId(char const* a, char const* b) {
  return a && b && std::strcmp(a, b) == 0;
}

}

size_t worldGenerationEffectBoundaryCount() {
  return sizeof(kCatalog) / sizeof(kCatalog[0]);
}

WorldGenerationEffectBoundary const* worldGenerationEffectBoundaryAt(size_t index) {
  if (index >= worldGenerationEffectBoundaryCount())
    return nullptr;
  return &kCatalog[index];
}

Maybe<WorldGenerationEffectBoundary> worldGenerationEffectBoundaryFind(char const* id) {
  if (!id)
    return {};
  for (size_t i = 0; i != worldGenerationEffectBoundaryCount(); ++i) {
    if (sameId(kCatalog[i].id, id))
      return kCatalog[i];
  }
  return {};
}

size_t worldGenerationEffectBoundaryCountForSurface(char const* surface) {
  if (!surface)
    return 0;
  size_t count = 0;
  for (size_t i = 0; i != worldGenerationEffectBoundaryCount(); ++i) {
    if (sameId(kCatalog[i].surface, surface))
      ++count;
  }
  return count;
}

bool worldGenerationEffectBoundaryCatalogValid() {
  size_t const count = worldGenerationEffectBoundaryCount();
  if (count == 0)
    return false;
  for (size_t i = 0; i != count; ++i) {
    auto const& entry = kCatalog[i];
    if (!entry.id || !entry.surface || !entry.notes)
      return false;
    for (size_t j = i + 1; j != count; ++j) {
      if (sameId(entry.id, kCatalog[j].id))
        return false;
    }
    if (entry.kind == WorldGenerationEffectKind::PureKernel) {
      if (entry.mayInvokeScript || entry.mutatesLiveWorld || entry.requiresOwnerThread)
        return false;
    }
    if (entry.kind == WorldGenerationEffectKind::AuthoritativeCallback) {
      if (!entry.requiresOwnerThread)
        return false;
    }
    if (entry.kind == WorldGenerationEffectKind::MultiRegionEffect)
      return false; // H0 catalog must not claim multi-region authority yet
    if (entry.readsUninitializedDefault && entry.kind == WorldGenerationEffectKind::PureKernel)
      return false;
  }
  return true;
}

WorldGenerationEffectBoundaryDecision worldGenerationEffectBoundaryDecide(
    char const* id, WorldGenerationEffectExecutionRole role) {
  auto entry = worldGenerationEffectBoundaryFind(id);
  if (!entry)
    return WorldGenerationEffectBoundaryDecision::RefuseUnknown;
  if (entry->kind == WorldGenerationEffectKind::MultiRegionEffect)
    return WorldGenerationEffectBoundaryDecision::RefuseMultiRegion;

  if (role == WorldGenerationEffectExecutionRole::Owner
      || role == WorldGenerationEffectExecutionRole::Diagnostic)
    return WorldGenerationEffectBoundaryDecision::Allow;

  // Worker path: PureKernel always; PreparedDependency only when flags permit.
  if (entry->kind == WorldGenerationEffectKind::AuthoritativeCallback)
    return WorldGenerationEffectBoundaryDecision::RefuseWorkerAuthoritative;
  if (entry->requiresOwnerThread)
    return WorldGenerationEffectBoundaryDecision::RefuseWorkerOwnerThread;
  if (entry->mayInvokeScript)
    return WorldGenerationEffectBoundaryDecision::RefuseWorkerScript;
  if (entry->mutatesLiveWorld)
    return WorldGenerationEffectBoundaryDecision::RefuseWorkerLiveMutation;
  return WorldGenerationEffectBoundaryDecision::Allow;
}

bool worldGenerationEffectBoundaryAllows(char const* id, WorldGenerationEffectExecutionRole role) {
  return worldGenerationEffectBoundaryDecide(id, role) == WorldGenerationEffectBoundaryDecision::Allow;
}

char const* worldGenerationEffectBoundaryDecisionName(WorldGenerationEffectBoundaryDecision decision) {
  switch (decision) {
    case WorldGenerationEffectBoundaryDecision::Allow:
      return "Allow";
    case WorldGenerationEffectBoundaryDecision::RefuseUnknown:
      return "RefuseUnknown";
    case WorldGenerationEffectBoundaryDecision::RefuseWorkerAuthoritative:
      return "RefuseWorkerAuthoritative";
    case WorldGenerationEffectBoundaryDecision::RefuseWorkerOwnerThread:
      return "RefuseWorkerOwnerThread";
    case WorldGenerationEffectBoundaryDecision::RefuseWorkerScript:
      return "RefuseWorkerScript";
    case WorldGenerationEffectBoundaryDecision::RefuseWorkerLiveMutation:
      return "RefuseWorkerLiveMutation";
    case WorldGenerationEffectBoundaryDecision::RefuseMultiRegion:
      return "RefuseMultiRegion";
  }
  return "Unknown";
}

}
