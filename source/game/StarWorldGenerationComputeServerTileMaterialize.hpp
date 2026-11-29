#pragma once

#include "StarWorldGenerationBaseTiles.hpp"
#include "StarWorldGenerationComputePublish.hpp"
#include "StarWorldTiles.hpp"

#include <memory>

namespace Star {

// GPU-02 / m50 Full ServerTile materialize (safe, private):
// Builds a private ServerTileSectorArray::Array without mutating WorldStorage
// or any caller "live" buffer. Applies known BiomeIdBucket channels:
// BlockBiome + EnvironmentBiome (same clamped id → both indexes, matching
// common legacy worldgen). Other fields come from default ServerTile{} or an
// explicit base sector copy (merge) — never invented from TerrainField /
// DenseUint32. installedToLive always false.
//
// semanticComplete=true means the Block+Env biome-index contract is filled
// for this private sector (not full materials/collision/liquid product).
// Not a H4 50% claim.

enum class WorldGenerationComputeServerTileMaterializeVerdict : uint8_t {
  MaterializedPrivateServerTileSector = 0,
  RefusedDisabled = 1,
  RefusedNoPublication = 2,
  RefusedKernel = 3,
  RefusedShapeMismatch = 4,
  RefusedInstallToLive = 5,
  RefusedNoBaseWhenRequired = 6,
  RefusedSemanticInvent = 7
};

enum class WorldGenerationComputeServerTileBaseMode : uint8_t {
  DefaultConstruct = 0,
  MergeFromBase = 1
};

struct WorldGenerationComputeServerTileMaterializeOffer {
  WorldGenerationComputeLivePublication const* publication = nullptr;
  WorldGenerationComputeServerTileBaseMode baseMode =
      WorldGenerationComputeServerTileBaseMode::DefaultConstruct;
  // Required when baseMode == MergeFromBase. Copied; never written back.
  ServerTileSectorArray::Array const* baseSector = nullptr;
  bool requestInstallToLive = false;
  // Explicitly refuse inventing materials/collision from uint32 field pubs.
  bool requestInventFromTerrainField = false;
};

struct WorldGenerationComputeServerTileMaterializeRecord {
  WorldGenerationComputeTicket ticket{};
  WorldGenerationComputeInputIdentity identity{};
  size_t tilesMaterialized = 0;
  uint32_t appliedBaseTileFields = 0; // WorldGenerationBaseTileField bits
  bool privateServerTileArray = false;
  bool installedToLive = false; // always false
  // true when BlockBiome|EnvironmentBiome both applied from BiomeIdBucket.
  bool semanticComplete = false;
  WorldGenerationComputeServerTileMaterializeVerdict verdict =
      WorldGenerationComputeServerTileMaterializeVerdict::RefusedDisabled;
};

class WorldGenerationComputeServerTileMaterialize {
public:
  WorldGenerationComputeServerTileMaterialize() = default;

  void setEnabled(bool enabled) noexcept { m_enabled = enabled; }
  bool enabled() const noexcept { return m_enabled; }

  WorldGenerationComputeServerTileMaterializeRecord materialize(
      WorldGenerationComputeServerTileMaterializeOffer const& offer);

  WorldGenerationComputeServerTileMaterializeRecord const& lastRecord() const noexcept {
    return m_last;
  }
  ServerTileSectorArray::Array const* privateSector() const noexcept {
    return m_sector.get();
  }
  size_t clear() noexcept;

  static size_t sectorTileCount() noexcept;
  static char const* verdictName(
      WorldGenerationComputeServerTileMaterializeVerdict verdict) noexcept;

  // L5: extract BlockBiome + EnvBiome channels from a private ServerTile sector
  // (row-major y,x matching materialize). Returns false on null/empty shape.
  // Does not mutate the sector. Never invents materials/liquid.
  static bool bridgeChannelsForLiveInstall(
      ServerTileSectorArray::Array const& sector, List<BiomeIndex>& blockOut,
      List<BiomeIndex>& envOut);

private:
  bool m_enabled = false;
  std::unique_ptr<ServerTileSectorArray::Array> m_sector;
  WorldGenerationComputeServerTileMaterializeRecord m_last{};
};

}
