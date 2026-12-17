#include <gtest/gtest.h>

#include "StarGamepadExtra.hpp"

using namespace Star;

class GamepadExtraTest : public ::testing::Test {
protected:
  void SetUp() override {
    GamepadExtra::setMode(GamepadExtraMode::Off);
    GamepadExtra::clearConnectedDevices();
    GamepadExtra::setAgentStickInjectLatch(false);
    GamepadExtra::resetAimAssistState();
    GamepadExtra::setAimSmartAssist(false);
    GamepadExtra::setAimSmartPreferSolid(false);
    GamepadExtra::setAimCursorHidden(false);
    GamepadExtra::clearSoftPointerActivity();
    GamepadExtra::setAimControlMode(GamepadExtra::AimControlMode::Bolinha);
  }

  void TearDown() override {
    GamepadExtra::setMode(GamepadExtraMode::Off);
    GamepadExtra::clearConnectedDevices();
    GamepadExtra::setAgentStickInjectLatch(false);
    GamepadExtra::resetAimAssistState();
    GamepadExtra::setAimSmartAssist(false);
    GamepadExtra::setAimSmartPreferSolid(false);
    GamepadExtra::setAimCursorHidden(false);
    GamepadExtra::clearSoftPointerActivity();
    GamepadExtra::setAimControlMode(GamepadExtra::AimControlMode::Bolinha);
  }
};

TEST_F(GamepadExtraTest, DefaultOff) {
  EXPECT_EQ(GamepadExtra::mode(), GamepadExtraMode::Off);
  EXPECT_FALSE(GamepadExtra::enabled());
  EXPECT_FALSE(GamepadExtra::deviceConnected());
  EXPECT_FALSE(GamepadExtra::active());
  EXPECT_FALSE(GamepadExtra::usesStickAim());
  EXPECT_FALSE(GamepadExtra::usesStickForUiCursor());
}

TEST_F(GamepadExtraTest, SetEnabledMapsToHybridDeck) {
  GamepadExtra::setEnabled(true);
  EXPECT_EQ(GamepadExtra::mode(), GamepadExtraMode::HybridDeck);
  EXPECT_TRUE(GamepadExtra::enabled());
  EXPECT_TRUE(GamepadExtra::usesStickAim());
  // OT-351: HybridDeck drives bolinha/UI cursor via screen-edge mapping.
  EXPECT_TRUE(GamepadExtra::usesStickForUiCursor());
  GamepadExtra::setEnabled(false);
  EXPECT_EQ(GamepadExtra::mode(), GamepadExtraMode::Off);
}

TEST_F(GamepadExtraTest, PreferenceAloneDoesNotActivate) {
  GamepadExtra::setEnabled(true);
  EXPECT_TRUE(GamepadExtra::enabled());
  EXPECT_FALSE(GamepadExtra::deviceConnected());
  EXPECT_FALSE(GamepadExtra::active());
}

TEST_F(GamepadExtraTest, DeviceAloneDoesNotActivate) {
  GamepadExtra::notifyDeviceAdded(1);
  EXPECT_TRUE(GamepadExtra::deviceConnected());
  EXPECT_FALSE(GamepadExtra::enabled());
  EXPECT_FALSE(GamepadExtra::active());
}

TEST_F(GamepadExtraTest, ActiveRequiresHybridDeckAndDevice) {
  GamepadExtra::setMode(GamepadExtraMode::HybridDeck);
  GamepadExtra::notifyDeviceAdded(7);
  EXPECT_TRUE(GamepadExtra::active());
  EXPECT_EQ(GamepadExtra::connectedDeviceCount(), 1u);

  GamepadExtra::notifyDeviceRemoved(7);
  EXPECT_FALSE(GamepadExtra::deviceConnected());
  EXPECT_FALSE(GamepadExtra::active());
}

TEST_F(GamepadExtraTest, AgentStickInjectLatchActivatesWithoutPad) {
  // Extra5 #42 MCP: HybridDeck + inject latch → active without physical pad.
  GamepadExtra::setMode(GamepadExtraMode::HybridDeck);
  EXPECT_FALSE(GamepadExtra::deviceConnected());
  EXPECT_FALSE(GamepadExtra::active());
  GamepadExtra::setAgentStickInjectLatch(true);
  EXPECT_TRUE(GamepadExtra::agentStickInjectLatch());
  EXPECT_TRUE(GamepadExtra::active());
  GamepadExtra::setAgentStickInjectLatch(false);
  EXPECT_FALSE(GamepadExtra::active());
  // Latch alone does not activate while mode Off.
  GamepadExtra::setMode(GamepadExtraMode::Off);
  GamepadExtra::setAgentStickInjectLatch(true);
  EXPECT_FALSE(GamepadExtra::active());
}

TEST_F(GamepadExtraTest, PrimaryLockIgnoresOtherDevice) {
  GamepadExtra::setMode(GamepadExtraMode::HybridDeck);
  GamepadExtra::notifyDeviceAdded(1);
  GamepadExtra::notifyDeviceAdded(2);

  EXPECT_TRUE(GamepadExtra::acceptAxisFrom(1, 0.9f));
  ASSERT_TRUE(GamepadExtra::primaryDevice());
  EXPECT_EQ(*GamepadExtra::primaryDevice(), 1u);

  EXPECT_FALSE(GamepadExtra::acceptAxisFrom(2, 1.0f));
  EXPECT_EQ(*GamepadExtra::primaryDevice(), 1u);

  // Primary still accepts small updates (stick return to center).
  EXPECT_TRUE(GamepadExtra::acceptAxisFrom(1, 0.0f));
}

