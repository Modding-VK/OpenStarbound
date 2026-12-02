#pragma once

#include "StarAssets.hpp"
#include "StarRoot.hpp"
#include "StarTilesetDatabase.hpp"
#include "StarWorldGenerationTmxShadowAssets.hpp"

namespace Star {

// A2-MD-02 · OT-204: Root Assets / tilesetDatabase path for MD-02 vivo (beyond
// ShadowAssetStore fixture). Supplies tileset Json the same way
// TilesetDatabase::readTileset does (assets->json), and can confirm
// tilesetDatabase()->get resolves — without materializing dungeon brushes.
// DenseUint32 OFF. Do not construct Root from NoAssets tests; use Fake source.
struct WorldGenerationTmxRootTilesetSource {
  static constexpr bool DenseUint32 = false;

  Maybe<Json> getJson(String const& path) const {
    try {
      auto assets = Root::singleton().assets();
      if (!assets)
        return {};
      return assets->json(path);
    } catch (...) {
      return {};
    }
  }

  // TMXMap vivo parity: same asset key tilesetDatabase loads.
  bool tilesetDatabaseResolves(String const& path) const {
    try {
      auto db = Root::singleton().tilesetDatabase();
      if (!db)
        return false;
      return (bool)db->get(path);
    } catch (...) {
      return false;
    }
  }
};

}


