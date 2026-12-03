#include "StarExtrasMenu.hpp"

#include "StarAssets.hpp"
#include "StarButtonWidget.hpp"
#include "StarCloudOAuthFlow.hpp"
#include "StarCloudOAuthTokens.hpp"
#include "StarCloudRemoteFs.hpp"
#include "StarCloudStorageConfig.hpp"
#include "StarColor.hpp"
#include "StarConfiguration.hpp"
#include "StarException.hpp"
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
  reader.registerCallback("oauthGoogleDrive", [=](Widget*) {
    if (m_oauthGoogleDriveButton)
      selectOAuthProvider(CloudOAuthProvider::GoogleDrive, m_oauthGoogleDriveButton->isChecked());
  });
  reader.registerCallback("oauthOneDrive", [=](Widget*) {
    if (m_oauthOneDriveButton)
      selectOAuthProvider(CloudOAuthProvider::OneDrive, m_oauthOneDriveButton->isChecked());
  });
  reader.registerCallback("syncCloudPathEnter", [=](Widget*) {});
  reader.registerCallback("browseSyncCloudPath", [=](Widget*) { browseSyncCloudPath(); });
  reader.registerCallback("linkCloudFolder", [=](Widget*) { linkCloudFolder(); });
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
  m_oauthGoogleDriveButton = fetchChild<ButtonWidget>("oauthGoogleDrive");
  m_oauthOneDriveButton = fetchChild<ButtonWidget>("oauthOneDrive");
  m_oauthAccountLabel = fetchChild<LabelWidget>("oauthAccountLabel");
  m_syncCloudPathBox = fetchChild<TextBoxWidget>("syncCloudPath");
  m_browseSyncCloudButton = fetchChild<ButtonWidget>("browseSyncCloudPath");
  m_linkCloudFolderButton = fetchChild<ButtonWidget>("linkCloudFolder");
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
  bool controllerInput = configuration->get("controllerInput").optBool().value(false);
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
  if (m_browseSyncCloudButton)
    m_browseSyncCloudButton->setEnabled(on && !m_browseDialogOpen);
  if (m_linkCloudFolderButton)
    m_linkCloudFolderButton->setEnabled(on && activeProviderFromGui() != CloudOAuthProvider::None);
  if (m_syncCloudPathBox) {
    m_syncCloudPathBox->setMouseTransparent(!on);
    m_syncCloudPathBox->setColor(on ? Color::White : Color::DarkGray);
  }
  // UX-AC-MX-3 — Sync OFF disables both provider buttons.
  if (m_oauthGoogleDriveButton)
    m_oauthGoogleDriveButton->setEnabled(on);
  if (m_oauthOneDriveButton)
    m_oauthOneDriveButton->setEnabled(on);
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
        + " — browser open; drop auth code then Apply");
  }
}

void ExtrasMenu::linkCloudFolder() {
  // E8-P0-2c H0 — ensure a user-visible Drive/Graph folder for the active mutex vendor.
  if (!m_syncCloudButton || !m_syncCloudButton->isChecked())
    return;
  CloudOAuthProvider provider = activeProviderFromGui();
  if (provider == CloudOAuthProvider::None) {
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText("Pick Google Drive or OneDrive first");
    return;
  }

  CloudRemoteFs::setApiEnabled(true);
  String search = bootSearchDirectory();
  String folderName = defaultRemoteFolderName();
  CloudRemoteFolderMeta meta;
  Maybe<String> err = CloudRemoteFs::ensureLinkedFolder(search, provider, folderName, meta);
  if (err) {
    // TR-3 / TR-8 — cancelable files-scope re-auth when API reports scope / refresh failure.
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

  // Persist non-secret folder metadata into staged sidecar fields (Apply still required).
  CloudStorageConfig staged;
  if (auto existing = CloudStorageConfig::tryLoad(search))
    staged = *existing;
  staged.enabled = true;
  staged.path = m_syncCloudPathBox ? m_syncCloudPathBox->getText().trim() : staged.path;
  staged.provider = provider;
  staged.accountLabel = Root::singleton().configuration()
      ->get("opensbSyncCloudAccountLabel").optString().value(staged.accountLabel);
  staged.remoteFolderId = meta.folderId;
  staged.remoteFolderUrl = meta.webUrl;
  staged.remoteFolderName = meta.name.empty() ? folderName : meta.name;

  // Optional visible probe object (O-API-2) — cancel/fail must not wipe peer (AC-2).
  Maybe<String> probeErr = CloudRemoteFs::writeProbe(search, provider, meta.folderId,
      ".opensb-sync-cloud-probe.txt", "OpenStarbound Sync Cloud probe");
  if (probeErr) {
    if (m_syncCloudStatusLabel)
      m_syncCloudStatusLabel->setText(String("Linked ") + staged.remoteFolderName
          + " — probe warn: " + *probeErr + " — Apply to save");
  } else if (m_syncCloudStatusLabel) {
    m_syncCloudStatusLabel->setText(String("Linked ") + staged.remoteFolderName
        + " (H0) — Apply then relaunch");
  }

  // Stage into conf mirrors; Apply writes sidecar (incl. remoteFolder*).
  auto configuration = Root::singleton().configuration();
  configuration->set("opensbSyncCloudRemoteFolderId", staged.remoteFolderId);
  configuration->set("opensbSyncCloudRemoteFolderUrl", staged.remoteFolderUrl);
  configuration->set("opensbSyncCloudRemoteFolderName", staged.remoteFolderName);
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

  // Prefer freshly linked remote folder ids from conf staging when present.
  String stagedId = configuration->get("opensbSyncCloudRemoteFolderId").optString().value("");
  String stagedUrl = configuration->get("opensbSyncCloudRemoteFolderUrl").optString().value("");
  String stagedName = configuration->get("opensbSyncCloudRemoteFolderName").optString().value("");
  if (!stagedId.empty())
    config.remoteFolderId = stagedId;
  if (!stagedUrl.empty())
    config.remoteFolderUrl = stagedUrl;
  if (!stagedName.empty())
    config.remoteFolderName = stagedName;

  if (!config.enabled || config.provider == CloudOAuthProvider::None) {
    config.remoteFolderId = "";
    config.remoteFolderUrl = "";
    config.remoteFolderName = "";
    CloudRemoteFs::setApiEnabled(false);
  }

  configuration->set("opensbSyncCloud", config.enabled);
  configuration->set("opensbSyncCloudPath", config.path);
  configuration->set("opensbSyncCloudProvider", cloudOAuthProviderId(config.provider));
  configuration->set("opensbSyncCloudAccountLabel", config.accountLabel);
  configuration->set("opensbSyncCloudRemoteFolderId", config.remoteFolderId);
  configuration->set("opensbSyncCloudRemoteFolderUrl", config.remoteFolderUrl);
  configuration->set("opensbSyncCloudRemoteFolderName", config.remoteFolderName);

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
    CloudStorageConfig::save(bootSearchDirectory(), config);
    if (!config.enabled) {
      CloudRemoteFs::parkAll();
      CloudOAuthTokens::clearAll(bootSearchDirectory());
    }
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
  Root::singleton().configuration()->set("opensbSyncCloudProvider", "");
  Root::singleton().configuration()->set("opensbSyncCloudAccountLabel", "");
  Root::singleton().configuration()->set("opensbSyncCloudRemoteFolderId", "");
  Root::singleton().configuration()->set("opensbSyncCloudRemoteFolderUrl", "");
  Root::singleton().configuration()->set("opensbSyncCloudRemoteFolderName", "");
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
