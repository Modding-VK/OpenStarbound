#include "StarWorldRegionPersistedConfig.hpp"

#include "StarDataStreamDevices.hpp"

namespace Star {

namespace {
constexpr uint32_t kMagic = 0x52504331u; // "RPC1"
constexpr uint16_t kVersion = 2;

bool sectorsEqual(List<Vec2U> const& a, List<Vec2U> const& b) {
  if (a.size() != b.size())
    return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i] != b[i])
      return false;
  }
  return true;
}
}

bool WorldRegionPersistedConfigSnapshot::operator==(WorldRegionPersistedConfigSnapshot const& rhs) const {
  return worldEpoch == rhs.worldEpoch && partitionWidth == rhs.partitionWidth
      && partitionHeight == rhs.partitionHeight && sectorsPerRegion == rhs.sectorsPerRegion
      && regionalMode == rhs.regionalMode && requireInstalledSectors == rhs.requireInstalledSectors
      && adoptionDecided == rhs.adoptionDecided && adoptionRegionalEnabled == rhs.adoptionRegionalEnabled
      && adoptionDecisionCount == rhs.adoptionDecisionCount
      && adoptionLastDecisionClock == rhs.adoptionLastDecisionClock
      && committedCheckpoint == rhs.committedCheckpoint && fakeStorageSealed == rhs.fakeStorageSealed
      && fakeStorageInstalledCount == rhs.fakeStorageInstalledCount
      && sectorsEqual(fakeStorageInstalledSectors, rhs.fakeStorageInstalledSectors);
}

bool WorldRegionPersistedConfigSnapshot::operator!=(WorldRegionPersistedConfigSnapshot const& rhs) const {
  return !(*this == rhs);
}

void WorldRegionPersistedConfigShadow::clear() {
  m_held = {};
}

bool WorldRegionPersistedConfigShadow::empty() const {
  return !m_held;
}

Maybe<WorldRegionPersistedConfigSnapshot> WorldRegionPersistedConfigShadow::held() const {
  return m_held;
}

uint64_t WorldRegionPersistedConfigShadow::fingerprint(unsigned width, unsigned height,
    unsigned sectorsPerRegion) {
  uint64_t h = width;
  h = (h * 1315423911u) ^ height;
  h = (h * 2654435761u) ^ sectorsPerRegion;
  return h;
}

WorldRegionPersistedConfigResult WorldRegionPersistedConfigShadow::capture(
    WorldRegionRuntimeCoordinator const& runtime, WorldGeometry const& geometry) {
  if (geometry.isNull() || geometry.width() == 0 || geometry.height() == 0)
    return WorldRegionPersistedConfigResult::Invalid;

  WorldRegionPersistedConfigSnapshot snap;
  snap.worldEpoch = runtime.worldEpoch();
  snap.partitionWidth = geometry.width();
  snap.partitionHeight = geometry.height();
  snap.sectorsPerRegion = WorldRegionPartition::SectorsPerRegion;
  snap.regionalMode = runtime.regionalMode();
  snap.requireInstalledSectors = runtime.requireInstalledSectors();
  auto adoption = runtime.adoptionRecord();
  snap.adoptionDecided = adoption.decided;
  snap.adoptionRegionalEnabled = adoption.regionalEnabled;
  snap.adoptionDecisionCount = adoption.decisionCount;
  snap.adoptionLastDecisionClock = adoption.lastDecisionClock;
  snap.committedCheckpoint = runtime.committedCheckpoint();
  snap.fakeStorageSealed = runtime.fakeStorage().sealed();
  snap.fakeStorageInstalledSectors = runtime.fakeStorage().installedSectors();
  snap.fakeStorageInstalledCount = snap.fakeStorageInstalledSectors.size();
  if (snap.fakeStorageInstalledCount != runtime.fakeStorage().installedCount())
    return WorldRegionPersistedConfigResult::Invalid;
  (void)fingerprint(snap.partitionWidth, snap.partitionHeight, snap.sectorsPerRegion);
  m_held = snap;
  return WorldRegionPersistedConfigResult::Ok;
}

ByteArray WorldRegionPersistedConfigShadow::encode(WorldRegionPersistedConfigSnapshot const& snap) {
  DataStreamBuffer ds;
  ds << kMagic;
  ds << kVersion;
  ds << snap.worldEpoch;
  ds << (uint32_t)snap.partitionWidth;
  ds << (uint32_t)snap.partitionHeight;
  ds << (uint32_t)snap.sectorsPerRegion;
  ds << snap.regionalMode;
  ds << snap.requireInstalledSectors;
  ds << snap.adoptionDecided;
  ds << snap.adoptionRegionalEnabled;
  ds << snap.adoptionDecisionCount;
  ds << snap.adoptionLastDecisionClock;
  ds << snap.committedCheckpoint;
  ds << snap.fakeStorageSealed;
  ds << snap.fakeStorageInstalledCount;
  ds << (uint32_t)snap.fakeStorageInstalledSectors.size();
  for (auto const& sector : snap.fakeStorageInstalledSectors) {
    ds << (uint32_t)sector[0];
    ds << (uint32_t)sector[1];
  }
  ds << fingerprint(snap.partitionWidth, snap.partitionHeight, snap.sectorsPerRegion);
  return ds.takeData();
}

