#pragma once

#include "StarPane.hpp"

#include <functional>

namespace Star {

STAR_CLASS(ButtonWidget);
STAR_CLASS(LabelWidget);
STAR_CLASS(TextBoxWidget);
STAR_CLASS(ExtrasMenu);

// Extra 7 — Options → Extras. First-party toggles + Reset defaults allowlist.
// Extra 8 — Sync Cloud toggle + folder path + Browse… (sidecar; OAuth providers park).
// Diagnostics (ExplorationProfilingMenu) opens via callback from OptionsMenu.
class ExtrasMenu : public Pane {
public:
  explicit ExtrasMenu(std::function<void()> openDiagnostics = {});
  ~ExtrasMenu() override;

  void show() override;
  void update(float dt) override;

private:
  void syncGuiFromConf();
  void updateSyncCloudControlsEnabled();
  void applyLogoOverwrite(bool enabled);
  void applyControllerInput(bool enabled);
  void applyChatCommandAutocomplete(bool enabled);
  void applySaveIndicator(bool enabled);
  void applySyncCloud(bool enabled);
  void browseSyncCloudPath();
  void applySyncCloudSidecar();
  void beginResetConfirm();
  void cancelResetConfirm();
  void confirmResetExtras();
  void setResetConfirmVisible(bool visible);

  std::function<void()> m_openDiagnostics;

  ButtonWidgetPtr m_logoOverwriteButton;
  ButtonWidgetPtr m_controllerInputButton;
  ButtonWidgetPtr m_chatCommandAutocompleteButton;
  ButtonWidgetPtr m_saveIndicatorButton;
  ButtonWidgetPtr m_syncCloudButton;
  TextBoxWidgetPtr m_syncCloudPathBox;
  ButtonWidgetPtr m_browseSyncCloudButton;
  ButtonWidgetPtr m_applySyncCloudButton;
  LabelWidgetPtr m_syncCloudStatusLabel;
  ButtonWidgetPtr m_showDiagnosticsButton;
  ButtonWidgetPtr m_resetExtrasButton;
  ButtonWidgetPtr m_confirmResetButton;
  ButtonWidgetPtr m_cancelResetButton;
  LabelWidgetPtr m_resetConfirmLabel;

  bool m_browseDialogOpen = false;
  // Guards async SDL folder-dialog callback if this pane is destroyed mid-pick.
  shared_ptr<bool> m_browseAlive = make_shared<bool>(true);
};

}
