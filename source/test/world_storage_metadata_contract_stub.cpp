#include "StarWorldStorage.hpp"

namespace Star {

// Contract-tests-only link stubs: world_generation_contract_tests does not
// compile StarWorldStorage.cpp. A4-PC-LIVE Product.cpp references these two
// entry points; FakeHost PcLiveDriver never calls them (Miss/Skip early).
// Live .world proof stays on Desktop/probe linked with star_game.
// DenseUint32 OFF.

VersionedJson WorldStorage::worldMetadata() {
  return VersionedJson();
}

void WorldStorage::setWorldMetadata(VersionedJson const&) {}

}
