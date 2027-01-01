#include "StarExtrasMenu.hpp"

#include "StarAssets.hpp"
#include "StarButtonWidget.hpp"
#include "StarCloudOAuthFlow.hpp"
#include "StarCloudOAuthTokens.hpp"
#include "StarCloudRemoteFs.hpp"
#include "StarCloudStorageConfig.hpp"
#include "StarCloudSyncIntegrity.hpp"
#include "StarColor.hpp"
#include "StarConfiguration.hpp"
#include "StarException.hpp"
#include "StarFile.hpp"
#include "StarGamepadExtra.hpp"
#include "StarGuiContext.hpp"
#include "StarGuiReader.hpp"
#include "StarImageWidget.hpp"
#include "StarLabelWidget.hpp"
#include "StarLexicalCast.hpp"
#include "StarRoot.hpp"
#include "StarScrollArea.hpp"
#include "StarTextBoxWidget.hpp"
#include "StarWidget.hpp"
#include "StarWorldThreadingExtras.hpp"

namespace Star {

ExtrasMenu::~ExtrasMenu() {
  if (m_browseAlive)
    *m_browseAlive = false;
  CloudSyncIntegrity::chooseIgnore(m_sciSession);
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
  reader.registerCallback("openPerformanceMode", [=](Widget*) {
    togglePerformanceModeList();
  });
  reader.registerCallback("pickPerformanceMode", [=](Widget* widget) {
    if (widget)
      pickPerformanceMode(widget->data().toString());
  });
  reader.registerCallback("performanceModeListCatch", [=](Widget*) {});
  reader.registerCallback("openSectorWorkers", [=](Widget*) {
    toggleSectorWorkersList();
  });
  reader.registerCallback("openRegionalSim", [=](Widget*) {
    toggleRegionalSimList();
  });
  reader.registerCallback("openNpcShadowWorkers", [=](Widget*) {
    toggleNpcShadowWorkersList();
  });
  reader.registerCallback("openLogicalWindowSize", [=](Widget*) {
    toggleLogicalWindowSizeList();
  });
  reader.registerCallback("logicalWindowPreview", [=](Widget*) {
    if (m_logicalWindowPreviewButton)
      applyLogicalWindowPreview(m_logicalWindowPreviewButton->isChecked());
  });
  reader.registerCallback("wiringAdmission", [=](Widget*) {
    if (m_wiringAdmissionButton)
      applyThreadingBool("wiringAdmission", m_wiringAdmissionButton->isChecked());
  });
  reader.registerCallback("wiringRegionStepHandoff", [=](Widget*) {
    if (m_wiringRegionStepHandoffButton)
      applyThreadingBool("wiringRegionStepHandoff", m_wiringRegionStepHandoffButton->isChecked());
  });
  reader.registerCallback("wiringRegionStepAsyncBarrier", [=](Widget*) {
    if (m_wiringRegionStepAsyncBarrierButton)
      applyThreadingBool("wiringRegionStepAsyncBarrier", m_wiringRegionStepAsyncBarrierButton->isChecked());
  });
  reader.registerCallback("wiringOwnerPhaseAB", [=](Widget*) {
    if (m_wiringOwnerPhaseABButton)
      applyThreadingBool("wiringOwnerPhaseAB", m_wiringOwnerPhaseABButton->isChecked());
  });
  reader.registerCallback("wiringResidualSectorOwned", [=](Widget*) {
    if (m_wiringResidualSectorOwnedButton)
      applyThreadingBool("wiringResidualSectorOwned", m_wiringResidualSectorOwnedButton->isChecked());
  });
  reader.registerCallback("regionShadow", [=](Widget*) {
    if (m_regionShadowButton)
      applyThreadingBool("regionShadow", m_regionShadowButton->isChecked());
  });
  reader.registerCallback("regionOwnerThreadMetrics", [=](Widget*) {
    if (m_regionOwnerThreadMetricsButton)
      applyThreadingBool("regionOwnerThreadMetrics", m_regionOwnerThreadMetricsButton->isChecked());
  });
  reader.registerCallback("syncCloud", [=](Widget*) {
    if (m_syncCloudButton)
      applySyncCloud(m_syncCloudButton->isChecked());
  });
  reader.registerCallback("oauthGoogleDrive", [=](Widget*) {
    if (m_oauthGoogleDriveButton)
      selectOAuthProvider(CloudOAuthProvider::GoogleDrive, m_oauthGoogleDriveButton->isChecked());
  });
  reader.registerCallback("oauthOneDrive", [=](Widget*) {
    if (m_oauthOneDriveButton)
      selectOAuthProvider(CloudOAuthProvider::OneDrive, m_oauthOneDriveButton->isChecked());
  });
  reader.registerCallback("syncCloudPathEnter", [=](Widget*) { onSyncCloudPathEdited(); });
  reader.registerCallback("browseSyncCloudPath", [=](Widget*) { browseSyncCloudPath(); });
  reader.registerCallback("linkCloudFolder", [=](Widget*) { linkCloudFolder(); });
  reader.registerCallback("applySyncCloud", [=](Widget*) { applySyncCloudSidecar(); });
  reader.registerCallback("checkSyncCloud", [=](Widget*) { checkSyncCloudIntegrity(); });
  reader.registerCallback("syncConflictLocal", [=](Widget*) { resolveSyncConflictLocal(); });
  reader.registerCallback("syncConflictCloud", [=](Widget*) { resolveSyncConflictCloud(); });
  reader.registerCallback("syncConflictIgnore", [=](Widget*) { resolveSyncConflictIgnore(); });
  reader.registerCallback("showDiagnostics", [=](Widget*) {
    if (m_openDiagnostics)
      m_openDiagnostics();
  });
  reader.registerCallback("resetExtras", [=](Widget*) { beginResetConfirm(); });
  reader.registerCallback("confirmReset", [=](Widget*) { confirmResetExtras(); });
  reader.registerCallback("cancelReset", [=](Widget*) { cancelResetConfirm(); });

  auto config = Root::singleton().assets()->json("/interface/opensb/extras/extras.config");
  reader.construct(config.get("paneLayout"), this);

  m_logoOverwriteButton = fetchChild<ButtonWidget>("extrasTabs.tabs.other.otherScroll.otherList.logoOverwriteBlock.logoOverwriteCheckbox");
  m_controllerInputButton = fetchChild<ButtonWidget>("extrasTabs.tabs.other.otherScroll.otherList.controllerInputBlock.controllerInputCheckbox");
  m_chatCommandAutocompleteButton = fetchChild<ButtonWidget>("extrasTabs.tabs.other.otherScroll.otherList.chatCommandAutocompleteBlock.chatCommandAutocompleteCheckbox");
  m_saveIndicatorButton = fetchChild<ButtonWidget>("extrasTabs.tabs.other.otherScroll.otherList.saveIndicatorBlock.saveIndicatorCheckbox");
  m_performanceModeButton = fetchChild<ButtonWidget>("extrasTabs.tabs.thread.threadScroll.threadList.performanceModeBlock.performanceModeButton");
  m_sectorWorkersButton = fetchChild<ButtonWidget>("extrasTabs.tabs.thread.threadScroll.threadList.sectorWorkersBlock.sectorWorkersButton");
  m_regionalSimButton = fetchChild<ButtonWidget>("extrasTabs.tabs.thread.threadScroll.threadList.regionalSimBlock.regionalSimButton");
  m_wiringAdmissionButton = fetchChild<ButtonWidget>("extrasTabs.tabs.thread.threadScroll.threadList.wiringAdmissionBlock.wiringAdmissionCheckbox");
  m_wiringRegionStepHandoffButton = fetchChild<ButtonWidget>("extrasTabs.tabs.thread.threadScroll.threadList.wiringRegionStepHandoffBlock.wiringRegionStepHandoffCheckbox");
  m_wiringRegionStepAsyncBarrierButton = fetchChild<ButtonWidget>("extrasTabs.tabs.thread.threadScroll.threadList.wiringRegionStepAsyncBarrierBlock.wiringRegionStepAsyncBarrierCheckbox");
  m_wiringOwnerPhaseABButton = fetchChild<ButtonWidget>("extrasTabs.tabs.thread.threadScroll.threadList.wiringOwnerPhaseABBlock.wiringOwnerPhaseABCheckbox");
  m_wiringResidualSectorOwnedButton = fetchChild<ButtonWidget>("extrasTabs.tabs.thread.threadScroll.threadList.wiringResidualSectorOwnedBlock.wiringResidualSectorOwnedCheckbox");
  m_regionShadowButton = fetchChild<ButtonWidget>("extrasTabs.tabs.thread.threadScroll.threadList.regionShadowBlock.regionShadowCheckbox");
  m_regionOwnerThreadMetricsButton = fetchChild<ButtonWidget>("extrasTabs.tabs.thread.threadScroll.threadList.regionOwnerThreadMetricsBlock.regionOwnerThreadMetricsCheckbox");
  m_npcShadowWorkersButton = fetchChild<ButtonWidget>("extrasTabs.tabs.thread.threadScroll.threadList.npcShadowWorkersBlock.npcShadowWorkersButton");
  m_logicalWindowSizeButton = fetchChild<ButtonWidget>("extrasTabs.tabs.thread.threadScroll.threadList.logicalWindowSizeBlock.logicalWindowSizeButton");
  m_logicalWindowPreviewButton = fetchChild<ButtonWidget>("extrasTabs.tabs.thread.threadScroll.threadList.logicalWindowPreviewBlock.logicalWindowPreviewCheckbox");
  m_performanceModeList = fetchChild("extrasTabs.tabs.thread.threadScroll.threadList.performanceModeBlock.performanceModeList");
  closePerformanceModeList();
  m_sectorWorkersList = buildOptionList(m_sectorWorkersButton, worldThreadingSectorWorkerOptions(),
    [this](String const& value) { pickSectorWorkers(value); });
  m_regionalSimList = buildOptionList(m_regionalSimButton, worldThreadingRegionalSimOptions(),
    [this](String const& value) { pickRegionalSim(value); });
  m_npcShadowWorkersList = buildOptionList(m_npcShadowWorkersButton, worldThreadingNpcShadowWorkerOptions(),
    [this](String const& value) { pickNpcShadowWorkers(value); });
  m_logicalWindowSizeList = buildOptionList(m_logicalWindowSizeButton, worldThreadingLogicalWindowSizeOptions(),
    [this](String const& value) { pickLogicalWindowSize(value); });
  closeThreadingLists();
  m_syncCloudButton = fetchChild<ButtonWidget>("extrasTabs.tabs.cloud.cloudScroll.cloudList.syncCloudBlock.syncCloudCheckbox");
  m_oauthGoogleDriveButton = fetchChild<ButtonWidget>("extrasTabs.tabs.cloud.cloudScroll.cloudList.oauthBlock.oauthGoogleDrive");
  m_oauthOneDriveButton = fetchChild<ButtonWidget>("extrasTabs.tabs.cloud.cloudScroll.cloudList.oauthBlock.oauthOneDrive");
  m_oauthAccountLabel = fetchChild<LabelWidget>("extrasTabs.tabs.cloud.cloudScroll.cloudList.oauthBlock.oauthAccountLabel");
  m_syncCloudPathBox = fetchChild<TextBoxWidget>("extrasTabs.tabs.cloud.cloudScroll.cloudList.cloudPathBlock.syncCloudPath");
  m_browseSyncCloudButton = fetchChild<ButtonWidget>("extrasTabs.tabs.cloud.cloudScroll.cloudList.cloudPathBlock.browseSyncCloudPath");
  m_linkCloudFolderButton = fetchChild<ButtonWidget>("extrasTabs.tabs.cloud.cloudScroll.cloudList.cloudActionsBlock.linkCloudFolder");
  m_applySyncCloudButton = fetchChild<ButtonWidget>("extrasTabs.tabs.cloud.cloudScroll.cloudList.cloudActionsBlock.applySyncCloud");
  m_checkSyncCloudButton = fetchChild<ButtonWidget>("extrasTabs.tabs.cloud.cloudScroll.cloudList.cloudActionsBlock.checkSyncCloud");
  m_syncCloudStatusLabel = fetchChild<LabelWidget>("extrasTabs.tabs.cloud.cloudScroll.cloudList.cloudStatusBlock.syncCloudStatus");
  m_syncConflictLabel = fetchChild<LabelWidget>("syncConflictLabel");
  m_syncConflictLocalButton = fetchChild<ButtonWidget>("syncConflictLocal");
  m_syncConflictCloudButton = fetchChild<ButtonWidget>("syncConflictCloud");
  m_syncConflictIgnoreButton = fetchChild<ButtonWidget>("syncConflictIgnore");
  m_showDiagnosticsButton = fetchChild<ButtonWidget>("extrasTabs.tabs.other.otherScroll.otherList.diagnosticsBlock.showDiagnostics");
  m_resetExtrasButton = fetchChild<ButtonWidget>("resetExtras");
  m_confirmResetButton = fetchChild<ButtonWidget>("confirmReset");
  m_cancelResetButton = fetchChild<ButtonWidget>("cancelReset");
  m_resetConfirmLabel = fetchChild<LabelWidget>("resetConfirmLabel");

  setResetConfirmVisible(false);
  setSyncConflictVisible(false);
  updateSyncCloudControlsEnabled();
}

void ExtrasMenu::show() {
  Pane::show();
  closePerformanceModeList();
  closeThreadingLists();
  setResetConfirmVisible(false);
  setSyncConflictVisible(false);
  CloudSyncIntegrity::cleanupTemp(m_sciSession);
  syncGuiFromConf();
}

bool ExtrasMenu::sendEvent(InputEvent const& event) {
  WidgetPtr openList;
  ButtonWidgetPtr openButton;
  if (m_performanceModeList && m_performanceModeList->active()) {
    openList = m_performanceModeList;
    openButton = m_performanceModeButton;
  } else if (m_sectorWorkersList && m_sectorWorkersList->active()) {
    openList = m_sectorWorkersList;
    openButton = m_sectorWorkersButton;
  } else if (m_regionalSimList && m_regionalSimList->active()) {
    openList = m_regionalSimList;
    openButton = m_regionalSimButton;
  } else if (m_npcShadowWorkersList && m_npcShadowWorkersList->active()) {
    openList = m_npcShadowWorkersList;
    openButton = m_npcShadowWorkersButton;
  } else if (m_logicalWindowSizeList && m_logicalWindowSizeList->active()) {
    openList = m_logicalWindowSizeList;
    openButton = m_logicalWindowSizeButton;
  }
  if (openList && event.is<MouseButtonDownEvent>()) {
    Vec2I mousePos = *context()->mousePosition(event);
    bool const onList = openList->inMember(mousePos);
    bool const onButton = openButton && openButton->inMember(mousePos);
    if (!onList && !onButton) {
      closePerformanceModeList();
      closeThreadingLists();
    } else if (onList && !onButton) {
      // Keep a click on the open list from reaching the rows underneath.
      openList->sendEvent(event);
      return true;
    }
  }
  return Pane::sendEvent(event);
}

void ExtrasMenu::update(float dt) {
  Pane::update(dt);
  // Keep Apply/Link disabled while Browse or PKCE pending (E8-P0-6′).
  updateSyncCloudControlsEnabled();

  // E8-P0-2b — poll auth-code drop while a PKCE flow is pending.
  if (!CloudOAuthFlow::isPending())
    return;

  Maybe<String> label;
  Maybe<String> err = CloudOAuthFlow::poll(bootSearchDirectory(), label);
  if (err) {
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText(*err);
    return;
  }
  if (!label)
    return;

  auto configuration = Root::singleton().configuration();
  configuration->set("opensbSyncCloudAccountLabel", *label);
  updateOAuthAccountLabel();
  if (m_syncCloudStatusLabel)
    m_syncCloudStatusLabel->setText("Signed in — Apply then relaunch");
}

String ExtrasMenu::bootSearchDirectory() const {
  return File::fullPath(".");
}

CloudOAuthProvider ExtrasMenu::activeProviderFromGui() const {
  if (m_oauthGoogleDriveButton && m_oauthGoogleDriveButton->isChecked())
    return CloudOAuthProvider::GoogleDrive;
  if (m_oauthOneDriveButton && m_oauthOneDriveButton->isChecked())
    return CloudOAuthProvider::OneDrive;
  return CloudOAuthProvider::None;
}

void ExtrasMenu::updateOAuthAccountLabel() {
  if (!m_oauthAccountLabel)
    return;
  if (!m_syncCloudButton || !m_syncCloudButton->isChecked()) {
    m_oauthAccountLabel->setText("");
    return;
  }
  auto configuration = Root::singleton().configuration();
  CloudOAuthProvider provider = activeProviderFromGui();
  if (provider == CloudOAuthProvider::None) {
    m_oauthAccountLabel->setText("");
    return;
  }
  String stored = configuration->get("opensbSyncCloudAccountLabel").optString().value("");
  if (!stored.empty())
    m_oauthAccountLabel->setText(stored);
  else
    m_oauthAccountLabel->setText(cloudOAuthProviderLabel(provider) + " (folder sync)");
}

void ExtrasMenu::syncGuiFromConf() {
  auto configuration = Root::singleton().configuration();
  bool logoOverwrite = configuration->get("opensbOverwriteTitleLogo").optBool().value(true);
  bool controllerInput = configuration->get("controllerInput").optBool().value(true);
  bool chatAc = configuration->get("opensbChatCommandAutocomplete").optBool().value(true);
  bool saveIndicator = configuration->get("opensbShowSaveIndicator").optBool().value(true);
  bool syncCloud = configuration->get("opensbSyncCloud").optBool().value(false);

  CloudOAuthProvider provider = CloudOAuthProvider::None;
  if (auto cloud = CloudStorageConfig::tryLoad(bootSearchDirectory())) {
    provider = cloud->provider;
    if (!cloud->accountLabel.empty())
      configuration->set("opensbSyncCloudAccountLabel", cloud->accountLabel);
  } else {
    String providerId = configuration->get("opensbSyncCloudProvider").optString().value("");
    if (auto parsed = cloudOAuthProviderFromId(providerId))
      provider = *parsed;
  }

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

  Json threading = worldThreadingJson();
  if (worldThreadingLogicalWindowPreview(threading) && worldThreadingSectorWorkers(threading) != 0) {
    writeWorldThreading(worldThreadingKeepSectorWorkersUnmarked(threading));
    threading = worldThreadingJson();
  }
  setChoiceButtonText(m_performanceModeButton, performanceModeLabel(worldThreadingPerformanceMode(threading)));
  setChoiceButtonText(m_sectorWorkersButton, toString(worldThreadingSectorWorkers(threading)));
  if (m_sectorWorkersButton)
    m_sectorWorkersButton->setEnabled(!worldThreadingLogicalWindowPreview(threading));
  setChoiceButtonText(m_regionalSimButton, worldThreadingRegionalSim(threading));
  setChoiceButtonText(m_npcShadowWorkersButton, toString(worldThreadingNpcShadowWorkers(threading)));
  setChoiceButtonText(m_logicalWindowSizeButton, toString(worldThreadingLogicalWindowSize(threading)));
  if (m_logicalWindowPreviewButton)
    m_logicalWindowPreviewButton->setChecked(worldThreadingBool(threading, "logicalWindowPreview", false));
  if (m_wiringAdmissionButton)
    m_wiringAdmissionButton->setChecked(worldThreadingBool(threading, "wiringAdmission", true));
  if (m_wiringRegionStepHandoffButton)
    m_wiringRegionStepHandoffButton->setChecked(worldThreadingBool(threading, "wiringRegionStepHandoff", true));
  if (m_wiringRegionStepAsyncBarrierButton)
    m_wiringRegionStepAsyncBarrierButton->setChecked(worldThreadingBool(threading, "wiringRegionStepAsyncBarrier", true));
  if (m_wiringOwnerPhaseABButton)
    m_wiringOwnerPhaseABButton->setChecked(worldThreadingBool(threading, "wiringOwnerPhaseAB", true));
  if (m_wiringResidualSectorOwnedButton)
    m_wiringResidualSectorOwnedButton->setChecked(worldThreadingBool(threading, "wiringResidualSectorOwned", true));
  if (m_regionShadowButton)
    m_regionShadowButton->setChecked(worldThreadingBool(threading, "regionShadow", false));
  if (m_regionOwnerThreadMetricsButton)
    m_regionOwnerThreadMetricsButton->setChecked(worldThreadingBool(threading, "regionOwnerThreadMetrics", false));

  if (m_oauthGoogleDriveButton)
    m_oauthGoogleDriveButton->setChecked(syncCloud && provider == CloudOAuthProvider::GoogleDrive);
  if (m_oauthOneDriveButton)
    m_oauthOneDriveButton->setChecked(syncCloud && provider == CloudOAuthProvider::OneDrive);

  if (m_syncCloudPathBox) {
    if (auto cloud = CloudStorageConfig::tryLoad(bootSearchDirectory()))
      m_syncCloudPathBox->setText(cloud->path, false, false);
    else
      m_syncCloudPathBox->setText(configuration->get("opensbSyncCloudPath").optString().value(""), false, false);
  }

  if (m_syncCloudStatusLabel)
    m_syncCloudStatusLabel->setText("");

  // TR-4 — API only while Sync Cloud is ON.
  CloudRemoteFs::setApiEnabled(syncCloud);

  updateOAuthAccountLabel();
  updateSyncCloudControlsEnabled();
}

void ExtrasMenu::updateSyncCloudControlsEnabled() {
  bool on = m_syncCloudButton && m_syncCloudButton->isChecked();
  bool busy = m_browseDialogOpen || CloudOAuthFlow::isPending();
  if (m_browseSyncCloudButton)
    m_browseSyncCloudButton->setEnabled(on && !m_browseDialogOpen);
  if (m_linkCloudFolderButton)
    m_linkCloudFolderButton->setEnabled(on && !busy
        && activeProviderFromGui() != CloudOAuthProvider::None);
  if (m_applySyncCloudButton)
    m_applySyncCloudButton->setEnabled(on && !busy);
  if (m_checkSyncCloudButton)
    m_checkSyncCloudButton->setEnabled(on && !busy
        && activeProviderFromGui() != CloudOAuthProvider::None);
  if (m_syncCloudPathBox) {
    m_syncCloudPathBox->setMouseTransparent(!on || m_browseDialogOpen);
    m_syncCloudPathBox->setColor(on ? Color::White : Color::DarkGray);
  }
  // UX-AC-MX-3 — Sync OFF disables both provider buttons.
  if (m_oauthGoogleDriveButton)
    m_oauthGoogleDriveButton->setEnabled(on && !m_browseDialogOpen);
  if (m_oauthOneDriveButton)
    m_oauthOneDriveButton->setEnabled(on && !m_browseDialogOpen);
}

void ExtrasMenu::clearStagedRemoteFolderLink() {
  auto configuration = Root::singleton().configuration();
  configuration->set("opensbSyncCloudRemoteFolderId", "");
  configuration->set("opensbSyncCloudRemoteFolderUrl", "");
  configuration->set("opensbSyncCloudRemoteFolderName", "");
  configuration->set("opensbSyncCloudRemoteFolderLinkedPath", "");
}

void ExtrasMenu::refreshSyncCloudDetectStatus(String const& path, bool hadLink) {
  // E8-P0-4+ — pre-Apply detect preview; probe/busy take precedence (P0-6′).
  if (m_browseDialogOpen || CloudOAuthFlow::isPending())
    return;
  if (path.empty() || !m_syncCloudStatusLabel)
    return;
  if (auto writeErr = CloudStorageConfig::probeWritableDirectory(path)) {
    m_syncCloudStatusLabel->setText(*writeErr);
    return;
  }
  bool existing = CloudStorageConfig::detectExistingSave(path);
  if (hadLink && existing)
    m_syncCloudStatusLabel->setText("Existing save — re-Link then Apply");
  else if (hadLink)
    m_syncCloudStatusLabel->setText("Path staged — re-Link then Apply");
  else if (existing)
    m_syncCloudStatusLabel->setText("Existing save detected — Apply then relaunch");
  else
    m_syncCloudStatusLabel->setText("New/empty folder — Apply then relaunch");
}

void ExtrasMenu::onSyncCloudPathEdited() {
  // E8-P0-6′ — path change invalidates staged remoteFolder* (must re-Link).
  // E8-P0-4+ — after link handling, refresh detect when Sync ON + non-empty path.
  auto configuration = Root::singleton().configuration();
  String path = m_syncCloudPathBox ? m_syncCloudPathBox->getText().trim() : String();
  String linkedPath = configuration->get("opensbSyncCloudRemoteFolderLinkedPath").optString().value("");
  String stagedId = configuration->get("opensbSyncCloudRemoteFolderId").optString().value("");
  bool hadStagedLink = !stagedId.empty() || !linkedPath.empty();
  bool needRelink = false;

  if (hadStagedLink && path != linkedPath) {
    clearStagedRemoteFolderLink();
    needRelink = true;
    if (m_syncCloudStatusLabel && path.empty()) {
      m_syncCloudStatusLabel->setText("Path cleared — remote link dropped; Apply to save");
      return;
    }
  }

  bool syncOn = m_syncCloudButton && m_syncCloudButton->isChecked();
  if (syncOn && !path.empty())
    refreshSyncCloudDetectStatus(path, needRelink);
}

String ExtrasMenu::defaultRemoteFolderName() const {
  // H0 — link a visible vendor folder that mirrors the Browse path basename when possible.
  String path = m_syncCloudPathBox ? m_syncCloudPathBox->getText().trim() : String();
  if (!path.empty()) {
    String base = File::baseName(path);
    if (!base.empty() && base != "." && base != "/" && base != "\\")
      return base;
  }
  return "OpenStarboundStorage";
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

Json ExtrasMenu::worldThreadingJson() const {
  return Root::singleton().configuration()->get("worldThreading", JsonObject());
}

void ExtrasMenu::writeWorldThreading(JsonObject const& threading) {
  Root::singleton().configuration()->set("worldThreading", threading);
}

void ExtrasMenu::setChoiceButtonText(ButtonWidgetPtr const& button, String const& value) {
  if (button)
    button->setText(value);
}

String ExtrasMenu::performanceModeLabel(String const& mode) const {
  // Each option in the list is named after the value it stores.
  if (m_performanceModeList) {
    if (auto option = m_performanceModeList->fetchChild<ButtonWidget>(mode))
      return option->getText();
  }
  return mode;
}

void ExtrasMenu::applyPerformanceMode(String const& mode) {
  writeWorldThreading(worldThreadingSetPerformanceMode(worldThreadingJson(), mode));
  setChoiceButtonText(m_performanceModeButton, performanceModeLabel(worldThreadingPerformanceMode(worldThreadingJson())));
}

void ExtrasMenu::applySectorWorkers(unsigned workers) {
  writeWorldThreading(worldThreadingSetSectorWorkers(worldThreadingJson(), workers));
  setChoiceButtonText(m_sectorWorkersButton, toString(worldThreadingSectorWorkers(worldThreadingJson())));
  if (m_sectorWorkersButton)
    m_sectorWorkersButton->setEnabled(!worldThreadingLogicalWindowPreview(worldThreadingJson()));
}

void ExtrasMenu::applyLogicalWindowPreview(bool enabled) {
  writeWorldThreading(worldThreadingSetLogicalWindowPreview(worldThreadingJson(), enabled));
  closeThreadingLists();
  syncGuiFromConf();
}

void ExtrasMenu::applyRegionalSim(String const& mode) {
  writeWorldThreading(worldThreadingSetRegionalSim(worldThreadingJson(), mode));
  setChoiceButtonText(m_regionalSimButton, worldThreadingRegionalSim(worldThreadingJson()));
}

void ExtrasMenu::applyThreadingBool(String const& key, bool enabled) {
  writeWorldThreading(worldThreadingSet(worldThreadingJson(), key, enabled));
}

void ExtrasMenu::applyNpcShadowWorkers(unsigned workers) {
  writeWorldThreading(worldThreadingSetNpcShadowWorkers(worldThreadingJson(), workers));
  setChoiceButtonText(m_npcShadowWorkersButton, toString(worldThreadingNpcShadowWorkers(worldThreadingJson())));
}

void ExtrasMenu::applyLogicalWindowSize(unsigned size) {
  writeWorldThreading(worldThreadingSetLogicalWindowSize(worldThreadingJson(), size));
  setChoiceButtonText(m_logicalWindowSizeButton, toString(worldThreadingLogicalWindowSize(worldThreadingJson())));
}

void ExtrasMenu::closePerformanceModeList() {
  if (m_performanceModeList)
    m_performanceModeList->hide();
}

void ExtrasMenu::togglePerformanceModeList() {
  closeThreadingLists();
  if (!m_performanceModeList)
    return;
  if (m_performanceModeList->active()) {
    closePerformanceModeList();
    return;
  }
  m_performanceModeList->show();
  revealOptionList(m_performanceModeList);
}

void ExtrasMenu::pickPerformanceMode(String const& mode) {
  applyPerformanceMode(mode);
  closePerformanceModeList();
}

WidgetPtr ExtrasMenu::buildOptionList(ButtonWidgetPtr const& button, StringList const& options, std::function<void(String const&)> pick) {
  if (!button || !button->parent() || options.empty())
    return {};

  // Same footprint as the performance-mode list: selector.png is 100x54.
  int const listWidth = 100;
  int const listHeight = 54;
  int const rowHeight = 12;
  int const bottomPad = 4;
  bool const scroll = options.size() > 4;

  auto list = make_shared<Widget>();
  list->markAsContainer();
  list->setSize({listWidth, listHeight});
  list->setPosition({button->relativePosition()[0], button->relativePosition()[1] - listHeight});
  list->hide();

  auto background = make_shared<ImageWidget>("/interface/opensb/extras/selector.png");
  background->setPosition({0, 0});
  list->addChild("background", background);

  auto catcher = make_shared<ButtonWidget>();
  catcher->setInvisible(true);
  catcher->setPosition({0, 0});
  catcher->setSize({listWidth, listHeight});
  catcher->setCallback([](Widget*) {});
  list->addChild("catcher", catcher);

  WidgetPtr host = list;
  int buttonWidth = 92;
  if (scroll) {
    auto area = make_shared<ScrollArea>();
    area->setPosition({0, 0});
    area->setSize({listWidth, listHeight});
    area->setVerticalScroll(true);
    area->setHorizontalScroll(false);
    list->addChild("scroll", area);
    host = area;
    buttonWidth = 80;
  }

  int const contentHeight = scroll ? bottomPad + (int)options.size() * rowHeight + 2 : listHeight;
  for (size_t i = 0; i < options.size(); ++i) {
    auto option = make_shared<ButtonWidget>();
    option->setInvisible(true);
    option->setSize({buttonWidth, rowHeight});
    int y = contentHeight - 2 - (int)(i + 1) * rowHeight;
    if (!scroll)
      y = listHeight - 2 - (int)(i + 1) * rowHeight;
    option->setPosition({4, y});
    option->setText(options[i]);
    option->setTextAlign(HorizontalAnchor::LeftAnchor);
    option->setFontSize(8);
    option->setData(options[i]);
    option->setCallback([pick](Widget* widget) {
      if (widget)
        pick(widget->data().toString());
    });
    host->addChild(options[i], option);
  }

  button->parent()->addChild(button->name() + "List", list);
  return list;
}

void ExtrasMenu::closeThreadingLists() {
  if (m_sectorWorkersList)
    m_sectorWorkersList->hide();
  if (m_regionalSimList)
    m_regionalSimList->hide();
  if (m_npcShadowWorkersList)
    m_npcShadowWorkersList->hide();
  if (m_logicalWindowSizeList)
    m_logicalWindowSizeList->hide();
}

void ExtrasMenu::revealOptionList(WidgetPtr const& list) {
  if (!list)
    return;
  // The scroll area clips its content, so bring the whole list into view.
  if (auto scroll = fetchChild<ScrollArea>("extrasTabs.tabs.thread.threadScroll")) {
    int hidden = scroll->screenPosition()[1] - list->screenPosition()[1];
    if (hidden > 0)
      scroll->scrollAreaBy({0, -hidden});
  }
}

void ExtrasMenu::toggleOptionList(WidgetPtr const& list) {
  bool const open = list && list->active();
  closePerformanceModeList();
  closeThreadingLists();
  if (!list || open)
    return;
  list->show();
  revealOptionList(list);
}

void ExtrasMenu::toggleSectorWorkersList() {
  if (worldThreadingLogicalWindowPreview(worldThreadingJson())) {
    closeThreadingLists();
    return;
  }
  toggleOptionList(m_sectorWorkersList);
}

void ExtrasMenu::toggleRegionalSimList() {
  toggleOptionList(m_regionalSimList);
}

void ExtrasMenu::toggleNpcShadowWorkersList() {
  toggleOptionList(m_npcShadowWorkersList);
}

void ExtrasMenu::toggleLogicalWindowSizeList() {
  toggleOptionList(m_logicalWindowSizeList);
}

void ExtrasMenu::pickSectorWorkers(String const& value) {
  applySectorWorkers(lexicalCast<unsigned>(value));
  closeThreadingLists();
}

void ExtrasMenu::pickRegionalSim(String const& value) {
  applyRegionalSim(value);
  closeThreadingLists();
}

void ExtrasMenu::pickNpcShadowWorkers(String const& value) {
  applyNpcShadowWorkers(lexicalCast<unsigned>(value));
  closeThreadingLists();
}

void ExtrasMenu::pickLogicalWindowSize(String const& value) {
  applyLogicalWindowSize(lexicalCast<unsigned>(value));
  closeThreadingLists();
}

void ExtrasMenu::applyThreadingResetDefaults() {
  writeWorldThreading(worldThreadingResetExtrasDefaults(worldThreadingJson()));
}

void ExtrasMenu::applySyncCloud(bool enabled) {
  auto configuration = Root::singleton().configuration();
  configuration->set("opensbSyncCloud", enabled);
  if (!enabled) {
    // TR-4 / UX-AC-MX-3 — Sync OFF revokes+clears the active vendor slot + stops API.
    CloudOAuthProvider active = activeProviderFromGui();
    if (CloudOAuthFlow::isPending())
      CloudOAuthFlow::cancelPending();
    CloudRemoteFs::park(active);
    CloudRemoteFs::setApiEnabled(false);
    CloudOAuthFlow::revokeAndClear(bootSearchDirectory(), active);
    if (m_oauthGoogleDriveButton)
      m_oauthGoogleDriveButton->setChecked(false);
    if (m_oauthOneDriveButton)
      m_oauthOneDriveButton->setChecked(false);
    configuration->set("opensbSyncCloudProvider", "");
    configuration->set("opensbSyncCloudAccountLabel", "");
    clearStagedRemoteFolderLink();
    updateOAuthAccountLabel();
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText("Provider cleared — Apply to save");
  } else {
    CloudRemoteFs::setApiEnabled(true);
  }
  updateSyncCloudControlsEnabled();
}

void ExtrasMenu::selectOAuthProvider(CloudOAuthProvider provider, bool enabled) {
  // Provider buttons only work while Sync Cloud is ON.
  if (!m_syncCloudButton || !m_syncCloudButton->isChecked()) {
    if (m_oauthGoogleDriveButton)
      m_oauthGoogleDriveButton->setChecked(false);
    if (m_oauthOneDriveButton)
      m_oauthOneDriveButton->setChecked(false);
    updateSyncCloudControlsEnabled();
    return;
  }

  auto configuration = Root::singleton().configuration();
  String search = bootSearchDirectory();
  CloudOAuthProvider previous = CloudOAuthProvider::None;
  String prevId = configuration->get("opensbSyncCloudProvider").optString().value("");
  if (auto parsed = cloudOAuthProviderFromId(prevId))
    previous = *parsed;

  if (!enabled) {
    // UX-AC-4 — unchecking the active provider = sign-out for that slot.
    if (previous == provider) {
      if (CloudOAuthFlow::isPending())
        CloudOAuthFlow::cancelPending();
      CloudRemoteFs::park(provider);
      CloudOAuthFlow::revokeAndClear(search, provider);
      configuration->set("opensbSyncCloudProvider", "");
      configuration->set("opensbSyncCloudAccountLabel", "");
      clearStagedRemoteFolderLink();
      if (m_oauthGoogleDriveButton)
        m_oauthGoogleDriveButton->setChecked(false);
      if (m_oauthOneDriveButton)
        m_oauthOneDriveButton->setChecked(false);
      updateOAuthAccountLabel();
      updateSyncCloudControlsEnabled();
      if (m_syncCloudStatusLabel)
        m_syncCloudStatusLabel->setText("Signed out — Apply to save");
    }
    return;
  }

  CloudRemoteFs::setApiEnabled(true);

  // UX-AC-MX-2 — enabling one clears the other (never both live).
  // O-MX3 / TR-7 — switching vendors parks+revokes the prior API session/slot.
  if (provider == CloudOAuthProvider::GoogleDrive) {
    if (previous == CloudOAuthProvider::OneDrive
        || (m_oauthOneDriveButton && m_oauthOneDriveButton->isChecked())) {
      CloudRemoteFs::park(CloudOAuthProvider::OneDrive);
      CloudOAuthFlow::revokeAndClear(search, CloudOAuthProvider::OneDrive);
    }
    if (m_oauthOneDriveButton)
      m_oauthOneDriveButton->setChecked(false);
    if (m_oauthGoogleDriveButton)
      m_oauthGoogleDriveButton->setChecked(true);
  } else if (provider == CloudOAuthProvider::OneDrive) {
    if (previous == CloudOAuthProvider::GoogleDrive
        || (m_oauthGoogleDriveButton && m_oauthGoogleDriveButton->isChecked())) {
      CloudRemoteFs::park(CloudOAuthProvider::GoogleDrive);
      CloudOAuthFlow::revokeAndClear(search, CloudOAuthProvider::GoogleDrive);
    }
    if (m_oauthGoogleDriveButton)
      m_oauthGoogleDriveButton->setChecked(false);
    if (m_oauthOneDriveButton)
      m_oauthOneDriveButton->setChecked(true);
  }

  configuration->set("opensbSyncCloudProvider", cloudOAuthProviderId(provider));
  updateSyncCloudControlsEnabled();

  // TR-2 — already have a refresh slot → silent refresh for non-secret label.
  if (CloudOAuthTokens::hasRefresh(search, provider)) {
    Maybe<String> label;
    Maybe<String> refreshErr = CloudOAuthFlow::silentRefresh(search, provider, label);
    if (!refreshErr && label) {
      configuration->set("opensbSyncCloudAccountLabel", *label);
      updateOAuthAccountLabel();
      if (m_syncCloudStatusLabel)
        m_syncCloudStatusLabel->setText("Signed in — Link cloud folder or Browse; Apply then relaunch");
      return;
    }
    // TR-3 / TR-8 — revoked / failed silent / identity-only → cancelable files re-auth.
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText(refreshErr.value("Re-auth required (files scopes)"));
  }

  auto openUrl = [](String const& url) {
    auto& guiContext = GuiContext::singleton();
    if (auto desktopService = guiContext.applicationController()->desktopService())
      desktopService->openUrl(url);
    else
      throw StarException("DesktopService unavailable for OAuth browser open");
  };

  Maybe<String> beginErr = CloudOAuthFlow::begin(search, provider, openUrl);
  if (beginErr) {
    // Model E folder path still works without browser OAuth.
    if (configuration->get("opensbSyncCloudAccountLabel").optString().value("").empty())
      configuration->set("opensbSyncCloudAccountLabel",
          cloudOAuthProviderLabel(provider) + " (folder sync)");
    updateOAuthAccountLabel();
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText(*beginErr);
    return;
  }

  if (configuration->get("opensbSyncCloudAccountLabel").optString().value("").empty())
    configuration->set("opensbSyncCloudAccountLabel",
        cloudOAuthProviderLabel(provider) + " (signing in…)");
  updateOAuthAccountLabel();
  if (m_syncCloudStatusLabel) {
    m_syncCloudStatusLabel->setText(cloudOAuthProviderLabel(provider)
        + " — browser open; return here then Apply");
  }
}

void ExtrasMenu::linkCloudFolder() {
  // E8-P0-2c H0 — ensure a user-visible Drive/Graph folder for the active mutex vendor.
  if (!m_syncCloudButton || !m_syncCloudButton->isChecked())
    return;
  if (m_browseDialogOpen || CloudOAuthFlow::isPending()) {
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText("Wait — Browse or sign-in in progress");
    return;
  }
  CloudOAuthProvider provider = activeProviderFromGui();
  if (provider == CloudOAuthProvider::None) {
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText("Pick Google Drive or OneDrive first");
    return;
  }

  CloudRemoteFs::setApiEnabled(true);
  String search = bootSearchDirectory();
  String folderName = defaultRemoteFolderName();
  String linkedPath = m_syncCloudPathBox ? m_syncCloudPathBox->getText().trim() : String();
  CloudRemoteFolderMeta meta;
  Maybe<String> err = CloudRemoteFs::ensureLinkedFolder(search, provider, folderName, meta);
  if (err) {
    // TR-3 / TR-8 — cancelable files-scope re-auth when API reports scope / refresh failure.
    // AC-2 — fail leaves staged remoteFolder* / peer unchanged.
    bool needsReauth = err->contains("re-auth") || err->contains("Re-auth")
        || err->contains("sign in") || err->contains("files re-auth");
    if (needsReauth) {
      auto openUrl = [](String const& url) {
        auto& guiContext = GuiContext::singleton();
        if (auto desktopService = guiContext.applicationController()->desktopService())
          desktopService->openUrl(url);
        else
          throw StarException("DesktopService unavailable for OAuth browser open");
      };
      Maybe<String> beginErr = CloudOAuthFlow::begin(search, provider, openUrl);
      updateSyncCloudControlsEnabled();
      if (m_syncCloudStatusLabel) {
        if (beginErr)
          m_syncCloudStatusLabel->setText(*beginErr);
        else
          m_syncCloudStatusLabel->setText(*err + " — browser open for files scopes");
      }
      return;
    }
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText(*err);
    return;
  }

  // Stage non-secret folder metadata (Apply still required). Record linked path for stale detect.
  auto configuration = Root::singleton().configuration();
  configuration->set("opensbSyncCloudRemoteFolderId", meta.folderId);
  configuration->set("opensbSyncCloudRemoteFolderUrl", meta.webUrl);
  configuration->set("opensbSyncCloudRemoteFolderName",
      meta.name.empty() ? folderName : meta.name);
  configuration->set("opensbSyncCloudRemoteFolderLinkedPath", linkedPath);

  // Optional visible probe object (O-API-2) — cancel/fail must not wipe peer (AC-2).
  Maybe<String> probeErr = CloudRemoteFs::writeProbe(search, provider, meta.folderId,
      ".opensb-sync-cloud-probe.txt", "OpenStarbound Sync Cloud probe");
  String labelName = meta.name.empty() ? folderName : meta.name;
  if (probeErr) {
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText(String("Linked ") + labelName
          + " — probe warn: " + *probeErr + " — Apply to save");
  } else if (m_syncCloudStatusLabel) {
    m_syncCloudStatusLabel->setText(String("Linked ") + labelName
        + " (H0) — Apply then relaunch");
  }
}

void ExtrasMenu::browseSyncCloudPath() {
  if (m_browseDialogOpen)
    return;
  if (!m_syncCloudButton || !m_syncCloudButton->isChecked())
    return;
  if (CloudOAuthFlow::isPending()) {
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText("Wait — sign-in in progress");
    return;
  }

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
          // UX-FP-2 / AC-2 — Cancel leaves path + remoteFolder* staging unchanged.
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
        auto configuration = Root::singleton().configuration();
        bool hadLink = !configuration->get("opensbSyncCloudRemoteFolderId").optString().value("").empty();
        if (m_syncCloudPathBox)
          m_syncCloudPathBox->setText(*path, false, false);
        // E8-P0-6′ — Browse replace invalidates prior Link metadata.
        onSyncCloudPathEdited();
        if (auto writeErr = CloudStorageConfig::probeWritableDirectory(*path)) {
          if (m_syncCloudStatusLabel)
            m_syncCloudStatusLabel->setText(*writeErr);
        } else {
          // E8-P0-4+ — pre-Apply detect status (compose with hadLink).
          refreshSyncCloudDetectStatus(*path, hadLink);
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
  // E8-P0-6′ — race-safe: refuse Apply while Browse or PKCE pending (AC-2).
  if (m_browseDialogOpen) {
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText("Wait — folder picker open");
    return;
  }
  if (CloudOAuthFlow::isPending()) {
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText("Wait — sign-in in progress");
    return;
  }

  auto configuration = Root::singleton().configuration();
  CloudStorageConfig config;
  if (auto existing = CloudStorageConfig::tryLoad(bootSearchDirectory()))
    config = *existing;
  config.enabled = m_syncCloudButton ? m_syncCloudButton->isChecked() : false;
  config.path = m_syncCloudPathBox ? m_syncCloudPathBox->getText().trim() : String();
  config.provider = config.enabled ? activeProviderFromGui() : CloudOAuthProvider::None;
  config.accountLabel = config.provider == CloudOAuthProvider::None
      ? String()
      : configuration->get("opensbSyncCloudAccountLabel").optString().value("");

  // Empty path + Sync ON → refuse before probe / write (clear status, ¬sidecar mutate).
  if (config.enabled && config.path.empty()) {
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText("Sync Cloud ON needs a folder path");
    return;
  }

  // Staged remoteFolder* only if still aligned with current path.
  String stagedId = configuration->get("opensbSyncCloudRemoteFolderId").optString().value("");
  String stagedUrl = configuration->get("opensbSyncCloudRemoteFolderUrl").optString().value("");
  String stagedName = configuration->get("opensbSyncCloudRemoteFolderName").optString().value("");
  String linkedPath = configuration->get("opensbSyncCloudRemoteFolderLinkedPath").optString().value("");
  bool linkFresh = !stagedId.empty() && (linkedPath.empty() || linkedPath == config.path);
  if (linkFresh) {
    config.remoteFolderId = stagedId;
    config.remoteFolderUrl = stagedUrl;
    config.remoteFolderName = stagedName;
    config.remoteFolderLinkedPath = config.path;
  } else if (!stagedId.empty() && linkedPath != config.path) {
    // Path drifted after Link — drop stale ids (do not write them).
    clearStagedRemoteFolderLink();
    config.clearRemoteFolderLink();
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText("Path≠link — re-Link cloud folder, then Apply");
    return;
  } else {
    config.clearRemoteFolderLink();
  }

  if (!config.enabled || config.provider == CloudOAuthProvider::None) {
    config.clearRemoteFolderLink();
    clearStagedRemoteFolderLink();
    CloudRemoteFs::setApiEnabled(false);
  }

  if (config.enabled) {
    if (auto writeErr = CloudStorageConfig::probeWritableDirectory(config.path)) {
      // AC-2 — refuse does not overwrite sidecar.
      if (m_syncCloudStatusLabel)
        m_syncCloudStatusLabel->setText(*writeErr);
      return;
    }
  }

  configuration->set("opensbSyncCloud", config.enabled);
  configuration->set("opensbSyncCloudPath", config.path);
  configuration->set("opensbSyncCloudProvider", cloudOAuthProviderId(config.provider));
  configuration->set("opensbSyncCloudAccountLabel", config.accountLabel);
  configuration->set("opensbSyncCloudRemoteFolderId", config.remoteFolderId);
  configuration->set("opensbSyncCloudRemoteFolderUrl", config.remoteFolderUrl);
  configuration->set("opensbSyncCloudRemoteFolderName", config.remoteFolderName);
  configuration->set("opensbSyncCloudRemoteFolderLinkedPath", config.remoteFolderLinkedPath);

  if (!CloudStorageConfig::save(bootSearchDirectory(), config)) {
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText("Could not save, try Apply again");
    return;
  }
  String status;
  if (!config.enabled) {
    CloudRemoteFs::parkAll();
    CloudOAuthTokens::clearAll(bootSearchDirectory());
    status = "Saved — Sync Cloud off; relaunch";
  } else if (CloudStorageConfig::detectExistingSave(config.path)) {
    status = "Saved — existing save detected; relaunch";
  } else {
    status = "Saved — new folder; relaunch to apply";
  }
  if (m_syncCloudStatusLabel)
    m_syncCloudStatusLabel->setText(status);
}

String ExtrasMenu::localSyncStoragePath() const {
  // Prefer live remounted storage; fall back to staged Browse path.
  String live = Root::singleton().toStoragePath("");
  if (!live.empty() && File::isDirectory(live))
    return live;
  if (m_syncCloudPathBox) {
    String staged = m_syncCloudPathBox->getText().trim();
    if (!staged.empty())
      return staged;
  }
  return Root::singleton().configuration()->get("opensbSyncCloudPath").optString().value("");
}

void ExtrasMenu::setSyncConflictVisible(bool visible) {
  if (m_syncConflictLabel)
    m_syncConflictLabel->setVisibility(visible);
  if (m_syncConflictLocalButton)
    m_syncConflictLocalButton->setVisibility(visible);
  if (m_syncConflictCloudButton)
    m_syncConflictCloudButton->setVisibility(visible);
  if (m_syncConflictIgnoreButton)
    m_syncConflictIgnoreButton->setVisibility(visible);
  // Avoid overlapping Diagnostics / Reset while conflict ask is open.
  if (m_showDiagnosticsButton)
    m_showDiagnosticsButton->setVisibility(!visible);
  if (m_resetExtrasButton)
    m_resetExtrasButton->setVisibility(!visible);
  if (m_checkSyncCloudButton)
    m_checkSyncCloudButton->setEnabled(!visible
        && m_syncCloudButton && m_syncCloudButton->isChecked()
        && !m_browseDialogOpen && !CloudOAuthFlow::isPending()
        && activeProviderFromGui() != CloudOAuthProvider::None);
}

void ExtrasMenu::checkSyncCloudIntegrity() {
  // E8-SCI — explicit Extras check; defer while Browse/PKCE busy.
  if (!m_syncCloudButton || !m_syncCloudButton->isChecked())
    return;
  if (m_browseDialogOpen || CloudOAuthFlow::isPending()) {
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText("Wait — Browse or sign-in in progress");
    return;
  }
  setSyncConflictVisible(false);
  CloudSyncIntegrity::cleanupTemp(m_sciSession);
  if (m_syncCloudStatusLabel)
    m_syncCloudStatusLabel->setText("Sync Cloud: checando…");

  m_sciSession = CloudSyncIntegrity::check(bootSearchDirectory(), localSyncStoragePath());
  if (m_syncCloudStatusLabel)
    m_syncCloudStatusLabel->setText(m_sciSession.status);

  if (m_sciSession.result == CloudSyncIntegrityResult::Conflict) {
    if (m_syncConflictLabel) {
      m_syncConflictLabel->setText(
          "Conflito: Local sobrescreve nuvem · Nuvem sobrescreve local · Ignorar = apaga temp, local igual");
    }
    setSyncConflictVisible(true);
  } else if (m_sciSession.result == CloudSyncIntegrityResult::IntegrityFail) {
    // Integrity FAIL ≈ Ignore semantics via Continuar (Ignore button).
    setSyncConflictVisible(true);
    if (m_syncConflictLabel)
      m_syncConflictLabel->setText("Integridade falhou — Continuar com o local (apaga temp)");
    if (m_syncConflictLocalButton)
      m_syncConflictLocalButton->setVisibility(false);
    if (m_syncConflictCloudButton)
      m_syncConflictCloudButton->setVisibility(false);
    if (m_syncConflictIgnoreButton)
      m_syncConflictIgnoreButton->setText("Continuar com o local");
  }
}

void ExtrasMenu::resolveSyncConflictLocal() {
  if (m_sciSession.result != CloudSyncIntegrityResult::Conflict)
    return;
  Maybe<String> err = CloudSyncIntegrity::chooseLocal(bootSearchDirectory(), localSyncStoragePath(),
      m_sciSession);
  setSyncConflictVisible(false);
  if (m_syncCloudStatusLabel) {
    if (err)
      m_syncCloudStatusLabel->setText(*err);
    else
      m_syncCloudStatusLabel->setText(m_sciSession.status);
  }
}

void ExtrasMenu::resolveSyncConflictCloud() {
  if (m_sciSession.result != CloudSyncIntegrityResult::Conflict)
    return;
  Maybe<String> err = CloudSyncIntegrity::chooseCloud(localSyncStoragePath(), m_sciSession);
  setSyncConflictVisible(false);
  if (m_syncCloudStatusLabel) {
    if (err)
      m_syncCloudStatusLabel->setText(*err);
    else
      m_syncCloudStatusLabel->setText(m_sciSession.status);
  }
}

void ExtrasMenu::resolveSyncConflictIgnore() {
  // Conflict Ignore OR integrity Continuar — delete temp · local unchanged · as before check.
  CloudSyncIntegrity::chooseIgnore(m_sciSession);
  setSyncConflictVisible(false);
  if (m_syncConflictIgnoreButton)
    m_syncConflictIgnoreButton->setText("Ignorar nuvem por agora");
  if (m_syncCloudStatusLabel)
    m_syncCloudStatusLabel->setText(m_sciSession.status);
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
  closePerformanceModeList();
  closeThreadingLists();
  setResetConfirmVisible(true);
}

void ExtrasMenu::cancelResetConfirm() {
  setResetConfirmVisible(false);
}

void ExtrasMenu::confirmResetExtras() {
  // Allowlist Extra 7/8 Reset — distinct from Keybindings setDefault / Programs.
  applyLogoOverwrite(true);
  applyControllerInput(true); // Extra 5 default ON (HybridDeck preference)
  applyChatCommandAutocomplete(true);
  applySaveIndicator(true);
  applyThreadingResetDefaults();
  applySyncCloud(false);
  Root::singleton().configuration()->set("opensbSyncCloudPath", "");
  Root::singleton().configuration()->set("opensbSyncCloudProvider", "");
  Root::singleton().configuration()->set("opensbSyncCloudAccountLabel", "");
  Root::singleton().configuration()->set("opensbSyncCloudRemoteFolderId", "");
  Root::singleton().configuration()->set("opensbSyncCloudRemoteFolderUrl", "");
  Root::singleton().configuration()->set("opensbSyncCloudRemoteFolderName", "");
  Root::singleton().configuration()->set("opensbSyncCloudRemoteFolderLinkedPath", "");
  if (m_syncCloudPathBox)
    m_syncCloudPathBox->setText("", false, false);
  CloudStorageConfig cleared;
  CloudStorageConfig::save(bootSearchDirectory(), cleared);
  if (CloudOAuthFlow::isPending())
    CloudOAuthFlow::cancelPending();
  CloudRemoteFs::parkAll();
  CloudOAuthFlow::revokeAndClear(bootSearchDirectory(), CloudOAuthProvider::GoogleDrive);
  CloudOAuthFlow::revokeAndClear(bootSearchDirectory(), CloudOAuthProvider::OneDrive);
  CloudOAuthTokens::clearAll(bootSearchDirectory());
  syncGuiFromConf();
  setResetConfirmVisible(false);
}

}