TEST_F(GamepadExtraTest, PrimaryIdleReleases) {
  GamepadExtra::setMode(GamepadExtraMode::HybridDeck);
  GamepadExtra::notifyDeviceAdded(3);
  EXPECT_TRUE(GamepadExtra::acceptAxisFrom(3, 0.8f));
  ASSERT_TRUE(GamepadExtra::primaryDevice());

  unsigned idle = GamepadExtra::primaryIdleFrames();
  for (unsigned i = 0; i < idle; ++i)
    GamepadExtra::tickPrimaryIdle();

  EXPECT_FALSE(GamepadExtra::primaryDevice());
  // Other device can acquire after release.
  GamepadExtra::notifyDeviceAdded(4);
  EXPECT_TRUE(GamepadExtra::acceptAxisFrom(4, 0.7f));
  ASSERT_TRUE(GamepadExtra::primaryDevice());
  EXPECT_EQ(*GamepadExtra::primaryDevice(), 4u);
}

TEST_F(GamepadExtraTest, RemovePrimaryClearsLock) {
  GamepadExtra::setMode(GamepadExtraMode::HybridDeck);
  GamepadExtra::notifyDeviceAdded(5);
  GamepadExtra::notifyDeviceAdded(6);
  EXPECT_TRUE(GamepadExtra::acceptAxisFrom(5, 1.0f));
  GamepadExtra::notifyDeviceRemoved(5);
  EXPECT_FALSE(GamepadExtra::primaryDevice());
  EXPECT_TRUE(GamepadExtra::acceptAxisFrom(6, 0.9f));
  EXPECT_EQ(*GamepadExtra::primaryDevice(), 6u);
}

TEST_F(GamepadExtraTest, DeadzoneZerosInside) {
  auto out = GamepadExtra::applyDeadzone(Vec2F(0.1f, 0.0f), 0.2f);
  EXPECT_EQ(out, Vec2F());
}

TEST_F(GamepadExtraTest, DeadzoneRescalesOutside) {
  auto out = GamepadExtra::applyDeadzone(Vec2F(1.0f, 0.0f), 0.2f);
  EXPECT_NEAR(out[0], 1.0f, 1e-5f);
  EXPECT_NEAR(out[1], 0.0f, 1e-5f);
  out = GamepadExtra::applyDeadzone(Vec2F(0.6f, 0.0f), 0.2f);
  EXPECT_NEAR(out[0], (0.6f - 0.2f) / 0.8f, 1e-5f);
}

TEST_F(GamepadExtraTest, AimOffsetInvertsYAndNullInsideDeadzone) {
  EXPECT_FALSE(GamepadExtra::aimOffset(Vec2F(0.05f, 0.05f), 0.2f, 8.0f));

  auto aim = GamepadExtra::aimOffset(Vec2F(1.0f, 1.0f), 0.0f, 8.0f);
  ASSERT_TRUE(aim);
  EXPECT_GT((*aim)[0], 0.0f);
  EXPECT_LT((*aim)[1], 0.0f); // SDL Y+ down → world Y invert
}

TEST_F(GamepadExtraTest, CameraPanDirectionInvertsY) {
  EXPECT_FALSE(GamepadExtra::cameraPanDirection(Vec2F(0.05f, 0.0f), 0.2f));

  auto pan = GamepadExtra::cameraPanDirection(Vec2F(1.0f, 1.0f), 0.0f);
  ASSERT_TRUE(pan);
  EXPECT_GT((*pan)[0], 0.0f);
  EXPECT_LT((*pan)[1], 0.0f);
}

// B497: L-stick Y↑ jump · Y↓ crouch (SDL Y+ down).
TEST_F(GamepadExtraTest, LeftStickJumpCrouchThresholds) {
  float thr = 0.55f;
  EXPECT_TRUE(GamepadExtra::leftStickJumpHeld(Vec2F(0.0f, -0.6f), thr));
  EXPECT_FALSE(GamepadExtra::leftStickJumpHeld(Vec2F(0.0f, -0.2f), thr));
  EXPECT_FALSE(GamepadExtra::leftStickJumpHeld(Vec2F(0.0f, 0.6f), thr));
  EXPECT_TRUE(GamepadExtra::leftStickCrouchHeld(Vec2F(0.0f, 0.6f), thr));
  EXPECT_FALSE(GamepadExtra::leftStickCrouchHeld(Vec2F(0.0f, 0.2f), thr));
  EXPECT_FALSE(GamepadExtra::leftStickCrouchHeld(Vec2F(0.0f, -0.6f), thr));
}

TEST_F(GamepadExtraTest, CameraPanFactorDefault) {
  EXPECT_NEAR(GamepadExtra::cameraPanFactor(), 2.5f, 1e-4f);
}

TEST_F(GamepadExtraTest, CameraPanSensitivityDefaultBoostsMidTilt) {
  // OT-377 Fix B: default >1 so mid-stick pan is stronger than linear.
  EXPECT_NEAR(GamepadExtra::cameraPanSensitivity(), 2.0f, 1e-4f);
  float midLinear = GamepadExtra::applyAimSensitivity(0.5f, 1.0f);
  float midCurved = GamepadExtra::applyAimSensitivity(0.5f, GamepadExtra::cameraPanSensitivity());
  EXPECT_GT(midCurved, midLinear);
}

TEST_F(GamepadExtraTest, PickNeighborButtonPrefersForward) {
  List<Vec2F> centers = {Vec2F(0, 0), Vec2F(10, 0), Vec2F(0, 10), Vec2F(-5, 0)};
  auto right = GamepadExtra::pickNeighborButton(centers, 0, Vec2F(1, 0));
  ASSERT_TRUE(right);
  EXPECT_EQ(*right, 1u);

  auto up = GamepadExtra::pickNeighborButton(centers, 0, Vec2F(0, 1));
  ASSERT_TRUE(up);
  EXPECT_EQ(*up, 2u);
}

