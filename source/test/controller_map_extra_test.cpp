#include <gtest/gtest.h>

#include "StarControllerMapExtra.hpp"
#include "StarGamepadExtra.hpp"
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

TEST(ControllerMapExtraTest, FamilyCatalogsCompleteAndDistinctFaces) {
  EXPECT_TRUE(ControllerMapExtra::catalogComplete(GamepadConsoleFamily::PlayStation));
  EXPECT_TRUE(ControllerMapExtra::catalogComplete(GamepadConsoleFamily::Xbox));
  EXPECT_TRUE(ControllerMapExtra::catalogComplete(GamepadConsoleFamily::Nintendo));
  EXPECT_TRUE(ControllerMapExtra::catalogComplete(GamepadConsoleFamily::Generic));

  EXPECT_EQ(ControllerMapExtra::faceGlyph(GamepadConsoleFamily::PlayStation, "FaceSouth"), "✕");
  EXPECT_EQ(ControllerMapExtra::faceGlyph(GamepadConsoleFamily::Xbox, "FaceSouth"), "A");
  EXPECT_EQ(ControllerMapExtra::faceGlyph(GamepadConsoleFamily::Nintendo, "FaceSouth"), "B");
  EXPECT_EQ(ControllerMapExtra::faceOrFallback(GamepadConsoleFamily::Xbox, "MissingId"), "MissingId");

  EXPECT_EQ(ControllerMapExtra::mapTitle(GamepadConsoleFamily::PlayStation), "DualSense");
  EXPECT_EQ(ControllerMapExtra::mapTitle(GamepadConsoleFamily::Xbox), "Xbox");
  EXPECT_EQ(ControllerMapExtra::mapTitle(GamepadConsoleFamily::Generic, true), "Steam Deck");

  auto deck = ControllerMapExtra::steamDeckMapEntries();
  EXPECT_EQ(deck.size(), ControllerMapExtra::requiredLogicalIds().size());
  bool foundPad = false;
  for (auto const& e : deck) {
    if (e.id == "Touchpad") {
      EXPECT_EQ(e.face, "R-Pad");
      foundPad = true;
    }
  }
  EXPECT_TRUE(foundPad);
}

TEST(ControllerMapExtraTest, SteamDeckNameAndSteamInputResidual) {
  EXPECT_TRUE(GamepadExtra::looksLikeSteamDeckName("Steam Deck Controller"));
  EXPECT_TRUE(GamepadExtra::looksLikeSteamDeckName("Steam Virtual Gamepad"));
  EXPECT_TRUE(GamepadExtra::looksLikeSteamDeckName("Valve Neptune"));
  EXPECT_FALSE(GamepadExtra::looksLikeSteamDeckName("Xbox 360 Controller"));
  EXPECT_FALSE(GamepadExtra::steamInputApiActive());

  GamepadExtra::clearConnectedDevices();
  GamepadExtra::notifyDeviceAdded(7, /*Standard*/ 1, "Steam Virtual Gamepad");
  EXPECT_EQ(GamepadExtra::deviceFamily(7), GamepadConsoleFamily::Generic);
  EXPECT_TRUE(GamepadExtra::looksLikeSteamDeckName(GamepadExtra::deviceName(7)));
  // Without primary lock, primaryLooksLikeSteamDeck is false until axis accept.
  EXPECT_FALSE(GamepadExtra::primaryLooksLikeSteamDeck());
  EXPECT_TRUE(GamepadExtra::acceptAxisFrom(7, 0.5f));
  EXPECT_TRUE(GamepadExtra::primaryLooksLikeSteamDeck());
  GamepadExtra::clearConnectedDevices();
}
