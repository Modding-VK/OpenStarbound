#include <gtest/gtest.h>

#include "StarControllerMapExtra.hpp"
#include "StarSet.hpp"

using namespace Star;

TEST(ControllerMapExtraTest, RequiredDualSenseIdsPresentOnce) {
  auto required = ControllerMapExtra::requiredDualSenseIds();
  EXPECT_EQ(required.size(), 11u);
  EXPECT_TRUE(ControllerMapExtra::dualSenseCatalogComplete());

  // Focus face + system + shoulders
  HashSet<String> need;
  for (auto const& id : required)
    need.add(id);
  EXPECT_TRUE(need.contains("L1"));
  EXPECT_TRUE(need.contains("L2"));
  EXPECT_TRUE(need.contains("R1"));
  EXPECT_TRUE(need.contains("R2"));
  EXPECT_TRUE(need.contains("Triangle"));
  EXPECT_TRUE(need.contains("Circle"));
  EXPECT_TRUE(need.contains("Cross"));
  EXPECT_TRUE(need.contains("Square"));
  EXPECT_TRUE(need.contains("Create"));
  EXPECT_TRUE(need.contains("Options"));
  EXPECT_TRUE(need.contains("Touchpad"));
}

TEST(ControllerMapExtraTest, EntriesHaveAnchorsAndActions) {
  auto entries = ControllerMapExtra::dualSenseEntries();
  EXPECT_EQ(entries.size(), ControllerMapExtra::requiredDualSenseIds().size());
  for (auto const& e : entries) {
    EXPECT_FALSE(e.id.empty());
    EXPECT_FALSE(e.face.empty());
    EXPECT_FALSE(e.action.empty());
    EXPECT_GE(e.anchor[0], 0.f);
    EXPECT_LE(e.anchor[0], 1.f);
    EXPECT_GE(e.anchor[1], 0.f);
    EXPECT_LE(e.anchor[1], 1.f);
  }
}