TEST_F(GamepadExtraTest, ToggleEnabled) {
  GamepadExtra::setEnabled(true);
  EXPECT_TRUE(GamepadExtra::enabled());
  GamepadExtra::setEnabled(false);
  EXPECT_FALSE(GamepadExtra::enabled());
}

TEST_F(GamepadExtraTest, AimSensitivityLinearAndBoost) {
  EXPECT_NEAR(GamepadExtra::applyAimSensitivity(0.0f, 1.0f), 0.0f, 1e-5f);
  EXPECT_NEAR(GamepadExtra::applyAimSensitivity(0.5f, 1.0f), 0.5f, 1e-5f);
  EXPECT_NEAR(GamepadExtra::applyAimSensitivity(1.0f, 1.0f), 1.0f, 1e-5f);
  // sensitivity > 1 → larger mid-stick response
  EXPECT_GT(GamepadExtra::applyAimSensitivity(0.5f, 2.0f), 0.5f);
  EXPECT_LT(GamepadExtra::applyAimSensitivity(0.5f, 0.5f), 0.5f);
}

TEST_F(GamepadExtraTest, HybridAimOffsetDefaults) {
  GamepadExtra::setMode(GamepadExtraMode::HybridDeck);
  EXPECT_FALSE(GamepadExtra::hybridAimOffset(Vec2F(0.05f, 0.0f), 0.016f));

  auto aim = GamepadExtra::hybridAimOffset(Vec2F(1.0f, 0.0f), 0.016f);
  ASSERT_TRUE(aim);
  EXPECT_NEAR((*aim)[0], GamepadExtra::aimRange(), 1e-3f);
  EXPECT_NEAR((*aim)[1], 0.0f, 1e-3f);

  // Enter deadzone with default retain=0 → immediate nullopt
  EXPECT_FALSE(GamepadExtra::hybridAimOffset(Vec2F(0.0f, 0.0f), 0.016f));
}

TEST_F(GamepadExtraTest, ScreenEdgeAimFullTiltHitsEdge) {
  Vec2U screen(1920, 1080);
  float dz = 0.0f;

  EXPECT_FALSE(GamepadExtra::screenEdgeAimScreenPos(Vec2F(0.0f, 0.0f), screen, dz));

  auto right = GamepadExtra::screenEdgeAimScreenPos(Vec2F(1.0f, 0.0f), screen, dz);
  ASSERT_TRUE(right);
  EXPECT_NEAR((*right)[0], 1919.0f, 1.0f); // clamp to size-1
  EXPECT_NEAR((*right)[1], 540.0f, 1.0f);

  // SDL Y+ down → screen Y decreases (up is +screen Y).
  auto stickDown = GamepadExtra::screenEdgeAimScreenPos(Vec2F(0.0f, 1.0f), screen, dz);
  ASSERT_TRUE(stickDown);
  EXPECT_NEAR((*stickDown)[0], 960.0f, 1.0f);
  EXPECT_NEAR((*stickDown)[1], 0.0f, 1.0f);

  auto stickUp = GamepadExtra::screenEdgeAimScreenPos(Vec2F(0.0f, -1.0f), screen, dz);
  ASSERT_TRUE(stickUp);
  EXPECT_NEAR((*stickUp)[0], 960.0f, 1.0f);
  EXPECT_NEAR((*stickUp)[1], 1079.0f, 1.0f);
}

TEST_F(GamepadExtraTest, ScreenEdgeAimHalfTiltIsHalfRay) {
  Vec2U screen(800, 600);
  auto mid = GamepadExtra::screenEdgeAimScreenPos(Vec2F(0.5f, 0.0f), screen, 0.0f);
  ASSERT_TRUE(mid);
  // mag 0.5 → halfway from center (400) to right edge (~799)
  EXPECT_NEAR((*mid)[0], 400.0f + 0.5f * 399.0f, 2.0f);
  EXPECT_NEAR((*mid)[1], 300.0f, 1.0f);
}

// OT-406: camera edge-ball always pins to extremity (even mid-stick); gate H-HIDE+Bolinha.
TEST_F(GamepadExtraTest, CameraEdgeBallPinsExtremityAndTracksGate) {
  Vec2U screen(800, 600);
  auto midEdge = GamepadExtra::cameraEdgeBallScreenPos(Vec2F(0.5f, 0.0f), screen, 0.0f);
  ASSERT_TRUE(midEdge);
  EXPECT_NEAR((*midEdge)[0], 799.0f, 1.0f); // full right edge · ¬half-ray
  EXPECT_NEAR((*midEdge)[1], 300.0f, 1.0f);

  auto full = GamepadExtra::cameraEdgeBallScreenPos(Vec2F(1.0f, 0.0f), screen, 0.0f);
  ASSERT_TRUE(full);
  EXPECT_NEAR((*full)[0], 799.0f, 1.0f);

  EXPECT_FALSE(GamepadExtra::cameraTracksEdgeBall());
  GamepadExtra::setEnabled(true);
  GamepadExtra::setAimControlMode(GamepadExtra::AimControlMode::Bolinha);
  EXPECT_FALSE(GamepadExtra::cameraTracksEdgeBall()); // ¬H-HIDE yet
  GamepadExtra::setAimCursorHidden(true);
  EXPECT_TRUE(GamepadExtra::cameraTracksEdgeBall());
  GamepadExtra::setAimControlMode(GamepadExtra::AimControlMode::Mouse);
  EXPECT_FALSE(GamepadExtra::cameraTracksEdgeBall());

  GamepadExtra::setCameraEdgeBallScreenPos(Vec2F(10.f, 20.f));
  ASSERT_TRUE(GamepadExtra::cameraEdgeBallScreenPosLatch());
  EXPECT_NEAR((*GamepadExtra::cameraEdgeBallScreenPosLatch())[0], 10.f, 1e-4f);
  GamepadExtra::setEnabled(false);
  EXPECT_FALSE(GamepadExtra::cameraEdgeBallScreenPosLatch());
}

