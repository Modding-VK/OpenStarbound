#include "StarExtrasMenu.hpp"

#include "StarAssets.hpp"
#include "StarButtonWidget.hpp"
#include "StarCloudStorageConfig.hpp"
#include "StarColor.hpp"
#include "StarConfiguration.hpp"
#include "StarFile.hpp"
#include "StarGamepadExtra.hpp"
#include "StarGuiContext.hpp"
#include "StarGuiReader.hpp"
#include "StarLabelWidget.hpp"
#include "StarRoot.hpp"
#include "StarTextBoxWidget.hpp"

namespace Star {

ExtrasMenu::~ExtrasMenu() {
  if (m_browseAlive)
    *m_browseAlive = false;
}

ExtrasMenu::ExtrasMenu(std::function<void()> openDiagnostics)
  : m_openDiagnostics(std::move(openDiagnostics)) {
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
  reader.registerCallback("chatCommandAutocomplete", [=](Widget*) {
    if (m_chatCommandAutocompleteButton)
      applyChatCommandAutocomplete(m_chatCommandAutocompleteButton->isChecked());
  });
  reader.registerCallback("saveIndicator", [=](Widget*) {
    if (m_saveIndicatorButton)
      applySaveIndicator(m_saveIndicatorButton->isChecked());
  });
  reader.registerCallback("syncCloud", [=](Widget*) {
    if (m_syncCloudButton)
      applySyncCloud(m_syncCloudButton->isChecked());
  });
  reader.registerCallback("syncCloudPathEnter", [=](Widget*) {});
  reader.registerCallback("browseSyncCloudPath", [=](Widget*) { browseSyncCloudPath(); });
  reader.registerCallback("applySyncCloud", [=](Widget*) { applySyncCloudSidecar(); });
  reader.registerCallback("showDiagnostics", [=](Widget*) {
    if (m_openDiagnostics)
      m_openDiagnostics();
  });
  reader.registerCallback("resetExtras", [=](Widget*) { beginResetConfirm(); });
  reader.registerCallback("confirmReset", [=](Widget*) { confirmResetExtras(); });
  reader.registerCallback("cancelReset", [=](Widget*) { cancelResetConfirm(); });

  auto config = Root::singleton().assets()->json("/interface/opensb/extras/extras.config");
  reader.construct(config.get("paneLayout"), this);

  m_logoOverwriteButton = fetchChild<ButtonWidget>("logoOverwriteCheckbox");
  m_controllerInputButton = fetchChild<ButtonWidget>("controllerInputCheckbox");
  m_chatCommandAutocompleteButton = fetchChild<ButtonWidget>("chatCommandAutocompleteCheckbox");
  m_saveIndicatorButton = fetchChild<ButtonWidget>("saveIndicatorCheckbox");
  m_syncCloudButton = fetchChild<ButtonWidget>("syncCloudCheckbox");
  m_syncCloudPathBox = fetchChild<TextBoxWidget>("syncCloudPath");
  m_browseSyncCloudButton = fetchChild<ButtonWidget>("browseSyncCloudPath");
  m_applySyncCloudButton = fetchChild<ButtonWidget>("applySyncCloud");
  m_syncCloudStatusLabel = fetchChild<LabelWidget>("syncCloudStatus");
  m_showDiagnosticsButton = fetchChild<ButtonWidget>("showDiagnostics");
  m_resetExtrasButton = fetchChild<ButtonWidget>("resetExtras");
  m_confirmResetButton = fetchChild<ButtonWidget>("confirmReset");
  m_cancelResetButton = fetchChild<ButtonWidget>("cancelReset");
  m_resetConfirmLabel = fetchChild<LabelWidget>("resetConfirmLabel");

  setResetConfirmVisible(false);
  updateSyncCloudControlsEnabled();
}

void ExtrasMenu::show() {
  Pane::show();
  setResetConfirmVisible(false);
  syncGuiFromConf();
}

void ExtrasMenu::update(float dt) {
  Pane::update(dt);
  updateSyncCloudControlsEnabled();
}

void ExtrasMenu::syncGuiFromConf() {
  auto configuration = Root::singleton().configuration();
  bool logoOverwrite = configuration->get("opensbOverwriteTitleLogo").optBool().value(true);
  bool controllerInput = configuration->get("controllerInput").optBool().value(false);
  bool chatAc = configuration->get("opensbChatCommandAutocomplete").optBool().value(true);
  bool saveIndicator = configuration->get("opensbShowSaveIndicator").optBool().value(true);
  bool syncCloud = configuration->get("opensbSyncCloud").optBool().value(false);

  if (m_logoOverwriteButton)
    m_logoOverwriteButton->setChecked(logoOverwrite);
  if (m_controllerInputButton)
    m_controllerInputButton->setChecked(controllerInput);
  if (m_chatCommandAutocompleteButton)
    m_chatCommandAutocompleteButton->setChecked(chatAc);
  if (m_saveIndicatorButton)
    m_saveIndicatorButton->setChecked(saveIndicator);
  if (m_syncCloudButton)
    m_syncCloudButton->setChecked(syncCloud);

  if (m_syncCloudPathBox) {
    if (auto cloud = CloudStorageConfig::tryLoad(File::fullPath(".")))
      m_syncCloudPathBox->setText(cloud->path, false, false);
    else
      m_syncCloudPathBox->setText(configuration->get("opensbSyncCloudPath").optString().value(""), false, false);
  }

  if (m_syncCloudStatusLabel)
    m_syncCloudStatusLabel->setText("");

  updateSyncCloudControlsEnabled();
}

void ExtrasMenu::updateSyncCloudControlsEnabled() {
  bool on = m_syncCloudButton && m_syncCloudButton->isChecked();
  if (m_browseSyncCloudButton)
    m_browseSyncCloudButton->setEnabled(on && !m_browseDialogOpen);
  if (m_syncCloudPathBox) {
    m_syncCloudPathBox->setMouseTransparent(!on);
    m_syncCloudPathBox->setColor(on ? Color::White : Color::DarkGray);
  }
}

void ExtrasMenu::applyLogoOverwrite(bool enabled) {
  Root::singleton().configuration()->set("opensbOverwriteTitleLogo", enabled);
}

void ExtrasMenu::applyControllerInput(bool enabled) {
  // Keep Extra 5 runtime mode + persisted controllerInput flag aligned.
  GamepadExtra::setEnabled(enabled);
}

void ExtrasMenu::applyChatCommandAutocomplete(bool enabled) {
  Root::singleton().configuration()->set("opensbChatCommandAutocomplete", enabled);
}

void ExtrasMenu::applySaveIndicator(bool enabled) {
  Root::singleton().configuration()->set("opensbShowSaveIndicator", enabled);
}

void ExtrasMenu::applySyncCloud(bool enabled) {
  Root::singleton().configuration()->set("opensbSyncCloud", enabled);
  updateSyncCloudControlsEnabled();
}

void ExtrasMenu::browseSyncCloudPath() {
  if (m_browseDialogOpen)
    return;
  if (!m_syncCloudButton || !m_syncCloudButton->isChecked())
    return;

  auto appController = GuiContext::singleton().applicationController();
  if (!appController)
    return;

  Maybe<String> defaultLocation;
  if (m_syncCloudPathBox) {
    String current = m_syncCloudPathBox->getText().trim();
    if (!current.empty())
      defaultLocation = current;
  }

  m_browseDialogOpen = true;
  updateSyncCloudControlsEnabled();
  if (m_syncCloudStatusLabel)
    m_syncCloudStatusLabel->setText("Choose a folder…");

  auto alive = m_browseAlive;
  bool started = appController->showOpenFolderDialog(defaultLocation,
      [this, alive](Maybe<String> path, bool cancelled, Maybe<String> error) {
        if (!alive || !*alive)
          return;
        m_browseDialogOpen = false;
        updateSyncCloudControlsEnabled();
        if (cancelled) {
          // UX-FP-2 — Cancel leaves path/status staging unchanged beyond clearing the prompt.
          if (m_syncCloudStatusLabel)
            m_syncCloudStatusLabel->setText("");
          return;
        }
        if (error) {
          if (m_syncCloudStatusLabel)
            m_syncCloudStatusLabel->setText(*error);
          return;
        }
        if (!path || path->empty()) {
          if (m_syncCloudStatusLabel)
            m_syncCloudStatusLabel->setText("No folder selected");
          return;
        }
        // UX-FP-3 — fill path only; user still Apply (relaunch remount).
        if (m_syncCloudPathBox)
          m_syncCloudPathBox->setText(*path, false, false);
        if (auto writeErr = CloudStorageConfig::probeWritableDirectory(*path)) {
          if (m_syncCloudStatusLabel)
            m_syncCloudStatusLabel->setText(*writeErr);
        } else if (m_syncCloudStatusLabel) {
          m_syncCloudStatusLabel->setText("Path staged — Apply then relaunch");
        }
      });

  if (!started) {
    m_browseDialogOpen = false;
    updateSyncCloudControlsEnabled();
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText("Folder picker unavailable");
  }
}

void ExtrasMenu::applySyncCloudSidecar() {
  CloudStorageConfig config;
  config.enabled = m_syncCloudButton ? m_syncCloudButton->isChecked() : false;
  config.path = m_syncCloudPathBox ? m_syncCloudPathBox->getText().trim() : String();
  Root::singleton().configuration()->set("opensbSyncCloud", config.enabled);
  Root::singleton().configuration()->set("opensbSyncCloudPath", config.path);

  String status;
  if (config.enabled) {
    if (auto writeErr = CloudStorageConfig::probeWritableDirectory(config.path)) {
      status = *writeErr;
      if (m_syncCloudStatusLabel)
        m_syncCloudStatusLabel->setText(status);
      return;
    }
  }

  if (config.enabled && config.path.empty()) {
    status = "Sync Cloud ON needs a folder path";
  } else {
    CloudStorageConfig::save(File::fullPath("."), config);
    if (config.enabled && CloudStorageConfig::detectExistingSave(config.path))
      status = "Saved — existing save detected; relaunch";
    else if (config.enabled)
      status = "Saved — new folder; relaunch to apply";
    else
      status = "Saved — Sync Cloud off; relaunch";
  }
  if (m_syncCloudStatusLabel)
    m_syncCloudStatusLabel->setText(status);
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
  if (m_showDiagnosticsButton)
    m_showDiagnosticsButton->setVisibility(!visible);
}

void ExtrasMenu::beginResetConfirm() {
  setResetConfirmVisible(true);
}

void ExtrasMenu::cancelResetConfirm() {
  setResetConfirmVisible(false);
}

void ExtrasMenu::confirmResetExtras() {
  // Allowlist Extra 7/8 Reset — distinct from Keybindings setDefault / Programs.
  applyLogoOverwrite(true);
  applyControllerInput(false);
  applyChatCommandAutocomplete(true);
  applySaveIndicator(true);
  applySyncCloud(false);
  Root::singleton().configuration()->set("opensbSyncCloudPath", "");
  if (m_syncCloudPathBox)
    m_syncCloudPathBox->setText("", false, false);
  CloudStorageConfig cleared;
  CloudStorageConfig::save(File::fullPath("."), cleared);
  syncGuiFromConf();
  setResetConfirmVisible(false);
}

}
