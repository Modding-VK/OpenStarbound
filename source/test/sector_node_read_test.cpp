#include "gtest/gtest.h"

#include "StarSectorNodeRead.hpp"

using namespace Star;

TEST(SectorNodeReadTest, N1True) {
  SectorNodeRead r;
  r.inputLevel[{3, 4}] = {true};
  r.inputStale[{3, 4}] = {false};
  bool stale = true;
  EXPECT_TRUE(readInput(r, {3, 4}, 0, &stale));
  EXPECT_FALSE(stale);
}

TEST(SectorNodeReadTest, N2MissingTile) {
  SectorNodeRead r;
  bool stale = false;
  EXPECT_FALSE(readInput(r, {9, 9}, 0, &stale));
  EXPECT_TRUE(stale);
}

TEST(SectorNodeReadTest, N3TwoStepSequence) {
  SectorNodeRead prev;
  prev.inputLevel[{1, 1}] = {false};
  prev.inputStale[{1, 1}] = {false};
  bool stale = false;
  EXPECT_FALSE(readInput(prev, {1, 1}, 0, &stale)); // update N sees old

  SectorNodeRead next;
  next.inputLevel[{1, 1}] = {true};
  next.inputStale[{1, 1}] = {false};
  EXPECT_TRUE(readInput(next, {1, 1}, 0, &stale)); // update N+1 sees publish
}

TEST(SectorNodeReadTest, N4ChangeCounter) {
  int applied = 0;
  auto applyChange = [&](bool changed) {
    if (changed)
      ++applied;
  };
  applyChange(true);
  applyChange(false);
  EXPECT_EQ(applied, 1);
}

TEST(SectorNodeReadTest, N5OwnOutput) {
  List<bool> local{false, true};
  EXPECT_TRUE(readOwnOutput(local, 1));
  EXPECT_FALSE(readOwnOutput(local, 0));
}

TEST(SectorNodeReadTest, N7StableTrueSurvivesUnchangedStep) {
  SectorNodeRead prior;
  prior.inputLevel[{4, 5}] = {true};
  prior.inputStale[{4, 5}] = {false};

  SectorNodeRead accum;
  seedNodeReadFromPrior(accum, prior);
  // Wiring step with no InputChange for this node: the last true level stays.
  bool stale = true;
  EXPECT_TRUE(readInput(accum, {4, 5}, 0, &stale));
  EXPECT_FALSE(stale);

  // A later change to false still reaches the sector-owned read.
  writeNodeLevel(accum, {4, 5}, 0, false, false);
  stale = true;
  EXPECT_FALSE(readInput(accum, {4, 5}, 0, &stale));
  EXPECT_FALSE(stale);
}

TEST(SectorNodeReadTest, N8MissingTileStaysFalseAfterSeed) {
  SectorNodeRead prior;
  SectorNodeRead accum;
  seedNodeReadFromPrior(accum, prior);
  bool stale = false;
  EXPECT_FALSE(readInput(accum, {9, 9}, 0, &stale));
  EXPECT_TRUE(stale);
  EXPECT_FALSE(hasPublishedInput(accum, {9, 9}, 0));
}

TEST(SectorNodeReadTest, N9ColdStartMissingUsesLocal) {
  SectorNodeRead prior;
  bool stale = true;
  // Never published: fall back to local true (legacy wired gate).
  EXPECT_TRUE(readInputColdStart(prior, {9, 9}, 0, true, &stale));
  EXPECT_FALSE(stale);
  stale = true;
  EXPECT_FALSE(readInputColdStart(prior, {9, 9}, 0, false, &stale));
  EXPECT_FALSE(stale);
}

TEST(SectorNodeReadTest, N10PublishedPriorWinsOverLocal) {
  SectorNodeRead prior;
  writeNodeLevel(prior, {2, 3}, 0, false, false);
  bool stale = true;
  // Published false must win even if local is true (no cold-start once published).
  EXPECT_FALSE(readInputColdStart(prior, {2, 3}, 0, true, &stale));
  EXPECT_FALSE(stale);
  writeNodeLevel(prior, {2, 3}, 0, true, false);
  stale = true;
  EXPECT_TRUE(readInputColdStart(prior, {2, 3}, 0, false, &stale));
  EXPECT_FALSE(stale);
}

TEST(SectorNodeReadTest, N6ModeOffSkipsMap) {
  int reads = 0;
  SectorNodeRead r;
  r.inputLevel[{0, 0}] = {true};
  r.inputStale[{0, 0}] = {false};
  bool v = selectInput(true,
      [&]() { return false; },
      [&]() {
        ++reads;
        bool stale = false;
        return readInput(r, {0, 0}, 0, &stale);
      });
  EXPECT_FALSE(v);
  EXPECT_EQ(reads, 0);
  v = selectInput(false,
      [&]() { return false; },
      [&]() {
        ++reads;
        bool stale = false;
        return readInput(r, {0, 0}, 0, &stale);
      });
  EXPECT_TRUE(v);
  EXPECT_EQ(reads, 1);
}
