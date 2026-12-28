#include "StarOptionsMenu.hpp"
#include "StarRoot.hpp"
#include "StarGuiReader.hpp"
#include "StarLexicalCast.hpp"
#include "StarJsonExtra.hpp"
#include "StarSliderBar.hpp"
#include "StarLabelWidget.hpp"
#include "StarAssets.hpp"
#include "StarKeybindingsMenu.hpp"
#include "StarVoiceSettingsMenu.hpp"
#include "StarBindingsMenu.hpp"
#include "StarGraphicsMenu.hpp"
#include "StarExplorationProfilingMenu.hpp"
#include "StarExtrasMenu.hpp"
#include "StarHumanoid.hpp"

namespace Star {

namespace {
template <typename WidgetType>
shared_ptr<WidgetType> requiredOptionWidget(OptionsMenu* pane, String const& name) {
  auto widget = pane->fetchChild<WidgetType>(name);
  if (!widget)
    throw WidgetParserException::format("Options menu requires widget '{}' with the expected type", name);
  return widget;
}
}

OptionsMenu::OptionsMenu(PaneManager* manager, UniverseClientPtr client)
  : m_sfxRange(0, 100), m_musicRange(0, 100), m_paneManager(manager) {
  auto root = Root::singletonPtr();
  auto assets = root->assets();

  GuiReader reader;

  reader.registerCallback("instrumentSlider", [=](Widget*) {
    updateInstrumentVol();
    });
  reader.registerCallback("sfxSlider", [=](Widget*) {
      updateSFXVol();
    });
  reader.registerCallback("musicSlider", [=](Widget*) {
      updateMusicVol();
    });
  reader.registerCallback("acceptButton", [=](Widget*) {
      for (auto k : ConfigKeys)
        root->configuration()->set(k, m_localChanges.get(k));

      dismiss();
    });
  reader.registerCallback("tutorialMessagesCheckbox", [=](Widget*) {
      updateTutorialMessages();
    });
  reader.registerCallback("clientIPJoinableCheckbox", [=](Widget*) {
      updateClientIPJoinable();
    });
  reader.registerCallback("clientP2PJoinableCheckbox", [=](Widget*) {
      updateClientP2PJoinable();
    });
  reader.registerCallback("allowAssetsMismatchCheckbox", [=](Widget*) {
      updateAllowAssetsMismatch();
    });
  reader.registerCallback("headRotationCheckbox", [=](Widget*) {
      updateHeadRotation();
    });
  reader.registerCallback("backButton", [=](Widget*) {
      dismiss();
    });
  reader.registerCallback("showKeybindings", [=](Widget*) {
      displayControls();
    });
  reader.registerCallback("showVoiceSettings", [=](Widget*) {
      displayVoiceSettings();
    });
  reader.registerCallback("showVoicePlayers", [=](Widget*) {

    });
  reader.registerCallback("showModBindings", [=](Widget*) {
      displayModBindings();
    });
  reader.registerCallback("showGraphics", [=](Widget*) {
      displayGraphics();
    });
  reader.registerCallback("showDiagnostics", [=](Widget*) {
      displayDiagnostics();
    });
  reader.registerCallback("showExtras", [=](Widget*) {
      displayExtras();
    });

  Logger::info("[OptionsMenu] loading layout");
  Json config = assets->json("/interface/optionsmenu/optionsmenu.config");

  reader.construct(config.get("paneLayout"), this);
  Logger::info("[OptionsMenu] layout constructed");

  m_instrumentSlider = requiredOptionWidget<SliderBarWidget>(this, "instrumentSlider");
  m_sfxSlider = requiredOptionWidget<SliderBarWidget>(this, "sfxSlider");
  m_musicSlider = requiredOptionWidget<SliderBarWidget>(this, "musicSlider");
  m_tutorialMessagesButton = requiredOptionWidget<ButtonWidget>(this, "tutorialMessagesCheckbox");
  m_clientIPJoinableButton = requiredOptionWidget<ButtonWidget>(this, "clientIPJoinableCheckbox");
  m_clientP2PJoinableButton = requiredOptionWidget<ButtonWidget>(this, "clientP2PJoinableCheckbox");
  m_allowAssetsMismatchButton = requiredOptionWidget<ButtonWidget>(this, "allowAssetsMismatchCheckbox");
  m_headRotationButton = requiredOptionWidget<ButtonWidget>(this, "headRotationCheckbox");

  m_instrumentLabel = requiredOptionWidget<LabelWidget>(this, "instrumentValueLabel");
  m_sfxLabel = requiredOptionWidget<LabelWidget>(this, "sfxValueLabel");
  m_musicLabel = requiredOptionWidget<LabelWidget>(this, "musicValueLabel");
  m_p2pJoinableLabel = requiredOptionWidget<LabelWidget>(this, "clientP2PJoinableLabel");
  Logger::info("[OptionsMenu] controls resolved");

  m_instrumentSlider->setRange(m_sfxRange, assets->json("/interface/optionsmenu/optionsmenu.config:sfxDelta").toInt());
  m_sfxSlider->setRange(m_sfxRange, assets->json("/interface/optionsmenu/optionsmenu.config:sfxDelta").toInt());
  m_musicSlider->setRange(m_musicRange, assets->json("/interface/optionsmenu/optionsmenu.config:musicDelta").toInt());
  Logger::info("[OptionsMenu] sliders configured");

  Logger::info("[OptionsMenu] creating voice settings");
  m_voiceSettingsMenu = make_shared<VoiceSettingsMenu>(assets->json(config.getString("voiceSettingsPanePath", "/interface/opensb/voicechat/voicechat.config")));
  Logger::info("[OptionsMenu] creating mod bindings");
  m_modBindingsMenu = make_shared<BindingsMenu>(assets->json(config.getString("bindingsPanePath", "/interface/opensb/bindings/bindings.config")));
  Logger::info("[OptionsMenu] creating keybindings");
  m_keybindingsMenu = make_shared<KeybindingsMenu>();
  Logger::info("[OptionsMenu] creating graphics menu");
  m_graphicsMenu = make_shared<GraphicsMenu>(manager,client);

  initConfig();
  Logger::info("[OptionsMenu] ready");
}

void OptionsMenu::show() {
  initConfig();
  syncGuiToConf();

  Pane::show();
}

void OptionsMenu::toggleFullscreen() {
  m_graphicsMenu->toggleFullscreen();

  syncGuiToConf();
}

StringList const OptionsMenu::ConfigKeys = {
  "instrumentVol",
  "sfxVol",
  "musicVol",
  "tutorialMessages",
  "clientIPJoinable",
  "clientP2PJoinable",
  "allowAssetsMismatch",
  "humanoidHeadRotation"
};

void OptionsMenu::initConfig() {
  auto configuration = Root::singleton().configuration();

  for (auto k : ConfigKeys) {
    m_origConfig[k] = configuration->get(k);
    m_localChanges[k] = configuration->get(k);
  }
}

void OptionsMenu::updateInstrumentVol() {
  m_localChanges.set("instrumentVol", m_instrumentSlider->val());
  Root::singleton().configuration()->set("instrumentVol", m_instrumentSlider->val());
  m_instrumentLabel->setText(toString(m_instrumentSlider->val()));
}

void OptionsMenu::updateSFXVol() {
  m_localChanges.set("sfxVol", m_sfxSlider->val());
  Root::singleton().configuration()->set("sfxVol", m_sfxSlider->val());
  m_sfxLabel->setText(toString(m_sfxSlider->val()));
}

void OptionsMenu::updateMusicVol() {
  m_localChanges.set("musicVol", {m_musicSlider->val()});
  Root::singleton().configuration()->set("musicVol", m_musicSlider->val());
  m_musicLabel->setText(toString(m_musicSlider->val()));
}


void OptionsMenu::updateTutorialMessages() {
  m_localChanges.set("tutorialMessages", m_tutorialMessagesButton->isChecked());
  Root::singleton().configuration()->set("tutorialMessages", m_tutorialMessagesButton->isChecked());
}

void OptionsMenu::updateClientIPJoinable() {
  m_localChanges.set("clientIPJoinable", m_clientIPJoinableButton->isChecked());
  Root::singleton().configuration()->set("clientIPJoinable", m_clientIPJoinableButton->isChecked());
}

void OptionsMenu::updateClientP2PJoinable() {
  m_localChanges.set("clientP2PJoinable", m_clientP2PJoinableButton->isChecked());
  Root::singleton().configuration()->set("clientP2PJoinable", m_clientP2PJoinableButton->isChecked());
}

void OptionsMenu::updateAllowAssetsMismatch() {
  m_localChanges.set("allowAssetsMismatch", m_allowAssetsMismatchButton->isChecked());
  Root::singleton().configuration()->set("allowAssetsMismatch", m_allowAssetsMismatchButton->isChecked());
}

void OptionsMenu::updateHeadRotation() {
  m_localChanges.set("humanoidHeadRotation", m_headRotationButton->isChecked());
  Root::singleton().configuration()->set("humanoidHeadRotation", m_headRotationButton->isChecked());
  Humanoid::globalHeadRotation() = m_headRotationButton->isChecked();
}

void OptionsMenu::syncGuiToConf() {
  m_instrumentSlider->setVal(m_localChanges.get("instrumentVol").toInt(), false);
  m_instrumentLabel->setText(toString(m_instrumentSlider->val()));

  m_sfxSlider->setVal(m_localChanges.get("sfxVol").toInt(), false);
  m_sfxLabel->setText(toString(m_sfxSlider->val()));

  m_musicSlider->setVal(m_localChanges.get("musicVol").toInt(), false);
  m_musicLabel->setText(toString(m_musicSlider->val()));

  m_tutorialMessagesButton->setChecked(m_localChanges.get("tutorialMessages").toBool());
  m_clientIPJoinableButton->setChecked(m_localChanges.get("clientIPJoinable").toBool());
  m_clientP2PJoinableButton->setChecked(m_localChanges.get("clientP2PJoinable").toBool());
  m_allowAssetsMismatchButton->setChecked(m_localChanges.get("allowAssetsMismatch").toBool());
  m_headRotationButton->setChecked(m_localChanges.get("humanoidHeadRotation").optBool().value(true));

  auto appController = GuiContext::singleton().applicationController();
  if (!appController->p2pNetworkingService()) {
    m_p2pJoinableLabel->setColor(Color::DarkGray);
    m_clientP2PJoinableButton->setEnabled(false);
    m_clientP2PJoinableButton->setChecked(false);
  }
}

void OptionsMenu::displayControls() {
  m_paneManager->displayPane(PaneLayer::ModalWindow, m_keybindingsMenu);
}

void OptionsMenu::displayVoiceSettings() {
  m_paneManager->displayPane(PaneLayer::ModalWindow, m_voiceSettingsMenu);
}

void OptionsMenu::displayModBindings() {
  m_paneManager->displayPane(PaneLayer::ModalWindow, m_modBindingsMenu);
}

void OptionsMenu::displayGraphics() {
  m_paneManager->displayPane(PaneLayer::ModalWindow, m_graphicsMenu);
}

void OptionsMenu::displayDiagnostics() {
  // Diagnostics are optional and can allocate several controls. Construct
  // them only when requested so the regular Options pane stays independent
  // from diagnostic UI assets and configuration.
  if (!m_explorationProfilingMenu)
    m_explorationProfilingMenu = make_shared<ExplorationProfilingMenu>();
  m_paneManager->displayPane(PaneLayer::ModalWindow, m_explorationProfilingMenu);
}

void OptionsMenu::displayExtras() {
  if (!m_extrasMenu)
    m_extrasMenu = make_shared<ExtrasMenu>([this]() { displayDiagnostics(); });

  // Options stays displayed in the pane manager, only hidden, so closing
  // Extras returns to it and the title screen does not leave its Options state.
  float hiddenAtScale = context()->interfaceScale();
  m_paneManager->displayPane(PaneLayer::ModalWindow, m_extrasMenu, [this, hiddenAtScale](PanePtr const&) {
      if (!isDisplayed())
        return;
      // The pane manager does not reposition hidden panes when the scale changes.
      if (anchor() == PaneAnchor::None && context()->interfaceScale() != hiddenAtScale)
        setPosition((Vec2I(context()->windowInterfaceSize()) - size()) / 2 + centerOffset());
      Pane::show();
    });
  hide();
}

bool OptionsMenu::agentOpenChild(String const& childName) {
  String n = childName.trim();
  if (n.equalsIgnoreCase("GraphicsMenu") || n.equalsIgnoreCase("Graphics")) {
    displayGraphics();
    return true;
  }
  if (n.equalsIgnoreCase("KeybindingsMenu") || n.equalsIgnoreCase("Keybindings") || n.equalsIgnoreCase("Controls")) {
    displayControls();
    return true;
  }
  if (n.equalsIgnoreCase("VoiceSettingsMenu") || n.equalsIgnoreCase("Voice")) {
    displayVoiceSettings();
    return true;
  }
  if (n.equalsIgnoreCase("BindingsMenu") || n.equalsIgnoreCase("ModBindings") || n.equalsIgnoreCase("Bindings")) {
    displayModBindings();
    return true;
  }
  if (n.equalsIgnoreCase("ExplorationProfilingMenu") || n.equalsIgnoreCase("Diagnostics")
      || n.equalsIgnoreCase("ExplorationProfiling")) {
    displayDiagnostics();
    return true;
  }
  if (n.equalsIgnoreCase("ExtrasMenu") || n.equalsIgnoreCase("Extras")) {
    displayExtras();
    return true;
  }
  if (n.equalsIgnoreCase("ShadersMenu") || n.equalsIgnoreCase("Shaders")) {
    displayGraphics();
    if (m_graphicsMenu)
      m_graphicsMenu->displayShaders();
    return (bool)m_graphicsMenu;
  }
  return false;
}

bool OptionsMenu::agentDismissChild(String const& childName) {
  if (auto pane = agentChildPane(childName)) {
    if (m_paneManager->isDisplayed(pane)) {
      m_paneManager->dismissPane(pane);
      return true;
    }
  }
  return false;
}

bool OptionsMenu::agentChildDisplayed(String const& childName) const {
  if (auto pane = agentChildPane(childName))
    return m_paneManager->isDisplayed(pane);
  return false;
}

PanePtr OptionsMenu::agentChildPane(String const& childName) const {
  String n = childName.trim();
  if (n.equalsIgnoreCase("GraphicsMenu") || n.equalsIgnoreCase("Graphics"))
    return m_graphicsMenu;
  if (n.equalsIgnoreCase("KeybindingsMenu") || n.equalsIgnoreCase("Keybindings") || n.equalsIgnoreCase("Controls"))
    return m_keybindingsMenu;
  if (n.equalsIgnoreCase("VoiceSettingsMenu") || n.equalsIgnoreCase("Voice"))
    return m_voiceSettingsMenu;
  if (n.equalsIgnoreCase("BindingsMenu") || n.equalsIgnoreCase("ModBindings") || n.equalsIgnoreCase("Bindings"))
    return m_modBindingsMenu;
  if (n.equalsIgnoreCase("ExplorationProfilingMenu") || n.equalsIgnoreCase("Diagnostics")
      || n.equalsIgnoreCase("ExplorationProfiling"))
    return m_explorationProfilingMenu;
  if (n.equalsIgnoreCase("ExtrasMenu") || n.equalsIgnoreCase("Extras"))
    return m_extrasMenu;
  if (n.equalsIgnoreCase("ShadersMenu") || n.equalsIgnoreCase("Shaders")) {
    if (m_graphicsMenu)
      return m_graphicsMenu->shadersMenu();
    return {};
  }
  return {};
}

}
