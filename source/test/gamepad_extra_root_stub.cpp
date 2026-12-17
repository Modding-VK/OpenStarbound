#include "StarRoot.hpp"

namespace Star {

// NoAssets stub for gamepad_extra_tests: GamepadExtra optionally reads/writes
// Root configuration. Tests never install a Root singleton, so these symbols
// only need to link; runtime paths take the null / empty branches.

Root* Root::singletonPtr() {
  return nullptr;
}

ConfigurationPtr Root::configuration() {
  return {};
}

}
