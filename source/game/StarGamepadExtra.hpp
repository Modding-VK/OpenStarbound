#pragma once

#include "StarMaybe.hpp"
#include "StarVector.hpp"

namespace Star {

// Extra 5 — original joystick/gamepad play controls (Sector Runtime).
// Builds on the OSB baseline already in-tree (SDL gamepad events + left-stick
// move via `controllerInput`). Does NOT import third-party fork code.
//
// Flag OFF by default. OFF = no Extra aim/button/trigger handling beyond the
// baseline left-stick path gated by the same flag.
class GamepadExtra {
public:
  static bool enabled();
  static void setEnabled(bool enabled);

  // Tunables (config keys, with defaults). Safe to call when OFF.
  static float deadzone();          // controllerDeadzone, default 0.20
  static float aimRange();          // controllerAimRange, default 8.0 world u
  static float verticalThreshold(); // controllerVerticalMoveThreshold, default 0.55
  static float triggerThreshold();  // controllerTriggerThreshold, default 0.50

  // Radial deadzone: zero inside radius; rescale remainder to 0..1 outside.
  static Vec2F applyDeadzone(Vec2F stick, float deadzoneRadius);

  // Right-stick → world-space aim offset. SDL Y+ is down; world Y+ is up, so Y
  // is negated. Returns nullopt when stick is inside the deadzone.
  static Maybe<Vec2F> aimOffset(Vec2F rightStick, float deadzoneRadius, float range);
};

}
