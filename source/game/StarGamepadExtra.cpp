#include "StarGamepadExtra.hpp"

#include "StarConfiguration.hpp"
#include "StarRoot.hpp"

namespace Star {

bool GamepadExtra::enabled() {
  return Root::singleton().configuration()->get("controllerInput").optBool().value(false);
}

void GamepadExtra::setEnabled(bool enabled) {
  Root::singleton().configuration()->set("controllerInput", enabled);
}

}
