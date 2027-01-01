#pragma once

#include "StarCloudOAuthTokens.hpp"
#include "StarCloudSyncIntegrity.hpp"
#include "StarPane.hpp"
#include "StarWorldThreadingExtras.hpp"

#include <functional>

namespace Star {

STAR_CLASS(ButtonWidget);
STAR_CLASS(LabelWidget);
STAR_CLASS(ListWidget);
STAR_CLASS(TextBoxWidget);
STAR_CLASS(Widget);
STAR_CLASS(ExtrasMenu);

// Extra 7 — Options → Extras. First-party toggles + Reset defaults allowlist.
// Extra 8 — Sync Cloud toggle + OAuth provider mutex (Drive|OneDrive) + path + Browse….
// Diagnostics (ExplorationProfilingMenu) opens via callback from OptionsMenu.
class ExtrasMenu : public Pane {
public:
  explicit ExtrasMenu(std::function<void()> openDiagnostics = {});
  ~ExtrasMenu() override;

  void show() override;
  void update(float dt) override;
  bool sendEvent(InputEvent const& event) override;

private:
  enum class ThreadingChoice {
    None,
    PerformanceMode,
    SectorWorkers,
    RegionalSim,
    NpcShadowWorkers,
    LogicalWindowSize
  };

  void syncGuiFromConf();
  void updateSyncCloudControlsEnabled();
  void updateOAuthAccountLabel();
  void applyLogoOverwrite(bool enabled);
  void applyControllerInput(bool enabled);
  void applyChatCommandAutocomplete(bool enabled);
  void applySaveIndicator(bool enabled);
  void applySyncCloud(bool enabled);
  void writeWorldThreading(JsonObject const& threading);
  Json worldThreadingJson() const;
  void applyPerformanceMode(String const& mode);
  void applySectorWorkers(unsigned workers);
  void applyLogicalWindowPreview(bool enabled);
  void applyRegionalSim(String const& mode);
  void applyThreadingBool(String const& key, bool enabled);
  void applyNpcShadowWorkers(unsigned workers);
  void applyLogicalWindowSize(unsigned size);
  void applyThreadingResetDefaults();
  void openThreadingChoice(ThreadingChoice choice);
  void closeChoiceMenu();
  void closePerformanceModeList();
  void togglePerformanceModeList();
  void pickPerformanceMode(String const& mode);
  void populateChoiceMenu(StringList const& options, String const& current);
  void applyChoiceValue(String const& value);
  void setChoiceButtonText(ButtonWidgetPtr const& button, String const& value);
  String performanceModeLabel(String const& mode) const;
  void selectOAuthProvider(CloudOAuthProvider provider, bool enabled);
  void browseSyncCloudPath();
  void linkCloudFolder();
  void applySyncCloudSidecar();
  void onSyncCloudPathEdited();
  // E8-P0-4+ — pre-Apply status from detectExistingSave (Browse / path-edit).
  void refreshSyncCloudDetectStatus(String const& path, bool hadLink);
  void clearStagedRemoteFolderLink();
  // E8-SCI — conflict + integrity check (download→temp→compare→ask).
  void checkSyncCloudIntegrity();
  void resolveSyncConflictLocal();
  void resolveSyncConflictCloud();
  void resolveSyncConflictIgnore();
  void setSyncConflictVisible(bool visible);
  String localSyncStoragePath() const;
  void beginResetConfirm();
  void cancelResetConfirm();
  void confirmResetExtras();
  void setResetConfirmVisible(bool visible);

  CloudOAuthProvider activeProviderFromGui() const;
  String bootSearchDirectory() const;
  String defaultRemoteFolderName() const;

  std::function<void()> m_openDiagnostics;

  ButtonWidgetPtr m_logoOverwriteButton;
  ButtonWidgetPtr m_controllerInputButton;
  ButtonWidgetPtr m_chatCommandAutocompleteButton;
  ButtonWidgetPtr m_saveIndicatorButton;
  ButtonWidgetPtr m_performanceModeButton;
  WidgetPtr m_performanceModeList;
  ButtonWidgetPtr m_sectorWorkersButton;
  ButtonWidgetPtr m_regionalSimButton;
  ButtonWidgetPtr m_wiringAdmissionButton;
  ButtonWidgetPtr m_wiringRegionStepHandoffButton;
  ButtonWidgetPtr m_wiringRegionStepAsyncBarrierButton;
  ButtonWidgetPtr m_wiringOwnerPhaseABButton;
  ButtonWidgetPtr m_wiringResidualSectorOwnedButton;
  ButtonWidgetPtr m_regionShadowButton;
  ButtonWidgetPtr m_regionOwnerThreadMetricsButton;
  ButtonWidgetPtr m_npcShadowWorkersButton;
  ButtonWidgetPtr m_logicalWindowSizeButton;
  ButtonWidgetPtr m_logicalWindowPreviewButton;
  ButtonWidgetPtr m_syncCloudButton;
  ButtonWidgetPtr m_oauthGoogleDriveButton;
  ButtonWidgetPtr m_oauthOneDriveButton;
  LabelWidgetPtr m_oauthAccountLabel;
  TextBoxWidgetPtr m_syncCloudPathBox;
  ButtonWidgetPtr m_browseSyncCloudButton;
  ButtonWidgetPtr m_linkCloudFolderButton;
  ButtonWidgetPtr m_applySyncCloudButton;
  ButtonWidgetPtr m_checkSyncCloudButton;
  LabelWidgetPtr m_syncCloudStatusLabel;
  LabelWidgetPtr m_syncConflictLabel;
  ButtonWidgetPtr m_syncConflictLocalButton;
  ButtonWidgetPtr m_syncConflictCloudButton;
  ButtonWidgetPtr m_syncConflictIgnoreButton;
  ButtonWidgetPtr m_showDiagnosticsButton;
  ButtonWidgetPtr m_resetExtrasButton;
  ButtonWidgetPtr m_confirmResetButton;
  ButtonWidgetPtr m_cancelResetButton;
  LabelWidgetPtr m_resetConfirmLabel;
  WidgetPtr m_choiceMenu;
  LabelWidgetPtr m_choiceTitle;
  ListWidgetPtr m_choiceList;
  ThreadingChoice m_openChoice = ThreadingChoice::None;

  bool m_browseDialogOpen = false;
  // Guards async SDL folder-dialog callback if this pane is destroyed mid-pick.
  shared_ptr<bool> m_browseAlive = make_shared<bool>(true);
  CloudSyncIntegritySession m_sciSession;
};

}
