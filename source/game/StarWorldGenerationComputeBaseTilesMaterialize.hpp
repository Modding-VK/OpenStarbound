#pragma once

#include "StarWorldGenerationComputePublish.hpp"
#include "StarWorldLayout.hpp"

namespace Star {

// GPU-02 / m50 BaseTiles materialize (limited, cloud-safe):
// BiomeIdBucket publications → private BlockBiome channel (List<BiomeIndex>).
// Never allocates a full ServerTileSectorArray from uint32 (semantic gap).
// Never installs into WorldStorage / generateQueue. TerrainField* refused.
// DenseUint32 refused. Opt-in. No 50% claim.

enum class WorldGenerationComputeBaseTilesMaterializeVerdict : uint8_t {
  MaterializedBlockBiomePrivate = 0,
  RefusedDisabled = 1,
  RefusedNoPublication = 2,
  RefusedKernel = 3,
  RefusedShapeMismatch = 4,
  RefusedInstallToLive = 5,
  RefusedFullServerTiles = 6
};

struct WorldGenerationComputeBaseTilesMaterializeOffer {
  WorldGenerationComputeLivePublication const* publication = nullptr;
  bool requestInstallToLive = false;
  // Full ServerTile array from uint32 remains semantically blocked.
  bool requestFullServerTileArray = false;
};

struct WorldGenerationComputeBaseTilesMaterializeRecord {
  WorldGenerationComputeTicket ticket{};
  WorldGenerationComputeInputIdentity identity{};
  List<BiomeIndex> blockBiomeChannel;
  size_t tilesMaterialized = 0;
  bool installedToLive = false; // always false in this tip
  bool fullServerTiles = false; // always false in this tip
  WorldGenerationComputeBaseTilesMaterializeVerdict verdict =
      WorldGenerationComputeBaseTilesMaterializeVerdict::RefusedDisabled;
};

class WorldGenerationComputeBaseTilesMaterialize {
public:
  WorldGenerationComputeBaseTilesMaterialize() = default;

  void setEnabled(bool enabled) noexcept { m_enabled = enabled; }
  bool enabled() const noexcept { return m_enabled; }

  WorldGenerationComputeBaseTilesMaterializeRecord materialize(
      WorldGenerationComputeBaseTilesMaterializeOffer const& offer);

  WorldGenerationComputeBaseTilesMaterializeRecord const& lastRecord() const noexcept {
    return m_last;
  }
  List<BiomeIndex> const& privateBlockBiomeChannel() const noexcept {
    return m_channel;
  }
  size_t clear() noexcept;

  static size_t sectorTileWordCount() noexcept;
  static char const* materializeVerdictName(
      WorldGenerationComputeBaseTilesMaterializeVerdict verdict) noexcept;

private:
  bool m_enabled = false;
  List<BiomeIndex> m_channel;
  WorldGenerationComputeBaseTilesMaterializeRecord m_last{};
};

}
