#include "StarWorldRegionPersistedConfigProduct.hpp"

namespace Star {

// Contract-tests-only Product symbols: no StarWorldStorage.hpp / Entity vtables.
// FakeHost PcLiveDriver Miss/Skip never reaches persist/reload. Live .world proof
// uses star_game Product.cpp. DenseUint32 OFF.

void WorldRegionPersistedConfigProduct::clear() {
  m_held = {};
}

bool WorldRegionPersistedConfigProduct::empty() const {
  return !m_held;
}

Maybe<WorldRegionPersistedConfigSnapshot> WorldRegionPersistedConfigProduct::held() const {
  return m_held;
}

uint64_t WorldRegionPersistedConfigProduct::fingerprintProductKnobs(
    WorldRegionPersistedConfigSnapshot const& s) {
  uint64_t h = s.partitionWidth;
  h = (h * 1315423911u) ^ s.partitionHeight;
  h = (h * 2654435761u) ^ s.sectorsPerRegion;
  h = (h * 1315423911u) ^ (uint64_t)s.worldEpoch;
  h = (h * 2654435761u) ^ (s.regionalMode ? 1ull : 0ull);
  h = (h * 1315423911u) ^ (s.requireInstalledSectors ? 1ull : 0ull);
  h = (h * 2654435761u) ^ (s.adoptionDecided ? 1ull : 0ull);
  h = (h * 1315423911u) ^ (s.adoptionRegionalEnabled ? 1ull : 0ull);
  h = (h * 2654435761u) ^ s.adoptionDecisionCount;
  h = (h * 1315423911u) ^ s.adoptionLastDecisionClock;
  h = (h * 2654435761u) ^ s.committedCheckpoint;
  return h;
}

bool WorldRegionPersistedConfigProduct::matchProductKnobs(
    WorldRegionPersistedConfigSnapshot const& pre, WorldRegionPersistedConfigSnapshot const& post) {
  return pre.worldEpoch == post.worldEpoch && pre.partitionWidth == post.partitionWidth
      && pre.partitionHeight == post.partitionHeight && pre.sectorsPerRegion == post.sectorsPerRegion
      && pre.regionalMode == post.regionalMode
      && pre.requireInstalledSectors == post.requireInstalledSectors
      && pre.adoptionDecided == post.adoptionDecided
      && pre.adoptionRegionalEnabled == post.adoptionRegionalEnabled
      && pre.adoptionDecisionCount == post.adoptionDecisionCount
      && pre.adoptionLastDecisionClock == post.adoptionLastDecisionClock
      && pre.committedCheckpoint == post.committedCheckpoint
      && fingerprintProductKnobs(pre) == fingerprintProductKnobs(post);
}

Json WorldRegionPersistedConfigProduct::encodeKnobs(WorldRegionPersistedConfigSnapshot const& snap) {
  return JsonObject{
      {"worldEpoch", snap.worldEpoch},
      {"partitionWidth", snap.partitionWidth},
      {"partitionHeight", snap.partitionHeight},
      {"sectorsPerRegion", snap.sectorsPerRegion},
      {"regionalMode", snap.regionalMode},
      {"requireInstalledSectors", snap.requireInstalledSectors},
      {"adoptionDecided", snap.adoptionDecided},
      {"adoptionRegionalEnabled", snap.adoptionRegionalEnabled},
      {"adoptionDecisionCount", snap.adoptionDecisionCount},
      {"adoptionLastDecisionClock", snap.adoptionLastDecisionClock},
      {"committedCheckpoint", snap.committedCheckpoint},
      {"productKnobsFingerprint", fingerprintProductKnobs(snap)},
  };
}

Maybe<WorldRegionPersistedConfigSnapshot> WorldRegionPersistedConfigProduct::decodeKnobs(
    Json const&) {
  return {};
}

WorldRegionPersistedConfigResult WorldRegionPersistedConfigProduct::persistToWorldStorage(
    WorldStorage&, WorldRegionPersistedConfigSnapshot const& knobs) {
  if (knobs.partitionWidth == 0 || knobs.partitionHeight == 0)
    return WorldRegionPersistedConfigResult::Invalid;
  if (knobs.sectorsPerRegion != WorldRegionPartition::SectorsPerRegion)
    return WorldRegionPersistedConfigResult::GeometryMismatch;
  // Contract FakeHost never claims .world write.
  return WorldRegionPersistedConfigResult::Invalid;
}

WorldRegionPersistedConfigResult WorldRegionPersistedConfigProduct::reloadFromWorldStorage(
    WorldStorage&) {
  m_held = {};
  return WorldRegionPersistedConfigResult::Empty;
}

}
