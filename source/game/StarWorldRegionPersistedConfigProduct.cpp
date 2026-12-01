#include "StarWorldRegionPersistedConfigProduct.hpp"

#include "StarVersioningDatabase.hpp"

namespace Star {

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
    Json const& content) {
  if (content.type() != Json::Type::Object)
    return {};
  auto const& obj = content.toObject();
  auto require = [&](char const* key) -> Maybe<Json> {
    auto it = obj.find(key);
    if (it == obj.end())
      return {};
    return it->second;
  };

  auto worldEpoch = require("worldEpoch");
  auto partitionWidth = require("partitionWidth");
  auto partitionHeight = require("partitionHeight");
  auto sectorsPerRegion = require("sectorsPerRegion");
  auto regionalMode = require("regionalMode");
  auto requireInstalledSectors = require("requireInstalledSectors");
  auto adoptionDecided = require("adoptionDecided");
  auto adoptionRegionalEnabled = require("adoptionRegionalEnabled");
  auto adoptionDecisionCount = require("adoptionDecisionCount");
  auto adoptionLastDecisionClock = require("adoptionLastDecisionClock");
  auto committedCheckpoint = require("committedCheckpoint");
  auto productKnobsFingerprint = require("productKnobsFingerprint");
  if (!worldEpoch || !partitionWidth || !partitionHeight || !sectorsPerRegion || !regionalMode
      || !requireInstalledSectors || !adoptionDecided || !adoptionRegionalEnabled
      || !adoptionDecisionCount || !adoptionLastDecisionClock || !committedCheckpoint
      || !productKnobsFingerprint)
    return {};
  if (!worldEpoch->isType(Json::Type::Int) || !partitionWidth->isType(Json::Type::Int)
      || !partitionHeight->isType(Json::Type::Int) || !sectorsPerRegion->isType(Json::Type::Int)
      || !regionalMode->isType(Json::Type::Bool) || !requireInstalledSectors->isType(Json::Type::Bool)
      || !adoptionDecided->isType(Json::Type::Bool)
      || !adoptionRegionalEnabled->isType(Json::Type::Bool)
      || !adoptionDecisionCount->isType(Json::Type::Int)
      || !adoptionLastDecisionClock->isType(Json::Type::Int)
      || !committedCheckpoint->isType(Json::Type::Int)
      || !productKnobsFingerprint->isType(Json::Type::Int))
    return {};

  WorldRegionPersistedConfigSnapshot snap;
  snap.worldEpoch = worldEpoch->toUInt();
  snap.partitionWidth = (unsigned)partitionWidth->toUInt();
  snap.partitionHeight = (unsigned)partitionHeight->toUInt();
  snap.sectorsPerRegion = (unsigned)sectorsPerRegion->toUInt();
  snap.regionalMode = regionalMode->toBool();
  snap.requireInstalledSectors = requireInstalledSectors->toBool();
  snap.adoptionDecided = adoptionDecided->toBool();
  snap.adoptionRegionalEnabled = adoptionRegionalEnabled->toBool();
  snap.adoptionDecisionCount = adoptionDecisionCount->toUInt();
  snap.adoptionLastDecisionClock = adoptionLastDecisionClock->toUInt();
  snap.committedCheckpoint = committedCheckpoint->toUInt();
  if (snap.sectorsPerRegion != WorldRegionPartition::SectorsPerRegion)
    return {};
  if (productKnobsFingerprint->toUInt() != fingerprintProductKnobs(snap))
    return {};
  return snap;
}

WorldRegionPersistedConfigResult WorldRegionPersistedConfigProduct::persistToWorldStorage(
    WorldStorage& storage, WorldRegionPersistedConfigSnapshot const& knobs) {
  if (knobs.partitionWidth == 0 || knobs.partitionHeight == 0)
    return WorldRegionPersistedConfigResult::Invalid;
  if (knobs.sectorsPerRegion != WorldRegionPartition::SectorsPerRegion)
    return WorldRegionPersistedConfigResult::GeometryMismatch;

  VersionedJson md = storage.worldMetadata();
  md.identifier = MetadataIdentifier;
  md.content = encodeKnobs(knobs);
  storage.setWorldMetadata(md);
  m_held = knobs;
  return WorldRegionPersistedConfigResult::Ok;
}

WorldRegionPersistedConfigResult WorldRegionPersistedConfigProduct::reloadFromWorldStorage(
    WorldStorage& storage) {
  VersionedJson md = storage.worldMetadata();
  if (md.content.type() != Json::Type::Object) {
    m_held = {};
    return WorldRegionPersistedConfigResult::Empty;
  }
  if (!md.identifier.empty() && md.identifier != MetadataIdentifier)
    return WorldRegionPersistedConfigResult::Corrupt;

  auto decoded = decodeKnobs(md.content);
  if (!decoded) {
    m_held = {};
    // Identifier present but knobs unreadable → Corrupt; bare empty object → Empty.
    if (!md.identifier.empty() || !md.content.toObject().empty())
      return WorldRegionPersistedConfigResult::Corrupt;
    return WorldRegionPersistedConfigResult::Empty;
  }
  m_held = *decoded;
  return WorldRegionPersistedConfigResult::Ok;
}

}