TEST_F(GamepadExtraTest, ScreenEdgeAimDiagonalHitsBoxEdgeNotCornerRadius) {
  // 45° on a wide screen hits top/bottom before the corner — ray-to-edge (Focus),
  // not fixed-radius disc (Terraria).
  Vec2U screen(1920, 1080);
  auto diag = GamepadExtra::screenEdgeAimScreenPos(Vec2F(1.0f, -1.0f), screen, 0.0f);
  ASSERT_TRUE(diag);
  // dir screen ≈ normalize(1,1) after Y invert of stick (1,-1)→(1,1)
  // tEdge = min(960/√2, 540/√2) = 540/√2 → hits top/bottom edge first
  EXPECT_NEAR((*diag)[1], 1079.0f, 2.0f);
  EXPECT_LT((*diag)[0], 1919.0f);
  EXPECT_GT((*diag)[0], 960.0f);
}

TEST_F(GamepadExtraTest, DefaultAimRangeIsTwelve) {
  EXPECT_NEAR(GamepadExtra::aimRange(), 12.0f, 1e-5f);
  EXPECT_NEAR(GamepadExtra::aimSensitivity(), 1.0f, 1e-5f);
  EXPECT_NEAR(GamepadExtra::aimAccel(), 0.0f, 1e-5f);
  EXPECT_EQ(GamepadExtra::aimRetainFrames(), 0u);
}

TEST_F(GamepadExtraTest, SnapAimToTileFloor) {
  auto snapped = GamepadExtra::snapAimToTile(Vec2F(10.2f, 20.7f));
  EXPECT_NEAR(snapped[0], 10.0f, 1e-5f);
  EXPECT_NEAR(snapped[1], 20.0f, 1e-5f);

  auto neg = GamepadExtra::snapAimToTile(Vec2F(-1.2f, -0.1f));
  EXPECT_NEAR(neg[0], -2.0f, 1e-5f);
  EXPECT_NEAR(neg[1], -1.0f, 1e-5f);

  // Default controllerAimGridSnap OFF → maybeSnapAim passthrough
  EXPECT_FALSE(GamepadExtra::aimGridSnap());
  auto raw = Vec2F(10.2f, 20.7f);
  auto pass = GamepadExtra::maybeSnapAim(raw);
  EXPECT_NEAR(pass[0], raw[0], 1e-5f);
  EXPECT_NEAR(pass[1], raw[1], 1e-5f);
}

TEST_F(GamepadExtraTest, TilesAlongAimHorizontal) {
  auto path = GamepadExtra::tilesAlongAim(Vec2I(0, 0), Vec2I(5, 0), 12u);
  ASSERT_GE(path.size(), 6u);
  EXPECT_EQ(path[0], Vec2I(0, 0));
  EXPECT_EQ(path[path.size() - 1], Vec2I(5, 0));
}

TEST_F(GamepadExtraTest, AimModeDefaultsOff) {
  EXPECT_FALSE(GamepadExtra::aimUseWhileAiming());
  EXPECT_FALSE(GamepadExtra::moveStickAim());
}

TEST_F(GamepadExtraTest, EssentialCycleAndAutoBeamDefaults) {
  EXPECT_FALSE(GamepadExtra::autoSelectBeam());
  EXPECT_FALSE(GamepadExtra::nextEssentialIndex({}, 0u));

  unsigned mask = (1u << 0) | (1u << 2); // BeamAxe + Paint
  auto first = GamepadExtra::nextEssentialIndex({}, mask);
  ASSERT_TRUE(first);
  EXPECT_EQ(*first, 0u);

  auto next = GamepadExtra::nextEssentialIndex(0u, mask);
  ASSERT_TRUE(next);
  EXPECT_EQ(*next, 2u);

  auto wrap = GamepadExtra::nextEssentialIndex(2u, mask);
  ASSERT_TRUE(wrap);
  EXPECT_EQ(*wrap, 0u);
}

TEST_F(GamepadExtraTest, SmartSurfaceEmptyOnPath) {
  auto path = GamepadExtra::tilesAlongAim(Vec2I(0, 0), Vec2I(5, 0), 12u);
  HashSet<Vec2I> occupied;
  occupied.add(Vec2I(2, 0));
  auto surface = GamepadExtra::firstSurfaceEmptyOnPath(path, occupied);
  ASSERT_TRUE(surface);
  // (1,0) is empty with neighbor (2,0) and appears before (3,0)
  EXPECT_EQ(*surface, Vec2I(1, 0));

  HashSet<Vec2I> empty;
  EXPECT_FALSE(GamepadExtra::firstSurfaceEmptyOnPath(path, empty));

  EXPECT_FALSE(GamepadExtra::aimSmartAssist());
  EXPECT_EQ(GamepadExtra::aimSmartMode(), GamepadExtra::AimSmartMode::Off);
  auto raw = Vec2F(4.2f, 0.4f);
  auto pass = GamepadExtra::maybeSmartAim(Vec2F(0.1f, 0.1f), raw, occupied);
  EXPECT_NEAR(pass[0], raw[0], 1e-5f);
  EXPECT_NEAR(pass[1], raw[1], 1e-5f);
}

