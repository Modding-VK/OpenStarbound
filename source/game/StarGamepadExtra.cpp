#include "StarGamepadExtra.hpp"

#include "StarConfiguration.hpp"
#include "StarMathCommon.hpp"
#include "StarRoot.hpp"

namespace Star {

namespace {
bool s_enabled = false;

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

Maybe<Vec2F> GamepadExtra::aimOffset(Vec2F rightStick, float deadzoneRadius, float range) {
  Vec2F filtered = applyDeadzone(rightStick, deadzoneRadius);
  if (filtered == Vec2F())
    return {};
  // Invert Y: SDL gamepad axis Y+ is down; Starbound world Y+ is up.
  return Vec2F(filtered[0], -filtered[1]) * range;
}

}
