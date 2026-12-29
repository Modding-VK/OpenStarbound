#include "StarLogicalWindowTestWorld.hpp"

using namespace Star;

namespace {

class LogicalWindowSectorTableTest : public Star::Test::LogicalWindowTestWorld {
protected:
  bool regionActive(RectI const& region) {
    server->lockLogicalWindowLive();
    bool active = server->regionActive(region);
    server->unlockLogicalWindowLive();
    return active;
  }
};

}

// Every generated region adds sectors to the table while the threads of the
// regions before it still visit their complete sectors. The caller holds no
// lock, like the one that creates a world. Only ThreadSanitizer can see an
// unlocked lookup here; without it this checks that all regions finish.
TEST_F(LogicalWindowSectorTableTest, RegionsGenerateWhileTheSectorTableGrows) {
  setPreview(true);
  requireReturns("Generating regions across the world", [&] {
    createWorld();
    for (int x = 16; x < 2048; x += 384) {
      for (int y : {16, 144})
        server->generateRegion(RectI::withSize({x, y}, {1, 1}));
      EXPECT_TRUE(regionActive(RectI::withSize({x, 16}, {1, 1})));
    }
  });
}