// G-T4 PreferSolid NoAssets Aceita N0–N8 (under-fire stick; PlaceSurface regress).
TEST_F(GamepadExtraTest, PreferSolidN0_OffPassthrough) {
  HashSet<Vec2I> occupied;
  occupied.add(Vec2I(2, 0));
  auto raw = Vec2F(4.2f, 0.4f);
  EXPECT_EQ(GamepadExtra::aimSmartMode(), GamepadExtra::AimSmartMode::Off);
  auto pass = GamepadExtra::maybeSmartAim(Vec2F(0.1f, 0.1f), raw, occupied, true);
  EXPECT_NEAR(pass[0], raw[0], 1e-5f);
  EXPECT_NEAR(pass[1], raw[1], 1e-5f);
}

TEST_F(GamepadExtraTest, PreferSolidN1_PlaceSurfaceEmpty) {
  GamepadExtra::setAimSmartAssist(true);
  EXPECT_EQ(GamepadExtra::aimSmartMode(), GamepadExtra::AimSmartMode::PlaceSurface);
  HashSet<Vec2I> occupied;
  occupied.add(Vec2I(2, 0));
  auto aim = GamepadExtra::maybeSmartAim(Vec2F(0.1f, 0.1f), Vec2F(5.2f, 0.4f), occupied, false);
  EXPECT_NEAR(aim[0], 1.5f, 1e-5f);
  EXPECT_NEAR(aim[1], 0.5f, 1e-5f);
}

TEST_F(GamepadExtraTest, PreferSolidN2_PlaceSurfaceNoSurfacePassthrough) {
  GamepadExtra::setAimSmartAssist(true);
  HashSet<Vec2I> empty;
  auto raw = Vec2F(4.2f, 0.4f);
  auto pass = GamepadExtra::maybeSmartAim(Vec2F(0.1f, 0.1f), raw, empty, false);
  EXPECT_NEAR(pass[0], raw[0], 1e-5f);
  EXPECT_NEAR(pass[1], raw[1], 1e-5f);
}

TEST_F(GamepadExtraTest, PreferSolidN3_UseHeldFirstOccupied) {
  GamepadExtra::setAimSmartPreferSolid(true);
  EXPECT_EQ(GamepadExtra::aimSmartMode(), GamepadExtra::AimSmartMode::PreferSolid);
  HashSet<Vec2I> occupied;
  occupied.add(Vec2I(2, 0));
  occupied.add(Vec2I(4, 0));
  auto aim = GamepadExtra::maybeSmartAim(Vec2F(0.1f, 0.1f), Vec2F(5.2f, 0.4f), occupied, true);
  EXPECT_NEAR(aim[0], 2.5f, 1e-5f);
  EXPECT_NEAR(aim[1], 0.5f, 1e-5f);
}

TEST_F(GamepadExtraTest, PreferSolidN4_NoUseHeldPassthrough) {
  GamepadExtra::setAimSmartPreferSolid(true);
  HashSet<Vec2I> occupied;
  occupied.add(Vec2I(2, 0));
  auto raw = Vec2F(4.2f, 0.4f);
  auto pass = GamepadExtra::maybeSmartAim(Vec2F(0.1f, 0.1f), raw, occupied, false);
  EXPECT_NEAR(pass[0], raw[0], 1e-5f);
  EXPECT_NEAR(pass[1], raw[1], 1e-5f);
}

TEST_F(GamepadExtraTest, PreferSolidN5_EmptyRayPassthrough) {
  GamepadExtra::setAimSmartPreferSolid(true);
  HashSet<Vec2I> empty;
  auto raw = Vec2F(4.2f, 0.4f);
  auto pass = GamepadExtra::maybeSmartAim(Vec2F(0.1f, 0.1f), raw, empty, true);
  EXPECT_NEAR(pass[0], raw[0], 1e-5f);
  EXPECT_NEAR(pass[1], raw[1], 1e-5f);
}

TEST_F(GamepadExtraTest, PreferSolidN6_BeyondMaxStepsPassthrough) {
  GamepadExtra::setAimSmartPreferSolid(true);
  // Occupied only past default maxSteps (12) along a long horizontal ray.
  HashSet<Vec2I> occupied;
  occupied.add(Vec2I(20, 0));
  auto raw = Vec2F(20.2f, 0.4f);
  auto pass = GamepadExtra::maybeSmartAim(Vec2F(0.1f, 0.1f), raw, occupied, true);
  EXPECT_NEAR(pass[0], raw[0], 1e-5f);
  EXPECT_NEAR(pass[1], raw[1], 1e-5f);
}

TEST_F(GamepadExtraTest, PreferSolidN7_FlipToPlaceSurface) {
  GamepadExtra::setAimSmartPreferSolid(true);
  GamepadExtra::setAimSmartAssist(true);
  EXPECT_EQ(GamepadExtra::aimSmartMode(), GamepadExtra::AimSmartMode::PreferSolid);
  GamepadExtra::setAimSmartPreferSolid(false);
  EXPECT_EQ(GamepadExtra::aimSmartMode(), GamepadExtra::AimSmartMode::PlaceSurface);
  HashSet<Vec2I> occupied;
  occupied.add(Vec2I(2, 0));
  auto aim = GamepadExtra::maybeSmartAim(Vec2F(0.1f, 0.1f), Vec2F(5.2f, 0.4f), occupied, true);
  EXPECT_NEAR(aim[0], 1.5f, 1e-5f);
  EXPECT_NEAR(aim[1], 0.5f, 1e-5f);
}

