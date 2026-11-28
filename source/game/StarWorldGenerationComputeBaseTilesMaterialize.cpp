#include "StarWorldGenerationComputeBaseTilesMaterialize.hpp"
#include "StarGameTypes.hpp"

namespace Star {

size_t WorldGenerationComputeBaseTilesMaterialize::sectorTileWordCount() noexcept {
  return WorldSectorSize * WorldSectorSize;
}

WorldGenerationComputeBaseTilesMaterializeRecord
WorldGenerationComputeBaseTilesMaterialize::materialize(
    WorldGenerationComputeBaseTilesMaterializeOffer const& offer) {
  WorldGenerationComputeBaseTilesMaterializeRecord record;
  record.installedToLive = false;
  record.fullServerTiles = false;

  if (!m_enabled) {
    record.verdict = WorldGenerationComputeBaseTilesMaterializeVerdict::RefusedDisabled;
    m_last = record;
    return record;
  }
  if (offer.requestInstallToLive) {
    record.verdict = WorldGenerationComputeBaseTilesMaterializeVerdict::RefusedInstallToLive;
    m_last = record;
    return record;
  }
  if (offer.requestFullServerTileArray) {
    record.verdict = WorldGenerationComputeBaseTilesMaterializeVerdict::RefusedFullServerTiles;
    m_last = record;
    return record;
  }
  if (!offer.publication || offer.publication->values.empty()) {
    record.verdict = WorldGenerationComputeBaseTilesMaterializeVerdict::RefusedNoPublication;
    m_last = record;
    return record;
  }

  auto const& pub = *offer.publication;
  record.ticket = pub.ticket;
  record.identity = pub.identity;

  if (pub.identity.kernel != WorldGenerationComputeKernel::BiomeIdBucket) {
    // TerrainField* and DenseUint32 are not BlockBiome channels.
    record.verdict = WorldGenerationComputeBaseTilesMaterializeVerdict::RefusedKernel;
    m_last = record;
    return record;
  }

  size_t const need = sectorTileWordCount();
  if (pub.values.size() != need) {
    record.verdict = WorldGenerationComputeBaseTilesMaterializeVerdict::RefusedShapeMismatch;
    m_last = record;
    return record;
  }

  m_channel.clear();
  m_channel.reserve(need);
  for (uint32_t word : pub.values) {
    uint32_t clamped = word > 255u ? 255u : word;
    m_channel.append((BiomeIndex)clamped);
  }

  record.blockBiomeChannel = m_channel;
  record.tilesMaterialized = m_channel.size();
  record.installedToLive = false;
  record.fullServerTiles = false;
  record.verdict =
      WorldGenerationComputeBaseTilesMaterializeVerdict::MaterializedBlockBiomePrivate;
  m_last = record;
  return record;
}

size_t WorldGenerationComputeBaseTilesMaterialize::clear() noexcept {
  size_t n = m_channel.size();
  m_channel.clear();
  m_last = {};
  return n;
}

char const* WorldGenerationComputeBaseTilesMaterialize::materializeVerdictName(
    WorldGenerationComputeBaseTilesMaterializeVerdict verdict) noexcept {
  switch (verdict) {
    case WorldGenerationComputeBaseTilesMaterializeVerdict::MaterializedBlockBiomePrivate:
      return "MaterializedBlockBiomePrivate";
    case WorldGenerationComputeBaseTilesMaterializeVerdict::RefusedDisabled:
      return "RefusedDisabled";
    case WorldGenerationComputeBaseTilesMaterializeVerdict::RefusedNoPublication:
      return "RefusedNoPublication";
    case WorldGenerationComputeBaseTilesMaterializeVerdict::RefusedKernel: return "RefusedKernel";
    case WorldGenerationComputeBaseTilesMaterializeVerdict::RefusedShapeMismatch:
      return "RefusedShapeMismatch";
    case WorldGenerationComputeBaseTilesMaterializeVerdict::RefusedInstallToLive:
      return "RefusedInstallToLive";
    case WorldGenerationComputeBaseTilesMaterializeVerdict::RefusedFullServerTiles:
      return "RefusedFullServerTiles";
  }
  return nullptr;
}

}
