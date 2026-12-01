#pragma once

#include "StarJson.hpp"
#include "StarMaybe.hpp"
#include "StarWorldRegionPersistedConfig.hpp"

namespace Star {

class WorldStorage;

// A4-PC-LIVE Product bridge: knobs-min ↔ WorldStorage worldMetadata (SQLite/.world).
// Header forward-declares WorldStorage so NoAssets contract_tests avoid Entity
// vtables from StarWorldStorage.hpp. Real persist/reload live in Product.cpp
// (star_game); contract stub supplies FakeHost-safe symbols. DenseUint32 OFF.
// Shadow remains ByteArray/FakeStorage-only (WritesWorldStorage=false forever).

class WorldRegionPersistedConfigProduct {
public:
  static constexpr bool WritesWorldStorage = true;
  static constexpr bool OpensSqlite = true;
  static constexpr bool RenamesPerformanceMode = false;
  static constexpr bool ActivatesFromPerformanceModeString = false;
  static constexpr char const* MetadataIdentifier = "WorldRegionPersistedConfig";

  void clear();
  bool empty() const;
  Maybe<WorldRegionPersistedConfigSnapshot> held() const;

  static uint64_t fingerprintProductKnobs(WorldRegionPersistedConfigSnapshot const& snap);
  static bool matchProductKnobs(WorldRegionPersistedConfigSnapshot const& pre,
      WorldRegionPersistedConfigSnapshot const& post);

  // R-G1 — write knobs-min into WorldStorage worldMetadata.
  WorldRegionPersistedConfigResult persistToWorldStorage(WorldStorage& storage,
      WorldRegionPersistedConfigSnapshot const& knobs);

  // R-G2 — read knobs-min after AdoptKeepFile reopen.
  WorldRegionPersistedConfigResult reloadFromWorldStorage(WorldStorage& storage);

private:
  static Json encodeKnobs(WorldRegionPersistedConfigSnapshot const& snap);
  static Maybe<WorldRegionPersistedConfigSnapshot> decodeKnobs(Json const& content);

  Maybe<WorldRegionPersistedConfigSnapshot> m_held;
};

}