TEST_F(GamepadExtraTest, PreferSolidN8_AssistMigratesPlaceSurfaceOnly) {
  GamepadExtra::setAimSmartAssist(true);
  EXPECT_FALSE(GamepadExtra::aimSmartPreferSolid());
  EXPECT_EQ(GamepadExtra::aimSmartMode(), GamepadExtra::AimSmartMode::PlaceSurface);
  HashSet<Vec2I> occupied;
  occupied.add(Vec2I(2, 0));
  // useHeld must not activate PreferSolid when only Assist is set.
  auto aim = GamepadExtra::maybeSmartAim(Vec2F(0.1f, 0.1f), Vec2F(5.2f, 0.4f), occupied, true);
  EXPECT_NEAR(aim[0], 1.5f, 1e-5f);
  EXPECT_NEAR(aim[1], 0.5f, 1e-5f);
  auto firstOcc = GamepadExtra::firstOccupiedOnPath(
      GamepadExtra::tilesAlongAim(Vec2I(0, 0), Vec2I(5, 0), 12u), occupied);
  ASSERT_TRUE(firstOcc);
  EXPECT_EQ(*firstOcc, Vec2I(2, 0));
}

TEST_F(GamepadExtraTest, HotbarChordHeldAndSoloSuppress) {
  EXPECT_TRUE(GamepadExtra::hotbarChordHeld(true, true));
  EXPECT_FALSE(GamepadExtra::hotbarChordHeld(true, false));
  EXPECT_FALSE(GamepadExtra::hotbarChordHeld(false, true));
  EXPECT_EQ(GamepadExtra::hotbarChordExitGraceFrames(), 1u);
  EXPECT_TRUE(GamepadExtra::hotbarSoloSuppressed(true, 0, false, true, true));
  EXPECT_TRUE(GamepadExtra::hotbarSoloSuppressed(false, 1, true, false, false));
  EXPECT_TRUE(GamepadExtra::hotbarSoloSuppressed(false, 0, true, true, false)); // peer-held
  EXPECT_FALSE(GamepadExtra::hotbarSoloSuppressed(false, 0, false, true, false)); // normal solo
}

// World-smoke FAIL @92c1558f: chord must accept raw-OR-bind shoulder pairs (ViGEm).
TEST_F(GamepadExtraTest, HotbarChordRawOrBindPairs) {
  EXPECT_TRUE(GamepadExtra::hotbarChordHeld(true, true)); // raw∧raw / bind∧bind / mix
  EXPECT_FALSE(GamepadExtra::hotbarChordHeld(false, false));
}

// Resmoke FAIL @8378d53d: same-pump Down→Up leaves held=false; pulse must still activate chord.
TEST_F(GamepadExtraTest, HotbarChordPulseSurvivesReleasedHeld) {
  EXPECT_TRUE(GamepadExtra::hotbarChordActive(false, false, true));
  EXPECT_TRUE(GamepadExtra::hotbarChordActive(true, true, false));
  EXPECT_TRUE(GamepadExtra::hotbarChordActive(true, false, true));
  EXPECT_FALSE(GamepadExtra::hotbarChordActive(false, false, false));
  EXPECT_FALSE(GamepadExtra::hotbarChordActive(true, false, false));
}

// L1+R2: one cycle pulse while both held; ¬repeat until either released.
TEST_F(GamepadExtraTest, HotbarL1R2SinglePulseLatch) {
  EXPECT_TRUE(GamepadExtra::hotbarL1R2Held(true, true));
  EXPECT_FALSE(GamepadExtra::hotbarL1R2Held(true, false));
  EXPECT_FALSE(GamepadExtra::hotbarL1R2Held(false, true));
  EXPECT_TRUE(GamepadExtra::hotbarL1R2Pulse(true, false));
  EXPECT_FALSE(GamepadExtra::hotbarL1R2Pulse(true, true)); // already latched
  EXPECT_FALSE(GamepadExtra::hotbarL1R2Pulse(false, false));
}

// H-SWAP L1+R1: one swap on chord edge; lock until BOTH shoulders released
// (peer still held ¬re-arm even if chord rises again).
TEST_F(GamepadExtraTest, HotbarSwapSinglePulseUntilBothReleased) {
  EXPECT_TRUE(GamepadExtra::hotbarSwapPulse(true, false));
  EXPECT_FALSE(GamepadExtra::hotbarSwapPulse(true, true)); // mid-hold latched
  EXPECT_FALSE(GamepadExtra::hotbarSwapPulse(false, true));
  EXPECT_FALSE(GamepadExtra::hotbarSwapBothReleased(true, false)); // peer held
  EXPECT_FALSE(GamepadExtra::hotbarSwapBothReleased(false, true));
  EXPECT_TRUE(GamepadExtra::hotbarSwapBothReleased(false, false));
  // After both released, next chord edge fires again.
  EXPECT_TRUE(GamepadExtra::hotbarSwapPulse(true, false));
}

TEST_F(GamepadExtraTest, AimCursorHiddenLatch) {
  EXPECT_FALSE(GamepadExtra::aimCursorHidden());
  GamepadExtra::setAimCursorHidden(true);
  EXPECT_TRUE(GamepadExtra::aimCursorHidden());
  GamepadExtra::setAimCursorHidden(false);
  EXPECT_FALSE(GamepadExtra::aimCursorHidden());
  GamepadExtra::setAimCursorHidden(true);
  EXPECT_TRUE(GamepadExtra::aimCursorHidden());
  GamepadExtra::setMode(GamepadExtraMode::Off);
  EXPECT_FALSE(GamepadExtra::aimCursorHidden());
  GamepadExtra::setEnabled(true);
  GamepadExtra::setAimCursorHidden(true);
  GamepadExtra::clearConnectedDevices();
  EXPECT_FALSE(GamepadExtra::aimCursorHidden());
}

// OT-400+: DualSense trackpad press maps to LMB (PrimaryFire / UI click path).
TEST_F(GamepadExtraTest, TouchpadPressMapsToLeftMouse) {
  auto left = mouseButtonFromControllerTouchpad(ControllerButton::Touchpad);
  ASSERT_TRUE(left);
  EXPECT_EQ(*left, MouseButton::Left);
  EXPECT_FALSE(mouseButtonFromControllerTouchpad(ControllerButton::A));
  EXPECT_FALSE(mouseButtonFromControllerTouchpad(ControllerButton::B));
  EXPECT_FALSE(mouseButtonFromControllerTouchpad(ControllerButton::Invalid));
}

