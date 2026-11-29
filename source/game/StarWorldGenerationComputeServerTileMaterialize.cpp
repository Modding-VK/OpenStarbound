#include "StarWorldGenerationComputeServerTileMaterialize.hpp"
#include "StarGameTypes.hpp"

namespace Star {

size_t WorldGenerationComputeServerTileMaterialize::sectorTileCount() noexcept {
  return WorldSectorSize * WorldSectorSize;
}

bool WorldGenerationComputeServerTileMaterialize::bridgeChannelsForLiveInstall(
    ServerTileSectorArray::Array const& sector, List<BiomeIndex>& blockOut,
    List<BiomeIndex>& envOut) {
  blockOut.clear();
  envOut.clear();
  size_t const need = sectorTileCount();
  blockOut.reserve(need);
  envOut.reserve(need);
  for (size_t y = 0; y < WorldSectorSize; ++y) {
    for (size_t x = 0; x < WorldSectorSize; ++x) {
      auto const& tile = sector(x, y);
      blockOut.append(tile.blockBiomeIndex);
      envOut.append(tile.environmentBiomeIndex);
    }
  }
  return blockOut.size() == need && envOut.size() == need;
}

WorldGenerationComputeServerTileMaterializeRecord
WorldGenerationComputeServerTileMaterialize::materialize(
    WorldGenerationComputeServerTileMaterializeOffer const& offer) {
  WorldGenerationComputeServerTileMaterializeRecord record;
  record.installedToLive = false;
  record.privateServerTileArray = false;
  record.semanticComplete = false;
  record.appliedBaseTileFields = 0;
  record.tilesMaterialized = 0;

  if (!m_enabled) {
    record.verdict = WorldGenerationComputeServerTileMaterializeVerdict::RefusedDisabled;
    m_last = record;
    return record;
  }
  if (offer.requestInstallToLive) {
    record.verdict = WorldGenerationComputeServerTileMaterializeVerdict::RefusedInstallToLive;
    m_last = record;
    return record;
  }
  if (offer.requestInventFromTerrainField) {
    record.verdict = WorldGenerationComputeServerTileMaterializeVerdict::RefusedSemanticInvent;
    m_last = record;
    return record;
  }
  if (!offer.publication || offer.publication->values.empty()) {
    record.verdict = WorldGenerationComputeServerTileMaterializeVerdict::RefusedNoPublication;
    m_last = record;
    return record;
  }

  auto const& pub = *offer.publication;
  record.ticket = pub.ticket;
  record.identity = pub.identity;

  if (pub.identity.kernel != WorldGenerationComputeKernel::BiomeIdBucket) {
    // DenseUint32 / TerrainField* cannot safely fill ServerTile structs.
    record.verdict = WorldGenerationComputeServerTileMaterializeVerdict::RefusedKernel;
    m_last = record;
    return record;
  }

  size_t const need = sectorTileCount();
  if (pub.values.size() != need) {
    record.verdict = WorldGenerationComputeServerTileMaterializeVerdict::RefusedShapeMismatch;
    m_last = record;
    return record;
  }

  if (offer.baseMode == WorldGenerationComputeServerTileBaseMode::MergeFromBase
      && !offer.baseSector) {
    record.verdict =
        WorldGenerationComputeServerTileMaterializeVerdict::RefusedNoBaseWhenRequired;
    m_last = record;
    return record;
  }

  // Private owned array — never aliases caller/WorldStorage buffers.
  auto sector = std::make_unique<ServerTileSectorArray::Array>();
  if (offer.baseMode == WorldGenerationComputeServerTileBaseMode::MergeFromBase) {
    // Copy base first — never write through to caller's buffer.
    *sector = *offer.baseSector;
  }

  size_t i = 0;
  for (size_t y = 0; y < WorldSectorSize; ++y) {
    for (size_t x = 0; x < WorldSectorSize; ++x) {
      uint32_t word = pub.values[i++];
      uint32_t clamped = word > 255u ? 255u : word;
      // BiomeIdBucket → BlockBiome + EnvironmentBiome; preserve other fields.
      (*sector)(x, y).blockBiomeIndex = (BiomeIndex)clamped;
      (*sector)(x, y).environmentBiomeIndex = (BiomeIndex)clamped;
    }
  }

  m_sector = std::move(sector);
  record.tilesMaterialized = need;
  record.appliedBaseTileFields =
      (uint32_t)WorldGenerationBaseTileField::BlockBiome
      | (uint32_t)WorldGenerationBaseTileField::EnvironmentBiome;
  record.privateServerTileArray = true;
  record.installedToLive = false;
  // Block+Env biome-index contract complete for this private sector.
  // Materials/collision/liquid remain out of scope (never DenseUint32 invent).
  record.semanticComplete = true;
  record.verdict =
      WorldGenerationComputeServerTileMaterializeVerdict::MaterializedPrivateServerTileSector;
  m_last = record;
  return record;
}

size_t WorldGenerationComputeServerTileMaterialize::clear() noexcept {
  size_t n = m_sector ? sectorTileCount() : 0;
  m_sector.reset();
  m_last = {};
  m_enabled = false;
  return n;
}

char const* WorldGenerationComputeServerTileMaterialize::verdictName(
    WorldGenerationComputeServerTileMaterializeVerdict verdict) noexcept {
  switch (verdict) {
    case WorldGenerationComputeServerTileMaterializeVerdict::MaterializedPrivateServerTileSector:
      return "MaterializedPrivateServerTileSector";
    case WorldGenerationComputeServerTileMaterializeVerdict::RefusedDisabled:
      return "RefusedDisabled";
    case WorldGenerationComputeServerTileMaterializeVerdict::RefusedNoPublication:
      return "RefusedNoPublication";
    case WorldGenerationComputeServerTileMaterializeVerdict::RefusedKernel:
      return "RefusedKernel";
    case WorldGenerationComputeServerTileMaterializeVerdict::RefusedShapeMismatch:
      return "RefusedShapeMismatch";
    case WorldGenerationComputeServerTileMaterializeVerdict::RefusedInstallToLive:
      return "RefusedInstallToLive";
    case WorldGenerationComputeServerTileMaterializeVerdict::RefusedNoBaseWhenRequired:
      return "RefusedNoBaseWhenRequired";
    case WorldGenerationComputeServerTileMaterializeVerdict::RefusedSemanticInvent:
      return "RefusedSemanticInvent";
  }
  return nullptr;
}

}
