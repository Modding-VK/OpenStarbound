#include "StarExtrasMenu.hpp"

#include "StarAssets.hpp"
#include "StarButtonWidget.hpp"
#include "StarConfiguration.hpp"
#include "StarGamepadExtra.hpp"
#include "StarGuiReader.hpp"
#include "StarLabelWidget.hpp"
#include "StarRoot.hpp"

namespace Star {

ExtrasMenu::ExtrasMenu() {
  GuiReader reader;
  reader.registerCallback("back", [=](Widget*) { dismiss(); });
  reader.registerCallback("logoOverwrite", [=](Widget*) {
    if (m_logoOverwriteButton)
      applyLogoOverwrite(m_logoOverwriteButton->isChecked());
  });
  reader.registerCallback("controllerInput", [=](Widget*) {
    if (m_controllerInputButton)
      applyControllerInput(m_controllerInputButton->isChecked());
  });
  reader.registerCallback("resetExtras", [=](Widget*) { beginResetConfirm(); });
  reader.registerCallback("confirmReset", [=](Widget*) { confirmResetExtras(); });
  reader.registerCallback("cancelReset", [=](Widget*) { cancelResetConfirm(); });

  auto config = Root::singleton().assets()->json("/interface/opensb/extras/extras.config");
  reader.construct(config.get("paneLayout"), this);

  m_logoOverwriteButton = fetchChild<ButtonWidget>("logoOverwriteCheckbox");
  m_controllerInputButton = fetchChild<ButtonWidget>("controllerInputCheckbox");
  m_resetExtrasButton = fetchChild<ButtonWidget>("resetExtras");
  m_confirmResetButton = fetchChild<ButtonWidget>("confirmReset");
  m_cancelResetButton = fetchChild<ButtonWidget>("cancelReset");
  m_resetConfirmLabel = fetchChild<LabelWidget>("resetConfirmLabel");

  setResetConfirmVisible(false);
}

void ExtrasMenu::show() {
  Pane::show();
  setResetConfirmVisible(false);
  syncGuiFromConf();
}

void ExtrasMenu::syncGuiFromConf() {
  auto configuration = Root::singleton().configuration();
  bool logoOverwrite = configuration->get("opensbOverwriteTitleLogo").optBool().value(true);
  bool controllerInput = configuration->get("controllerInput").optBool().value(false);

  if (m_logoOverwriteButton)
    m_logoOverwriteButton->setChecked(logoOverwrite);
  if (m_controllerInputButton)
    m_controllerInputButton->setChecked(controllerInput);
}

void ExtrasMenu::applyLogoOverwrite(bool enabled) {
  Root::singleton().configuration()->set("opensbOverwriteTitleLogo", enabled);
}

void ExtrasMenu::applyControllerInput(bool enabled) {
  // Keep Extra 5 runtime mode + persisted controllerInput flag aligned.
  GamepadExtra::setEnabled(enabled);
}

void ExtrasMenu::setResetConfirmVisible(bool visible) {
  if (m_resetConfirmLabel)
    m_resetConfirmLabel->setVisibility(visible);
  if (m_confirmResetButton)
    m_confirmResetButton->setVisibility(visible);
  if (m_cancelResetButton)
    m_cancelResetButton->setVisibility(visible);
  if (m_resetExtrasButton)
    m_resetExtrasButton->setVisibility(!visible);
}

void ExtrasMenu::beginResetConfirm() {
  setResetConfirmVisible(true);
}

void ExtrasMenu::cancelResetConfirm() {
  setResetConfirmVisible(false);
}

void ExtrasMenu::confirmResetExtras() {
  // Allowlist Extra 7 Reset — distinct from Keybindings setDefault / Programs.
  applyLogoOverwrite(true);
  applyControllerInput(false);
  syncGuiFromConf();
  setResetConfirmVisible(false);
}

}