// OT-400: soft pointer only while hardwareCursor ON + recent activity; idle clears.
TEST_F(GamepadExtraTest, SoftPointerHardwareOnIdle) {
  EXPECT_FALSE(GamepadExtra::softPointerActive(true));
  EXPECT_FALSE(GamepadExtra::softPointerActive(false));
  GamepadExtra::noteSoftPointerActivity();
  EXPECT_TRUE(GamepadExtra::softPointerActive(true));
  EXPECT_FALSE(GamepadExtra::softPointerActive(false)); // ¬force hardware OFF path
  for (unsigned i = 0; i < GamepadExtra::SoftPointerIdleFrames; ++i)
    GamepadExtra::tickSoftPointer();
  EXPECT_FALSE(GamepadExtra::softPointerActive(true));
  GamepadExtra::noteSoftPointerActivity();
  EXPECT_TRUE(GamepadExtra::softPointerActive(true));
  GamepadExtra::clearSoftPointerActivity();
  EXPECT_FALSE(GamepadExtra::softPointerActive(true));
}

TEST_F(GamepadExtraTest, RightStickRoleCursorLatch) {
  GamepadExtra::setEnabled(true);
  GamepadExtra::setAimControlMode(GamepadExtra::AimControlMode::Bolinha);
  EXPECT_EQ(GamepadExtra::rightStickRole(), GamepadExtra::RightStickRole::AimCamera);
  EXPECT_FALSE(GamepadExtra::rightStickCursorActive());
  EXPECT_TRUE(GamepadExtra::stickBolinhaAimActive());

  GamepadExtra::toggleRightStickRole();
  EXPECT_EQ(GamepadExtra::rightStickRole(), GamepadExtra::RightStickRole::Cursor);
  EXPECT_TRUE(GamepadExtra::rightStickCursorActive());
  EXPECT_FALSE(GamepadExtra::stickBolinhaAimActive()); // Cursor supersedes bolinha
  EXPECT_TRUE(GamepadExtra::usesStickForUiCursor());
  EXPECT_GT(GamepadExtra::rightStickCursorSpeed(), 0.f);

  GamepadExtra::toggleRightStickRole();
  EXPECT_EQ(GamepadExtra::rightStickRole(), GamepadExtra::RightStickRole::AimCamera);
  EXPECT_TRUE(GamepadExtra::stickBolinhaAimActive());

  GamepadExtra::setRightStickRole(GamepadExtra::RightStickRole::Cursor);
  GamepadExtra::setEnabled(false);
  EXPECT_EQ(GamepadExtra::rightStickRole(), GamepadExtra::RightStickRole::AimCamera);
  EXPECT_FALSE(GamepadExtra::rightStickCursorActive());
}

// OT-332 tip A — G3/G4 unit gates E1–E10 (ACEITA-dry).
TEST_F(GamepadExtraTest, IdentityE1_ViGEmXbox360Name) {
  EXPECT_EQ(GamepadExtra::classifyFromName("Xbox 360 Controller"), GamepadConsoleFamily::Xbox);
  GamepadExtra::notifyDeviceAdded(42, 0, "Xbox 360 Controller");
  EXPECT_EQ(GamepadExtra::deviceFamily(42), GamepadConsoleFamily::Xbox);
}

TEST_F(GamepadExtraTest, IdentityE2_SdlXboxTypeWins) {
  EXPECT_EQ(GamepadExtra::classifyDevice(2 /*Xbox360*/, "DualSense"), GamepadConsoleFamily::Xbox);
  EXPECT_EQ(GamepadExtra::classifyFromSdlType(3 /*XboxOne*/), GamepadConsoleFamily::Xbox);
}

TEST_F(GamepadExtraTest, IdentityE3_EmptyNameGeneric) {
  EXPECT_EQ(GamepadExtra::classifyFromName(""), GamepadConsoleFamily::Generic);
  EXPECT_EQ(GamepadExtra::classifyDevice(0, ""), GamepadConsoleFamily::Generic);
}

TEST_F(GamepadExtraTest, IdentityE4_WeakNameGeneric) {
  EXPECT_EQ(GamepadExtra::classifyFromName("Controller"), GamepadConsoleFamily::Generic);
  EXPECT_EQ(GamepadExtra::classifyFromName("Gamepad"), GamepadConsoleFamily::Generic);
}

TEST_F(GamepadExtraTest, IdentityE5_XboxNameVariants) {
  EXPECT_EQ(GamepadExtra::classifyFromName("Xbox One"), GamepadConsoleFamily::Xbox);
  EXPECT_EQ(GamepadExtra::classifyFromName("Xbox Wireless Controller"), GamepadConsoleFamily::Xbox);
}

TEST_F(GamepadExtraTest, IdentityE6_XInputName) {
  EXPECT_EQ(GamepadExtra::classifyFromName("XInput Pad"), GamepadConsoleFamily::Xbox);
}

TEST_F(GamepadExtraTest, IdentityE7_360AloneNotXbox) {
  EXPECT_EQ(GamepadExtra::classifyFromName("Model 360"), GamepadConsoleFamily::Generic);
}

TEST_F(GamepadExtraTest, IdentityE8_PlayStationNames) {
  EXPECT_EQ(GamepadExtra::classifyFromName("DualSense Wireless Controller"), GamepadConsoleFamily::PlayStation);
  EXPECT_EQ(GamepadExtra::classifyFromName("DualShock 4"), GamepadConsoleFamily::PlayStation);
  EXPECT_EQ(GamepadExtra::classifyFromName("PlayStation Controller"), GamepadConsoleFamily::PlayStation);
  EXPECT_EQ(GamepadExtra::classifyFromSdlType(6 /*PS5*/), GamepadConsoleFamily::PlayStation);
}

