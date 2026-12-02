#include "StarGamepadExtra.hpp"

#include "StarConfiguration.hpp"
#include "StarMathCommon.hpp"
#include "StarRoot.hpp"

namespace Star {

namespace {
bool s_enabled = false;
HashSet<ControllerId> s_connected;

float configFloat(char const* key, float fallback) {
  if (auto root = Root::singletonPtr()) {
    if (auto configuration = root->configuration()) {
      if (auto v = configuration->get(key))
        return v.toFloat();
    }
  }
  return fallback;
}
}

bool GamepadExtra::enabled() {
  return s_enabled;
}

void GamepadExtra::setEnabled(bool enabled) {
  s_enabled = enabled;
  if (auto root = Root::singletonPtr()) {
    if (auto configuration = root->configuration())
      configuration->set("controllerInput", enabled);
  }
}

bool GamepadExtra::deviceConnected() {
  return !s_connected.empty();
}

size_t GamepadExtra::connectedDeviceCount() {
  return s_connected.size();
}

void GamepadExtra::notifyDeviceAdded(ControllerId id) {
  s_connected.add(id);
}

void GamepadExtra::notifyDeviceRemoved(ControllerId id) {
  s_connected.remove(id);
}

void GamepadExtra::clearConnectedDevices() {
  s_connected.clear();
}

bool GamepadExtra::active() {
  return s_enabled && !s_connected.empty();
}

float GamepadExtra::deadzone() {
  return clamp(configFloat("controllerDeadzone", 0.20f), 0.0f, 0.95f);
}

float GamepadExtra::aimRange() {
  return max(0.5f, configFloat("controllerAimRange", 8.0f));
}

float GamepadExtra::verticalThreshold() {
  return clamp(configFloat("controllerVerticalMoveThreshold", 0.55f), 0.05f, 1.0f);
}

float GamepadExtra::triggerThreshold() {
  return clamp(configFloat("controllerTriggerThreshold", 0.50f), 0.05f, 1.0f);
}

Vec2F GamepadExtra::applyDeadzone(Vec2F stick, float deadzoneRadius) {
  float mag = stick.magnitude();
  if (mag <= deadzoneRadius || mag <= 0.0f)
    return Vec2F();
  float scale = (mag - deadzoneRadius) / (1.0f - deadzoneRadius);
  return stick * (scale / mag);
}

Maybe<Vec2F> GamepadExtra::cameraPanDirection(Vec2F rightStick, float deadzoneRadius) {
  Vec2F filtered = applyDeadzone(rightStick, deadzoneRadius);
  if (filtered == Vec2F())
    return {};
  // Invert Y: SDL gamepad axis Y+ is down; camera/world Y+ is up.
  return Vec2F(filtered[0], -filtered[1]);
}

Maybe<Vec2F> GamepadExtra::aimOffset(Vec2F rightStick, float deadzoneRadius, float range) {
  if (auto dir = cameraPanDirection(rightStick, deadzoneRadius))
    return *dir * range;
  return {};
}

Maybe<size_t> GamepadExtra::pickNeighborButton(List<Vec2F> const& centers, size_t current, Vec2F direction) {
  if (centers.empty() || current >= centers.size())
    return {};
  float dirMag = direction.magnitude();
  if (dirMag <= 0.0f)
    return {};
  Vec2F dir = direction / dirMag;

  Maybe<size_t> best;
  float bestScore = 0.0f;
  Vec2F from = centers[current];
  for (size_t i = 0; i < centers.size(); ++i) {
    if (i == current)
      continue;
    Vec2F delta = centers[i] - from;
    float dist = delta.magnitude();
    if (dist <= 0.5f)
      continue;
    // Vector*Vector is the dot product in this codebase (no .dot()).
    float forward = delta.normalized() * dir;
    // Must be mostly in the requested direction.
    if (forward < 0.35f)
      continue;
    // Prefer closer buttons that align with the direction.
    float score = forward / (dist + 1.0f);
    if (!best || score > bestScore) {
      best = i;
      bestScore = score;
    }
  }
  return best;
}

}
