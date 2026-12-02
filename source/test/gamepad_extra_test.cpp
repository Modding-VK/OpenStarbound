#include "gtest/gtest.h"

#include "StarGamepadExtra.hpp"

using namespace Star;

class GamepadExtraTest : public ::testing::Test {
protected:
  void SetUp() override {
    GamepadExtra::setEnabled(false);
    GamepadExtra::clearConnectedDevices();
  }

  void TearDown() override {
    GamepadExtra::setEnabled(false);
    GamepadExtra::clearConnectedDevices();
  }
};

TEST_F(GamepadExtraTest, DefaultOff) {
  EXPECT_FALSE(GamepadExtra::enabled());
  EXPECT_FALSE(GamepadExtra::deviceConnected());
  EXPECT_FALSE(GamepadExtra::active());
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

TEST_F(GamepadExtraTest, ActiveRequiresPreferenceAndDevice) {
  GamepadExtra::setEnabled(true);
  GamepadExtra::notifyDeviceAdded(7);
  EXPECT_TRUE(GamepadExtra::active());
  EXPECT_EQ(GamepadExtra::connectedDeviceCount(), 1u);

  GamepadExtra::notifyDeviceRemoved(7);
  EXPECT_FALSE(GamepadExtra::deviceConnected());
  EXPECT_FALSE(GamepadExtra::active());
}

TEST_F(GamepadExtraTest, DeadzoneZerosInside) {
  auto out = GamepadExtra::applyDeadzone(Vec2F(0.1f, 0.0f), 0.2f);
  EXPECT_EQ(out, Vec2F());
}

TEST_F(GamepadExtraTest, DeadzoneRescalesOutside) {
  auto out = GamepadExtra::applyDeadzone(Vec2F(1.0f, 0.0f), 0.2f);
  EXPECT_NEAR(out[0], 1.0f, 1e-4f);
  EXPECT_NEAR(out[1], 0.0f, 1e-4f);

  out = GamepadExtra::applyDeadzone(Vec2F(0.6f, 0.0f), 0.2f);
  // (0.6 - 0.2) / 0.8 = 0.5
  EXPECT_NEAR(out[0], 0.5f, 1e-4f);
}

TEST_F(GamepadExtraTest, AimOffsetInvertsYAndNullInsideDeadzone) {
  EXPECT_FALSE(GamepadExtra::aimOffset(Vec2F(0.05f, 0.05f), 0.2f, 8.0f));

  auto aim = GamepadExtra::aimOffset(Vec2F(1.0f, 1.0f), 0.0f, 8.0f);
  ASSERT_TRUE(aim);
  EXPECT_NEAR((*aim)[0], 8.0f, 1e-4f);
  EXPECT_NEAR((*aim)[1], -8.0f, 1e-4f);
}

TEST_F(GamepadExtraTest, CameraPanDirectionInvertsY) {
  EXPECT_FALSE(GamepadExtra::cameraPanDirection(Vec2F(0.05f, 0.0f), 0.2f));

  auto pan = GamepadExtra::cameraPanDirection(Vec2F(1.0f, 1.0f), 0.0f);
  ASSERT_TRUE(pan);
  EXPECT_NEAR((*pan)[0], 1.0f, 1e-4f);
  EXPECT_NEAR((*pan)[1], -1.0f, 1e-4f);
}

TEST_F(GamepadExtraTest, PickNeighborButtonPrefersForward) {
  List<Vec2F> centers = {
      Vec2F(0, 0),
      Vec2F(10, 0),
      Vec2F(0, 10),
      Vec2F(-10, 0)
  };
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