TEST_F(GamepadExtraTest, IdentityE9_ReplugClearsThenXbox) {
  ControllerId id = 7;
  GamepadExtra::notifyDeviceAdded(id, 0, "Xbox 360 Controller");
  EXPECT_EQ(GamepadExtra::deviceFamily(id), GamepadConsoleFamily::Xbox);
  GamepadExtra::notifyDeviceRemoved(id);
  EXPECT_EQ(GamepadExtra::deviceFamily(id), GamepadConsoleFamily::Unknown);
  GamepadExtra::notifyDeviceAdded(id, 0, "Xbox 360 Controller");
  EXPECT_EQ(GamepadExtra::deviceFamily(id), GamepadConsoleFamily::Xbox);
}

TEST_F(GamepadExtraTest, IdentityE10_RemoveClearsPrimaryFamily) {
  GamepadExtra::setMode(GamepadExtraMode::HybridDeck);
  ControllerId id = 9;
  GamepadExtra::notifyDeviceAdded(id, 0, "Xbox 360 Controller");
  EXPECT_TRUE(GamepadExtra::acceptAxisFrom(id, 0.9f));
  ASSERT_TRUE(GamepadExtra::primaryDevice());
  EXPECT_EQ(GamepadExtra::primaryDeviceFamily(), GamepadConsoleFamily::Xbox);
  GamepadExtra::notifyDeviceRemoved(id);
  EXPECT_EQ(GamepadExtra::deviceFamily(id), GamepadConsoleFamily::Unknown);
  EXPECT_EQ(GamepadExtra::primaryDeviceFamily(), GamepadConsoleFamily::Unknown);
}

TEST_F(GamepadExtraTest, IdentityPlayerFacingUnknownToGeneric) {
  EXPECT_EQ(GamepadExtra::playerFacingFamily(GamepadConsoleFamily::Unknown), GamepadConsoleFamily::Generic);
  EXPECT_EQ(GamepadExtra::playerFacingFamily(GamepadConsoleFamily::Xbox), GamepadConsoleFamily::Xbox);
  EXPECT_STREQ(GamepadExtra::familyLabel(GamepadConsoleFamily::PlayStation), "PlayStation");
  EXPECT_STREQ(GamepadExtra::familyLabel(GamepadConsoleFamily::Generic), "Generic");
}

TEST_F(GamepadExtraTest, Ot522SteamDeckNameAndSteamInputResidual) {
  EXPECT_TRUE(GamepadExtra::looksLikeSteamDeckName("Steam Deck Controller"));
  EXPECT_TRUE(GamepadExtra::looksLikeSteamDeckName("Steam Virtual Gamepad"));
  EXPECT_FALSE(GamepadExtra::looksLikeSteamDeckName("Xbox 360 Controller"));
  EXPECT_FALSE(GamepadExtra::steamInputApiActive());

  ControllerId id = 42;
  GamepadExtra::notifyDeviceAdded(id, /*Standard*/ 1, "Steam Virtual Gamepad");
  EXPECT_EQ(GamepadExtra::deviceFamily(id), GamepadConsoleFamily::Generic);
  EXPECT_EQ(GamepadExtra::deviceName(id), "Steam Virtual Gamepad");
  EXPECT_TRUE(GamepadExtra::acceptAxisFrom(id, 0.5f));
  EXPECT_TRUE(GamepadExtra::primaryLooksLikeSteamDeck());
  EXPECT_EQ(GamepadExtra::primaryDeviceName(), "Steam Virtual Gamepad");
}

TEST_F(GamepadExtraTest, Ot383AimControlModeDefaultBolinha) {
  // OT-383: default Bolinha preserves OT-351 Hybrid stick path.
  EXPECT_EQ(GamepadExtra::aimControlMode(), GamepadExtra::AimControlMode::Bolinha);
  EXPECT_STREQ(GamepadExtra::aimControlModeLabel(GamepadExtra::AimControlMode::Mouse), "Mouse");
  EXPECT_STREQ(GamepadExtra::aimControlModeLabel(GamepadExtra::AimControlMode::Bolinha), "Bolinha");
  EXPECT_FALSE(GamepadExtra::stickBolinhaAimActive());
  GamepadExtra::setEnabled(true);
  EXPECT_TRUE(GamepadExtra::stickBolinhaAimActive());
  EXPECT_TRUE(GamepadExtra::usesStickForUiCursor());
}

TEST_F(GamepadExtraTest, Ot383MouseGatesStickBolinha) {
  GamepadExtra::setEnabled(true);
  GamepadExtra::setAimControlMode(GamepadExtra::AimControlMode::Mouse);
  EXPECT_EQ(GamepadExtra::aimControlMode(), GamepadExtra::AimControlMode::Mouse);
  EXPECT_TRUE(GamepadExtra::usesStickAim()); // Hybrid capability still on
  EXPECT_FALSE(GamepadExtra::stickBolinhaAimActive());
  EXPECT_FALSE(GamepadExtra::usesStickForUiCursor());
  GamepadExtra::toggleAimControlMode();
  EXPECT_EQ(GamepadExtra::aimControlMode(), GamepadExtra::AimControlMode::Bolinha);
  EXPECT_TRUE(GamepadExtra::stickBolinhaAimActive());
  GamepadExtra::toggleAimControlMode();
  EXPECT_EQ(GamepadExtra::aimControlMode(), GamepadExtra::AimControlMode::Mouse);
}
