#pragma once

#include "StarInputEvent.hpp"
#include "StarSet.hpp"
#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarVector.hpp"

namespace Star {

// Extra 5 G-T0 — Hybrid-Deck shell (Sector Runtime, first-party).
// Builds on OSB baseline SDL gamepad + Extra 5 #148. Does NOT import fork code.
//
// Modes: Off (default) | HybridDeck (ORDER Focus Q1 = B+B1).
// HybridDeck: R stick tilt = world aim; trackpad/mouse = UI cursor; camera pan
// only while R3 (cameraClick) held. Primary device lock for Deck dual-pad.
enum class GamepadExtraMode : uint8_t {
  Off = 0,
  HybridDeck = 1
};

class GamepadExtra {
public:
  static GamepadExtraMode mode();
  static void setMode(GamepadExtraMode mode);

  // Preference: Off ↔ HybridDeck. Keeps /gamepad + controllerInput compatibility.
  static bool enabled();
  static void setEnabled(bool enabled);

  static bool deviceConnected();
  static size_t connectedDeviceCount();
  static void notifyDeviceAdded(ControllerId id);
  static void notifyDeviceRemoved(ControllerId id);
  static void clearConnectedDevices();

  // mode≠Off and ≥1 pad connected.
  static bool active();

  // HybridDeck (and future stick-aim modes): R stick drives aim, not UI cursor.
  static bool usesStickAim();
  // Always false in G-T0 (no virtual cursor). Trackpad/mouse own the UI pointer.
  static bool usesStickForUiCursor();

  // Primary device lock (Steam Deck Neptune + Steam Virtual Gamepad).
  static Maybe<ControllerId> primaryDevice();
  // Significant axis activity from `id`: acquire/refresh primary; return whether
  // this device may update stick/trigger state.
  static bool acceptAxisFrom(ControllerId id, float axisMagnitude);
  // Advance idle counter once per frame; release primary after idle timeout.
  static void tickPrimaryIdle();
  static unsigned primaryIdleFrames(); // controllerPrimaryIdleFrames, default 120

  static float deadzone();          // controllerDeadzone, default 0.20
  static float aimRange();          // controllerAimRange, default 8.0 world u
  static float verticalThreshold(); // controllerVerticalMoveThreshold, default 0.55
  static float triggerThreshold();  // controllerTriggerThreshold, default 0.50
  static float primaryAcquireThreshold(); // significant axis to lock primary

  static Vec2F applyDeadzone(Vec2F stick, float deadzoneRadius);

  // Camera pan direction (Y inverted). Callers gate with R3 held (B1).
  static Maybe<Vec2F> cameraPanDirection(Vec2F rightStick, float deadzoneRadius);

  // Aim offset = direction * range. HybridDeck B1: apply on tilt even if R3 held.
  static Maybe<Vec2F> aimOffset(Vec2F rightStick, float deadzoneRadius, float range);

  static Maybe<size_t> pickNeighborButton(List<Vec2F> const& centers, size_t current, Vec2F direction);
};

}
