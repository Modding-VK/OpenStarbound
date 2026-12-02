#pragma once

#include "StarInputEvent.hpp"
#include "StarSet.hpp"
#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarVector.hpp"

namespace Star {

// Extra 5 — original joystick/gamepad play controls (Sector Runtime).
// Builds on the OSB baseline already in-tree (SDL gamepad events + left-stick
// move via `controllerInput`). Does NOT import third-party fork code.
//
// Preference flag OFF by default. Play + HUD adaptations require both the
// preference ON and at least one SDL gamepad currently connected; without a
// device the HUD stays normal (keyboard/mouse).
class GamepadExtra {
public:
  static bool enabled();
  static void setEnabled(bool enabled);

  // Real device presence (SDL GAMEPAD_ADDED / REMOVED).
  static bool deviceConnected();
  static size_t connectedDeviceCount();
  static void notifyDeviceAdded(ControllerId id);
  static void notifyDeviceRemoved(ControllerId id);
  static void clearConnectedDevices();

  // Preference ON and ≥1 gamepad connected. Gate for play + HUD changes.
  static bool active();

  // Tunables (config keys, with defaults). Safe to call when OFF.
  static float deadzone();          // controllerDeadzone, default 0.20
  static float aimRange();          // controllerAimRange, default 8.0 world u
  static float verticalThreshold(); // controllerVerticalMoveThreshold, default 0.55
  static float triggerThreshold();  // controllerTriggerThreshold, default 0.50

  // Radial deadzone: zero inside radius; rescale remainder to 0..1 outside.
  static Vec2F applyDeadzone(Vec2F stick, float deadzoneRadius);

  // Right-stick direction after deadzone (Control / CameraShift pan vector).
  // Callers must gate with R3/`cameraClick` held — tilt alone must not pan.
  // SDL Y+ is down; world/camera Y+ is up, so Y is negated. nullopt inside
  // deadzone.
  static Maybe<Vec2F> cameraPanDirection(Vec2F rightStick, float deadzoneRadius);

  // Aim offset = cameraPanDirection * range. Used when R3 is NOT held.
  static Maybe<Vec2F> aimOffset(Vec2F rightStick, float deadzoneRadius, float range);

  // Menu focus: pick nearest neighbor in `direction` (unit-ish vector) among
  // screen-space button centers. Returns nullopt if none is forward of current.
  static Maybe<size_t> pickNeighborButton(List<Vec2F> const& centers, size_t current, Vec2F direction);
};

}