Maybe<WorldRegionPersistedConfigSnapshot> WorldRegionPersistedConfigShadow::decode(ByteArray const& bytes) {
  if (bytes.empty())
    return {};
  try {
    DataStreamBuffer ds(bytes);
    uint32_t magic = 0;
    uint16_t version = 0;
    ds >> magic;
    ds >> version;
    if (magic != kMagic || (version != 1 && version != 2))
      return {};
    WorldRegionPersistedConfigSnapshot snap;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t sectors = 0;
    ds >> snap.worldEpoch;
    ds >> width;
    ds >> height;
    ds >> sectors;
    snap.partitionWidth = width;
    snap.partitionHeight = height;
    snap.sectorsPerRegion = sectors;
    ds >> snap.regionalMode;
    ds >> snap.requireInstalledSectors;
    ds >> snap.adoptionDecided;
    ds >> snap.adoptionRegionalEnabled;
    ds >> snap.adoptionDecisionCount;
    ds >> snap.adoptionLastDecisionClock;
    ds >> snap.committedCheckpoint;
    ds >> snap.fakeStorageSealed;
    ds >> snap.fakeStorageInstalledCount;
    if (version >= 2) {
      uint32_t sectorCount = 0;
      ds >> sectorCount;
      if (sectorCount != snap.fakeStorageInstalledCount)
        return {};
      for (uint32_t i = 0; i < sectorCount; ++i) {
        uint32_t x = 0;
        uint32_t y = 0;
        ds >> x;
        ds >> y;
        snap.fakeStorageInstalledSectors.append(Vec2U(x, y));
      }
    } else if (snap.fakeStorageInstalledCount != 0) {
      // v1 without sector list cannot remount a non-empty set.
      return {};
    }
    uint64_t storedFp = 0;
    ds >> storedFp;
    if (storedFp != fingerprint(snap.partitionWidth, snap.partitionHeight, snap.sectorsPerRegion))
      return {};
    if (snap.sectorsPerRegion != WorldRegionPartition::SectorsPerRegion)
      return {};
    return snap;
  } catch (DataStreamException const&) {
    return {};
  } catch (StarException const&) {
    return {};
  }
}

ByteArray WorldRegionPersistedConfigShadow::serialize() const {
  if (!m_held)
    return {};
  return encode(*m_held);
}

WorldRegionPersistedConfigResult WorldRegionPersistedConfigShadow::loadSerialized(ByteArray const& bytes) {
  auto decoded = decode(bytes);
  if (!decoded)
    return bytes.empty() ? WorldRegionPersistedConfigResult::Empty : WorldRegionPersistedConfigResult::Corrupt;
  m_held = decoded;
  return WorldRegionPersistedConfigResult::Ok;
}

WorldRegionPersistedConfigResult WorldRegionPersistedConfigShadow::restore(
    WorldRegionRuntimeCoordinator& runtime, WorldGeometry const& geometry, bool checkpointBoundaryReady) {
  if (!m_held)
    return WorldRegionPersistedConfigResult::Empty;
  auto const& snap = *m_held;
  if (geometry.isNull() || geometry.width() != snap.partitionWidth || geometry.height() != snap.partitionHeight)
    return WorldRegionPersistedConfigResult::GeometryMismatch;
  if (runtime.worldEpoch() != snap.worldEpoch)
    return WorldRegionPersistedConfigResult::Invalid;
  if (snap.fakeStorageInstalledCount != snap.fakeStorageInstalledSectors.size())
    return WorldRegionPersistedConfigResult::Corrupt;

  // Re-enabling regional owners always needs an explicit checkpoint/reload boundary.
  if (snap.regionalMode && !checkpointBoundaryReady)
    return WorldRegionPersistedConfigResult::CheckpointReloadRequired;

  runtime.setRequireInstalledSectors(snap.requireInstalledSectors);

  // Remount sector set before seal. Sealed storage cannot gain installs.
  for (auto const& sector : snap.fakeStorageInstalledSectors) {
    if (runtime.fakeStorage().isInstalled(sector))
      continue;
    if (runtime.fakeStorage().sealed())
      return WorldRegionPersistedConfigResult::SealedCannotRemount;
    auto installed = runtime.fakeStorage().installSector(sector);
    if (installed != WorldRegionFakeStorageInstallResult::Installed
        && installed != WorldRegionFakeStorageInstallResult::AlreadyInstalled)
      return WorldRegionPersistedConfigResult::Invalid;
  }

  if (snap.fakeStorageSealed && !runtime.fakeStorage().sealed())
    runtime.fakeStorage().seal();

  auto adopted = runtime.adoptRegional(snap.regionalMode);
  switch (adopted) {
    case WorldRegionAdoptionResult::Adopted:
    case WorldRegionAdoptionResult::Unchanged:
      return WorldRegionPersistedConfigResult::Ok;
    case WorldRegionAdoptionResult::RejectedUnstableFrontier:
      return WorldRegionPersistedConfigResult::RejectedUnstableFrontier;
    case WorldRegionAdoptionResult::RejectedMidCommand:
      return WorldRegionPersistedConfigResult::RejectedMidCommand;
  }
  return WorldRegionPersistedConfigResult::Invalid;
}

}
