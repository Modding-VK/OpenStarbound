#pragma once

#include "StarWorldGenerationBaseTiles.hpp"
#include "StarWorldGenerationComputePublish.hpp"

namespace Star {

// GPU-02 / m50 BaseTiles / tile mapping (limited, cloud-safe):
// Name how Terrain/Biome compute publications relate to BaseTile *fields*
// without materializing ServerTileSectorArray or installing into WorldStorage.
// Semantic gap remains: uint32 field words ≠ ServerTile structs.
// DenseUint32 refused. tilesMapped/installedToLive always false. No 50% claim.

enum class WorldGenerationComputeBaseTilesMappingVerdict : uint8_t {
  OverlayPlanNamed = 0,
  RefusedDisabled = 1,
  RefusedNoPublication = 2,
  RefusedKernel = 3,
  RefusedInstallToLive = 4,
  RefusedShapeMismatch = 5,
  RefusedSemanticMaterialize = 6
};

struct WorldGenerationComputeBaseTilesMappingOffer {
  WorldGenerationComputeLivePublication const* publication = nullptr;
  // When non-zero, publication.values.size() must match (e.g. WorldSectorSize^2).
  size_t expectedValueCount = 0;
  bool requestInstallToLive = false;
  bool requestMaterializeServerTiles = false;
};

struct WorldGenerationComputeBaseTilesMappingRecord {
  WorldGenerationComputeTicket ticket{};
  WorldGenerationComputeInputIdentity identity{};
  size_t valueCount = 0;
  // Bits from WorldGenerationBaseTileField when the kernel maps to a tile field.
  // TerrainField* overlays stay 0 (preparation u16 fields, not ServerTile channels).
  uint32_t plannedBaseTileFields = 0;
  char const* overlayKind = "";
  bool tilesMapped = false; // always false in this tip
  bool installedToLive = false; // always false in this tip
  WorldGenerationComputeBaseTilesMappingVerdict verdict =
      WorldGenerationComputeBaseTilesMappingVerdict::RefusedDisabled;
};

class WorldGenerationComputeBaseTilesMapping {
public:
  WorldGenerationComputeBaseTilesMapping() = default;

  void setEnabled(bool enabled) noexcept { m_enabled = enabled; }
  bool enabled() const noexcept { return m_enabled; }

  WorldGenerationComputeBaseTilesMappingRecord map(
      WorldGenerationComputeBaseTilesMappingOffer const& offer) noexcept;

  WorldGenerationComputeBaseTilesMappingRecord const& lastRecord() const noexcept {
    return m_last;
  }
  size_t clear() noexcept;

  static char const* mappingVerdictName(
      WorldGenerationComputeBaseTilesMappingVerdict verdict) noexcept;
  static char const* overlayKindForKernel(WorldGenerationComputeKernel kernel) noexcept;
  static uint32_t plannedFieldsForKernel(WorldGenerationComputeKernel kernel) noexcept;
  // Words in one physical sector column×row (32×32).
  static size_t sectorTileWordCount() noexcept;

private:
  bool m_enabled = false;
  WorldGenerationComputeBaseTilesMappingRecord m_last{};
};

}
