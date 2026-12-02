#pragma once

#include "StarPane.hpp"

namespace Star {

STAR_CLASS(ButtonWidget);
STAR_CLASS(LabelWidget);
STAR_CLASS(ExtrasMenu);

// Extra 7 — Options → Extras. First-party toggles + Reset defaults allowlist.
// Does not edit Extra 6 title.config.patch.lua; only get/set config keys.
class ExtrasMenu : public Pane {
public:
  ExtrasMenu();

  void show() override;

private:
  void syncGuiFromConf();
  void applyLogoOverwrite(bool enabled);
  void applyControllerInput(bool enabled);
  void beginResetConfirm();
  void cancelResetConfirm();
  void confirmResetExtras();
  void setResetConfirmVisible(bool visible);

  ButtonWidgetPtr m_logoOverwriteButton;
  ButtonWidgetPtr m_controllerInputButton;
  ButtonWidgetPtr m_resetExtrasButton;
  ButtonWidgetPtr m_confirmResetButton;
  ButtonWidgetPtr m_cancelResetButton;
  LabelWidgetPtr m_resetConfirmLabel;
};

}
