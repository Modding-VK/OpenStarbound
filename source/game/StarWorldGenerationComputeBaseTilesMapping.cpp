#include "StarWorldGenerationComputeBaseTilesMapping.hpp"
#include "StarGameTypes.hpp"

namespace Star {

size_t WorldGenerationComputeBaseTilesMapping::sectorTileWordCount() noexcept {
  return WorldSectorSize * WorldSectorSize;
}

char const* WorldGenerationComputeBaseTilesMapping::overlayKindForKernel(
    WorldGenerationComputeKernel kernel) noexcept {
  switch (kernel) {
    case WorldGenerationComputeKernel::BiomeIdBucket: return "biome_id_bucket";
    case WorldGenerationComputeKernel::TerrainFieldMax2: return "terrain_field_max2_u16";
    case WorldGenerationComputeKernel::TerrainFieldMin2: return "terrain_field_min2_u16";
    case WorldGenerationComputeKernel::TerrainFieldClampU16: return "terrain_field_clamp_u16";
    default: return "unsupported_kernel";
  }
}

uint32_t WorldGenerationComputeBaseTilesMapping::plannedFieldsForKernel(
    WorldGenerationComputeKernel kernel) noexcept {
  // BiomeIdBucket names BlockBiome + EnvironmentBiome. TerrainField* remain
  // preparation overlays (uint16 packed in uint32) — not ServerTile.
  if (kernel == WorldGenerationComputeKernel::BiomeIdBucket)
    return (uint32_t)WorldGenerationBaseTileField::BlockBiome
        | (uint32_t)WorldGenerationBaseTileField::EnvironmentBiome;
  return 0u;
}

WorldGenerationComputeBaseTilesMappingRecord WorldGenerationComputeBaseTilesMapping::map(
    WorldGenerationComputeBaseTilesMappingOffer const& offer) noexcept {
  WorldGenerationComputeBaseTilesMappingRecord record;
  record.tilesMapped = false;
  record.installedToLive = false;

  if (!m_enabled) {
    record.verdict = WorldGenerationComputeBaseTilesMappingVerdict::RefusedDisabled;
    m_last = record;
    return record;
  }
  if (offer.requestInstallToLive) {
    record.verdict = WorldGenerationComputeBaseTilesMappingVerdict::RefusedInstallToLive;
    m_last = record;
    return record;
  }
  if (offer.requestMaterializeServerTiles) {
    record.verdict = WorldGenerationComputeBaseTilesMappingVerdict::RefusedSemanticMaterialize;
    m_last = record;
    return record;
  }
  if (!offer.publication || offer.publication->values.empty()) {
    record.verdict = WorldGenerationComputeBaseTilesMappingVerdict::RefusedNoPublication;
    m_last = record;
    return record;
  }

  auto const& pub = *offer.publication;
  record.ticket = pub.ticket;
  record.identity = pub.identity;
  record.valueCount = pub.values.size();

  if (!WorldGenerationComputePublishGate::isLivePublishKernel(pub.identity.kernel)) {
    record.verdict = WorldGenerationComputeBaseTilesMappingVerdict::RefusedKernel;
    record.overlayKind = "dense_or_non_live_kernel";
    m_last = record;
    return record;
  }

  if (offer.expectedValueCount != 0 && pub.values.size() != offer.expectedValueCount) {
    record.verdict = WorldGenerationComputeBaseTilesMappingVerdict::RefusedShapeMismatch;
    record.overlayKind = overlayKindForKernel(pub.identity.kernel);
    record.plannedBaseTileFields = plannedFieldsForKernel(pub.identity.kernel);
    m_last = record;
    return record;
  }

  record.overlayKind = overlayKindForKernel(pub.identity.kernel);
  record.plannedBaseTileFields = plannedFieldsForKernel(pub.identity.kernel);
  record.verdict = WorldGenerationComputeBaseTilesMappingVerdict::OverlayPlanNamed;
  record.tilesMapped = false;
  record.installedToLive = false;
  m_last = record;
  return record;
}

size_t WorldGenerationComputeBaseTilesMapping::clear() noexcept {
  m_last = {};
  return 1;
}

char const* WorldGenerationComputeBaseTilesMapping::mappingVerdictName(
    WorldGenerationComputeBaseTilesMappingVerdict verdict) noexcept {
  switch (verdict) {
    case WorldGenerationComputeBaseTilesMappingVerdict::OverlayPlanNamed:
      return "OverlayPlanNamed";
    case WorldGenerationComputeBaseTilesMappingVerdict::RefusedDisabled: return "RefusedDisabled";
    case WorldGenerationComputeBaseTilesMappingVerdict::RefusedNoPublication:
      return "RefusedNoPublication";
    case WorldGenerationComputeBaseTilesMappingVerdict::RefusedKernel: return "RefusedKernel";
    case WorldGenerationComputeBaseTilesMappingVerdict::RefusedInstallToLive:
      return "RefusedInstallToLive";
    case WorldGenerationComputeBaseTilesMappingVerdict::RefusedShapeMismatch:
      return "RefusedShapeMismatch";
    case WorldGenerationComputeBaseTilesMappingVerdict::RefusedSemanticMaterialize:
      return "RefusedSemanticMaterialize";
  }
  return nullptr;
}

}
