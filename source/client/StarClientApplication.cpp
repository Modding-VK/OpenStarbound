#include "StarClientApplication.hpp"
#include "StarTrace.hpp"
#include "StarConfiguration.hpp"
#include "StarJsonExtra.hpp"
#include "StarFile.hpp"
#include "StarEncode.hpp"
#include "StarLogging.hpp"
#include "StarJsonExtra.hpp"
#include "StarRoot.hpp"
#include "StarVersionOptionParser.hpp"
#include "StarPlayer.hpp"
#include "StarPlayerStorage.hpp"
#include "StarPlayerLog.hpp"
#include "StarAssets.hpp"
#include "StarWorldTemplate.hpp"
#include "StarWorldClient.hpp"
#include "StarRootLoader.hpp"
#include "StarStateFile.hpp"
#include "StarInput.hpp"
#include "StarGamepadExtra.hpp"
#include "StarPlayerInventory.hpp"
#include "StarInventoryTypes.hpp"
#include "StarMathCommon.hpp"
#include "StarVoice.hpp"
#include "StarCurve25519.hpp"
#include "StarInterpolation.hpp"

#include "StarUniverseClientLuaBindings.hpp"
#include "StarCameraLuaBindings.hpp"
#include "StarCelestialLuaBindings.hpp"
#include "StarClipboardLuaBindings.hpp"
#include "StarInputLuaBindings.hpp"
#include "StarInterfaceLuaBindings.hpp"
#include "StarRenderingLuaBindings.hpp"
#include "StarTeamClientLuaBindings.hpp"
#include "StarLuaHttpBindings.hpp"
#include "StarVoiceLuaBindings.hpp"
#include "StarHttpTrustDialog.hpp"
#include "StarMainInterfaceTypes.hpp"
#include "StarMainInterface.hpp"
#include "StarChat.hpp"
#include "StarAgentUi.hpp"
#include "StarImage.hpp"
#include "StarBuffer.hpp"
#include "StarApplication.hpp"
#include "StarWarping.hpp"
#include "StarMaterialDatabase.hpp"
#include "StarTileModification.hpp"
#include "StarLiquidsDatabase.hpp"
#include "StarPlayerTypes.hpp"
#include "StarItem.hpp"
#include "StarInteractiveEntity.hpp"
#include "StarEntity.hpp"
#include "StarSectorHeatMapExtra.hpp"
#include "StarChatTypes.hpp"
#include "StarWorldPerformance.hpp"
#include "StarTileDamage.hpp"
#include "StarWorldParameters.hpp"
#include "StarTime.hpp"
#include "StarDamageBarEntity.hpp"
#include "StarDamageTypes.hpp"
#include "StarQuestManager.hpp"
#include "StarQuests.hpp"
#include "StarItemDrop.hpp"
#include "StarStatusTypes.hpp"
#include "StarBiomeTypes.hpp"
#include "StarDamage.hpp"
#include "StarStatusController.hpp"
#include "StarVehicle.hpp"
#include "StarWarpTargetEntity.hpp"
#include "StarLoungingEntities.hpp"
#include "StarPlayerUniverseMap.hpp"
#include "StarMerchantInterface.hpp"
#include "StarCraftingInterface.hpp"
#include "StarContainerInterface.hpp"
#include "StarContainerInteractor.hpp"
#include "StarContainerEntity.hpp"
#include "StarInventoryTypes.hpp"
#include "StarModsMenu.hpp"
#include "StarPlayerTech.hpp"
#include "StarTechDatabase.hpp"

#include "imgui.h"
#include "imgui_freetype.h"

#if defined STAR_SYSTEM_WINDOWS
#include <windows.h>
// graphics driver is told by these exports to default to the dedicated GPU
extern "C" __declspec(dllexport) DWORD NvOptimusEnablement = 1;
extern "C" __declspec(dllexport) DWORD AmdPowerXpressRequestHighPerformance = 1;

// https://docs.kicad.org/doxygen/windows_2app_8cpp_source.html L45
extern "C" __declspec(dllexport) void NoHotPatch() { return; }
#endif 

namespace Star {

Json const AdditionalAssetsSettings = Json::parseJson(R"JSON(
    {
      "missingImage" : "/assetmissing.png",
      "missingAudio" : "/assetmissing.wav"
    }
  )JSON");

Json const AdditionalDefaultConfiguration = Json::parseJson(R"JSON(
    {
      "configurationVersion" : {
        "client" : 8
      },

      "allowAssetsMismatch" : false,
      "vsync" : true,
      "limitTextureAtlasSize" : false,
      "useMultiTexturing" : true,
      "audioChannelSeparation" : [-25, 25],

      "sfxVol" : 100,
      "instrumentVol" : 100,
      "musicVol" : 70,
      "hardwareCursor" : true,
      "windowedResolution" : [1000, 600],
      "fullscreenResolution" : [1920, 1080],
      "fullscreen" : false,
      "borderless" : false,
      "maximized" : true,
      "antiAliasing" : false,
      "hdr": true,
      "zoomLevel" : 3.0,
      "cameraSpeedFactor" : 1.0,
      "interfaceScale" : 0,
      "speechBubbles" : true,

      "title" : {
        "multiPlayerAddress" : "",
        "multiPlayerPort" : "",
        "multiPlayerAccount" : "",
        "multiPlayerForceLegacy" : false
      },

      "bindings" : {
        "PlayerUp" :  [ { "type" : "key", "value" : "W", "mods" : [] } ],
        "PlayerDown" :  [ { "type" : "key", "value" : "S", "mods" : [] } ],
        "PlayerLeft" :  [ { "type" : "key", "value" : "A", "mods" : [] } ],
        "PlayerRight" :  [ { "type" : "key", "value" : "D", "mods" : [] } ],
        "PlayerJump" :  [ { "type" : "key", "value" : "Space", "mods" : [] } ],
        "PlayerDropItem" :  [ { "type" : "key", "value" : "Q", "mods" : [] } ],
        "PlayerInteract" :  [ { "type" : "key", "value" : "E", "mods" : [] } ],
        "PlayerShifting" :  [ { "type" : "key", "value" : "RShift", "mods" : [] }, { "type" : "key", "value" : "LShift", "mods" : [] } ],
        "PlayerTechAction1" :  [ { "type" : "key", "value" : "F", "mods" : [] } ],
        "PlayerTechAction2" :  [],
        "PlayerTechAction3" :  [],
        "EmoteBlabbering" :  [ { "type" : "key", "value" : "Right", "mods" : ["LCtrl", "LShift"] } ],
        "EmoteShouting" :  [ { "type" : "key", "value" : "Up", "mods" : ["LCtrl", "LAlt"] } ],
        "EmoteHappy" :  [ { "type" : "key", "value" : "Up", "mods" : [] } ],
        "EmoteSad" :  [ { "type" : "key", "value" : "Down", "mods" : [] } ],
        "EmoteNeutral" :  [ { "type" : "key", "value" : "Left", "mods" : [] } ],
        "EmoteLaugh" :  [ { "type" : "key", "value" : "Left", "mods" : [ "LCtrl" ] } ],
        "EmoteAnnoyed" :  [ { "type" : "key", "value" : "Right", "mods" : [] } ],
        "EmoteOh" :  [ { "type" : "key", "value" : "Right", "mods" : [ "LCtrl" ] } ],
        "EmoteOooh" :  [ { "type" : "key", "value" : "Down", "mods" : [ "LCtrl" ] } ],
        "EmoteBlink" :  [ { "type" : "key", "value" : "Up", "mods" : [ "LCtrl" ] } ],
        "EmoteWink" :  [ { "type" : "key", "value" : "Up", "mods" : ["LCtrl", "LShift"] } ],
        "EmoteEat" :  [ { "type" : "key", "value" : "Down", "mods" : ["LCtrl", "LShift"] } ],
        "EmoteSleep" :  [ { "type" : "key", "value" : "Left", "mods" : ["LCtrl", "LShift"] } ],
        "ShowLabels" :  [ { "type" : "key", "value" : "RAlt", "mods" : [] }, { "type" : "key", "value" : "LAlt", "mods" : [] } ],
        "CameraShift" :  [ { "type" : "key", "value" : "RCtrl", "mods" : [] }, { "type" : "key", "value" : "LCtrl", "mods" : [] } ],
        "TitleBack" :  [ { "type" : "key", "value" : "Esc", "mods" : [] } ],
        "CinematicSkip" :  [ { "type" : "key", "value" : "Esc", "mods" : [] } ],
        "CinematicNext" :  [ { "type" : "key", "value" : "Right", "mods" : [] }, { "type" : "key", "value" : "Return", "mods" : [] } ],
        "GuiClose" :  [ { "type" : "key", "value" : "Esc", "mods" : [] } ],
        "GuiShifting" :  [ { "type" : "key", "value" : "RShift", "mods" : [] }, { "type" : "key", "value" : "LShift", "mods" : [] } ],
        "KeybindingCancel" :  [ { "type" : "key", "value" : "Esc", "mods" : [] } ],
        "KeybindingClear" :  [ { "type" : "key", "value" : "Del", "mods" : [] }, { "type" : "key", "value" : "Backspace", "mods" : [] } ],
        "ChatPageUp" :  [ { "type" : "key", "value" : "PageUp", "mods" : [] } ],
        "ChatPageDown" :  [ { "type" : "key", "value" : "PageDown", "mods" : [] } ],
        "ChatPreviousLine" :  [ { "type" : "key", "value" : "Up", "mods" : [] } ],
        "ChatNextLine" :  [ { "type" : "key", "value" : "Down", "mods" : [] } ],
        "ChatSendLine" :  [ { "type" : "key", "value" : "Return", "mods" : [] } ],
        "ChatBegin" :  [ { "type" : "key", "value" : "Return", "mods" : [] } ],
        "ChatBeginCommand" :  [ { "type" : "key", "value" : "/", "mods" : [] } ],
        "ChatStop" :  [ { "type" : "key", "value" : "Esc", "mods" : [] } ],
        "InterfaceHideHud" :  [ { "type" : "key", "value" : "F1", "mods" : [] } ],
        "InterfaceChangeBarGroup" :  [ { "type" : "key", "value" : "X", "mods" : [] } ],
        "InterfaceDeselectHands" :  [ { "type" : "key", "value" : "Z", "mods" : [] } ],
        "InterfaceBar1" :  [ { "type" : "key", "value" : "1", "mods" : [] } ],
        "InterfaceBar2" :  [ { "type" : "key", "value" : "2", "mods" : [] } ],
        "InterfaceBar3" :  [ { "type" : "key", "value" : "3", "mods" : [] } ],
        "InterfaceBar4" :  [ { "type" : "key", "value" : "4", "mods" : [] } ],
        "InterfaceBar5" :  [ { "type" : "key", "value" : "5", "mods" : [] } ],
        "InterfaceBar6" :  [ { "type" : "key", "value" : "6", "mods" : [] } ],
        "InterfaceBar7" :  [],
        "InterfaceBar8" :  [],
        "InterfaceBar9" :  [],
        "InterfaceBar10" :  [],
        "EssentialBar1" :  [ { "type" : "key", "value" : "R", "mods" : [] } ],
        "EssentialBar2" :  [ { "type" : "key", "value" : "T", "mods" : [] } ],
        "EssentialBar3" :  [ { "type" : "key", "value" : "Y", "mods" : [] } ],
        "EssentialBar4" :  [ { "type" : "key", "value" : "N", "mods" : [] } ],
        "InterfaceRepeatCommand" :  [ { "type" : "key", "value" : "P", "mods" : [] } ],
        "InterfaceToggleFullscreen" :  [ { "type" : "key", "value" : "F11", "mods" : [] } ],
        "InterfaceReload" :  [],
        "InterfaceEscapeMenu" :  [ { "type" : "key", "value" : "Esc", "mods" : [] } ],
        "InterfaceInventory" :  [ { "type" : "key", "value" : "I", "mods" : [] } ],
        "InterfaceCodex" :  [ { "type" : "key", "value" : "L", "mods" : [] } ],
        "InterfaceQuest" :  [ { "type" : "key", "value" : "J", "mods" : [] } ],
        "InterfaceCrafting" :  [ { "type" : "key", "value" : "C", "mods" : [] } ]
      }
    }
  )JSON");

void ClientApplication::startup(StringList const& cmdLineArgs) {
  RootLoader rootLoader({AdditionalAssetsSettings, AdditionalDefaultConfiguration, String("starbound.log"), LogLevel::Info, false, String("starbound.config")});
  rootLoader.setVersionName("Client");  
  m_root = rootLoader.initOrDie(cmdLineArgs).first;
  Logger::info("{}", rootLoader.getVersionString());
  #ifdef __clang__
  Logger::info("Compiled with Clang {}", __clang_version__);
  #endif
}

void ClientApplication::shutdown() {
  // Clear HTTP trust request callback
  LuaBindings::clearHttpTrustRequestCallback();

  m_mainInterface.reset();

  if (m_universeClient)
    m_universeClient->disconnect();

  if (m_universeServer) {
    m_universeServer->stop();
    m_universeServer->join();
    m_universeServer.reset();
  }

  if (m_statistics) {
    m_statistics->writeStatistics();
    m_statistics.reset();
  }

  m_universeClient.reset();
  m_statistics.reset();
}

void ClientApplication::applicationInit(ApplicationControllerPtr appController) {
  Application::applicationInit(appController);

  appController->setCursorVisible(true);

  auto configuration = m_root->configuration();
  bool vsync = configuration->get("vsync").toBool();
  Vec2U windowedSize = jsonToVec2U(configuration->get("windowedResolution"));
  Vec2U fullscreenSize = jsonToVec2U(configuration->get("fullscreenResolution"));
  bool fullscreen = configuration->get("fullscreen").toBool();
  bool borderless = configuration->get("borderless").toBool();
  bool maximized = configuration->get("maximized").toBool();
  // Extra 5 / OSB baseline: controllerInput is the preference; play + HUD Extra
  // require a connected gamepad as well (see GamepadExtra::active()).
  // Missing key defaults ON (HybridDeck preference); Options→Extras + /gamepad toggle.
  GamepadExtra::clearConnectedDevices();
  GamepadExtra::setEnabled(configuration->get("controllerInput").optBool().value(true));
  // G-T4 UX C: Assist = PlaceSurface; PreferSolid separate (defaults OFF; Assist ¬implies PreferSolid).
  GamepadExtra::setAimSmartAssist(configuration->get("controllerAimSmartAssist").optBool().value(false));
  GamepadExtra::setAimSmartPreferSolid(configuration->get("controllerAimSmartPreferSolid").optBool().value(false));
  m_controllerInput = GamepadExtra::active();

  #ifdef STAR_SYSTEM_WINDOWS
    appController->setBorderlessWorkaround(configuration->get("borderlessWorkaround", true).toBool());
  #endif

  if (fullscreen)
    appController->setFullscreenWindow(fullscreenSize);
  else if (borderless)
    appController->setBorderlessWindow();
  else if (maximized)
    appController->setMaximizedWindow();
  else
    appController->setNormalWindow(windowedSize);

  float updateRate = 1.0f / GlobalTimestep;
  if (auto jUpdateRate = configuration->get("updateRate")) {
    updateRate = jUpdateRate.toFloat();
    GlobalTimestep = 1.0f / updateRate;
  }

  if (auto jServerUpdateRate = configuration->get("serverUpdateRate"))
    ServerGlobalTimestep = 1.0f / jServerUpdateRate.toFloat();

  appController->setTargetUpdateRate(updateRate);
  appController->setVSyncEnabled(vsync);
  appController->setCursorHardware(configuration->get("hardwareCursor").optBool().value(true));

  // Must be called before anything that can invoke an asset load.
  loadMods();
  
  AudioFormat audioFormat = appController->enableAudio();
  m_mainMixer = make_shared<MainMixer>(audioFormat.sampleRate, audioFormat.channels);
  m_mainMixer->setVolume(0.5);
  
  m_worldPainter = make_shared<WorldPainter>();
  m_guiContext = make_shared<GuiContext>(m_mainMixer->mixer(), appController);
  m_input = make_shared<Input>();
  m_voice = make_shared<Voice>(appController);  

  auto assets = m_root->assets();

  {
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    m_immediateFont = *assets->bytes("/hobo.ttf");
    ImFontConfig config{};
    config.FontDataOwnedByAtlas = false;
    config.FontLoaderFlags = ImGuiFreeTypeLoaderFlags_ForceAutoHint;
    io.Fonts->AddFontFromMemoryTTF(m_immediateFont.ptr(), m_immediateFont.size(),
      16, &config, io.Fonts->GetGlyphRangesDefault());
  }

  m_minInterfaceScale = assets->json("/interface.config:minInterfaceScale").toFloat();
  m_maxInterfaceScale = assets->json("/interface.config:maxInterfaceScale").toFloat();
  m_crossoverRes = jsonToVec2F(assets->json("/interface.config:interfaceCrossoverRes"));
  
  appController->setApplicationTitle(assets->json("/client.config:windowTitle").toString());
  appController->setMaxFrameSkip(assets->json("/client.config:maxFrameSkip").toUInt());
  appController->setUpdateTrackWindow(assets->json("/client.config:updateTrackWindow").toFloat());
  
  if (auto jVoice = configuration->get("voice"))
    m_voice->loadJson(jVoice.toObject(), true);

  m_voice->init();
  m_voice->setLocalSpeaker(0);
}

void ClientApplication::renderInit(RendererPtr renderer) {
  Application::renderInit(renderer);
  renderReload();
  m_root->registerReloadListener(m_reloadListener = make_shared<CallbackListener>([this]() { renderReload(); }));

  if (m_root->configuration()->get("limitTextureAtlasSize").optBool().value(false))
    renderer->setSizeLimitEnabled(true);

  renderer->setMultiTexturingEnabled(m_root->configuration()->get("useMultiTexturing").optBool().value(true));

  m_guiContext->renderInit(renderer);

  m_cinematicOverlay = make_shared<Cinematic>();
  m_errorScreen = make_shared<ErrorScreen>();

  if (m_titleScreen)
    m_titleScreen->renderInit(renderer);
  if (m_worldPainter)
    m_worldPainter->renderInit(renderer);

  #ifdef STAR_ENABLE_STEAM_INTEGRATION
  #ifdef STAR_SYSTEM_LINUX
  if (g_steamIsFlatpak) {
    auto config = m_root->configuration();
    if (!config->get("steamFlatpakWarningShown").optBool().value()) {
      config->set("steamFlatpakWarningShown", true);
      m_errorScreen->setMessage(m_root->assets()->json("/interface.config:steamFlatpakWarning").toString());
      changeState(MainAppState::SteamFlatpakWarning);
      return;
    }
  }
  #endif
  #endif

  changeState(MainAppState::Mods);
}

void ClientApplication::windowChanged(WindowMode windowMode, Vec2U screenSize) {
  auto config = m_root->configuration();
  if (windowMode == WindowMode::Fullscreen) {
    config->set("fullscreenResolution", jsonFromVec2U(screenSize));
    config->set("fullscreen", true);
    config->set("borderless", false);
  } else if (windowMode == WindowMode::Borderless) {
    config->set("borderless", true);
    config->set("fullscreen", false);
  } else if (windowMode == WindowMode::Maximized) {
    config->set("maximized", true);
    config->set("fullscreen", false);
    config->set("borderless", false);
  } else {
    config->set("maximized", false);
    config->set("fullscreen", false);
    config->set("borderless", false);
    config->set("windowedResolution", jsonFromVec2U(screenSize));
  }
}

void ClientApplication::processInput(InputEvent const& event) {
  if (auto keyDown = event.ptr<KeyDownEvent>()) {
    m_heldKeyEvents.append(*keyDown);
    m_edgeKeyEvents.append(*keyDown);
  } else if (auto keyUp = event.ptr<KeyUpEvent>()) {
    eraseWhere(m_heldKeyEvents, [&](auto& keyEvent) {
      return keyEvent.key == keyUp->key;
    });

    Maybe<KeyMod> modKey = KeyModNames.maybeLeft(KeyNames.getRight(keyUp->key));
    if (modKey)
      m_heldKeyEvents.transform([&](auto& keyEvent) {
        return KeyDownEvent{keyEvent.key, keyEvent.mods & ~*modKey};
      });
  }
  else if (auto cAxis = event.ptr<ControllerAxisEvent>()) {
    // G-T0: primary device lock — ignore axes from non-primary pads (Deck dual-pad).
    if (GamepadExtra::acceptAxisFrom(cAxis->controller, cAxis->controllerAxisValue)) {
      if (cAxis->controllerAxis == ControllerAxis::LeftX)
        m_controllerLeftStick[0] = cAxis->controllerAxisValue;
      else if (cAxis->controllerAxis == ControllerAxis::LeftY)
        m_controllerLeftStick[1] = cAxis->controllerAxisValue;
      else if (cAxis->controllerAxis == ControllerAxis::RightX)
        m_controllerRightStick[0] = cAxis->controllerAxisValue;
      else if (cAxis->controllerAxis == ControllerAxis::RightY)
        m_controllerRightStick[1] = cAxis->controllerAxisValue;
      else if (cAxis->controllerAxis == ControllerAxis::TriggerLeft)
        m_controllerTriggerLeft = cAxis->controllerAxisValue;
      else if (cAxis->controllerAxis == ControllerAxis::TriggerRight)
        m_controllerTriggerRight = cAxis->controllerAxisValue;
    }
  } else if (auto cButtonDown = event.ptr<ControllerButtonDownEvent>()) {
    // Extra 5 H-SWAP: raw LB/RB + same-pump chord PULSE (ViGEm FAIL @8378d53d / @92c1558f).
    // acceptAxisFrom claims primary on first significant shoulder so dual-pad still gates.
    if (GamepadExtra::acceptAxisFrom(cButtonDown->controller, 1.0f)) {
      if (cButtonDown->controllerButton == ControllerButton::LeftShoulder)
        m_gamepadShoulderPrevHeld = true;
      else if (cButtonDown->controllerButton == ControllerButton::RightShoulder)
        m_gamepadShoulderNextHeld = true;
      // Arm pulse while both down — survives Down→Up inside one processEvents() pump.
      if (m_gamepadShoulderPrevHeld && m_gamepadShoulderNextHeld)
        m_gamepadHotbarChordPulse = true;
    }
  } else if (auto cButtonUp = event.ptr<ControllerButtonUpEvent>()) {
    auto primary = GamepadExtra::primaryDevice();
    if (!primary || *primary == cButtonUp->controller) {
      if (cButtonUp->controllerButton == ControllerButton::LeftShoulder)
        m_gamepadShoulderPrevHeld = false;
      else if (cButtonUp->controllerButton == ControllerButton::RightShoulder)
        m_gamepadShoulderNextHeld = false;
    }
  } else if (auto added = event.ptr<ControllerAddedEvent>()) {
    // OT-332 tip A: SDL type+name → GamepadExtra family map (G1/G4).
    GamepadExtra::notifyDeviceAdded(added->controller, added->sdlGamepadType, added->controllerName);
    auto family = GamepadExtra::deviceFamily(added->controller);
    Logger::info("Controller family '{}' for device {}", GamepadExtra::familyLabel(family), added->controller);
  } else if (auto mouseMove = event.ptr<MouseMoveEvent>()) {
    // Extra 5 H-HIDE: resume on real mouse delta; keep menu/UI force-show path in update().
    bool moved = mouseMove->mouseMove.magnitudeSquared() > 0.0f;
    m_gamepadHideCursorMousePos = mouseMove->mousePosition;
    m_gamepadHideCursorMousePosValid = true;
    // OT-400: trackpad/mouse activity arms soft pointer while hardwareCursor ON.
    if (moved)
      GamepadExtra::noteSoftPointerActivity();
    if (GamepadExtra::aimCursorHidden() && moved) {
      GamepadExtra::setAimCursorHidden(false);
      if (m_guiContext)
        m_guiContext->applicationController()->setCursorVisible(true);
    }
  } else if (auto mouseDown = event.ptr<MouseButtonDownEvent>()) {
    // Desktop / trackpad click also counts as mouse resume after R-stick hide.
    GamepadExtra::noteSoftPointerActivity();
    if (GamepadExtra::aimCursorHidden()) {
      GamepadExtra::setAimCursorHidden(false);
      if (m_guiContext)
        m_guiContext->applicationController()->setCursorVisible(true);
    }
    m_gamepadHideCursorMousePos = mouseDown->mousePosition;
    m_gamepadHideCursorMousePosValid = true;
  } else if (auto removed = event.ptr<ControllerRemovedEvent>()) {
    GamepadExtra::notifyDeviceRemoved(removed->controller);
    if (!GamepadExtra::deviceConnected()) {
      // No pad left → restore normal HUD and zero Extra stick/trigger state.
      m_controllerLeftStick = Vec2F();
      m_controllerRightStick = Vec2F();
      m_controllerTriggerLeft = 0.0f;
      m_controllerTriggerRight = 0.0f;
      m_gamepadMenuStickActive = false;
      m_gamepadHotbarSwapLatched = false;
      m_gamepadHotbarChordPrev = false;
      m_gamepadWasHotbarChord = false;
      m_gamepadHotbarExitGrace = 0;
      m_gamepadShoulderPrevHeld = false;
      m_gamepadShoulderNextHeld = false;
      m_gamepadShoulderPrevWasHeld = false;
      m_gamepadShoulderNextWasHeld = false;
      m_gamepadHotbarChordPulse = false;
      m_gamepadL1R2CycleLatched = false;
      m_gamepadRightStickWasOut = false;
      m_gamepadHideCursorMousePosValid = false;
      GamepadExtra::setAimCursorHidden(false);
      if (m_guiContext)
        m_guiContext->applicationController()->setCursorVisible(true);
      if (m_mainInterface)
        m_mainInterface->gamepadClearHudFocus();
    }
  }

  bool processed = !m_errorScreen->accepted() && m_errorScreen->handleInputEvent(event);

  if (!processed) {
    if (m_state == MainAppState::Splash) {
      processed = m_cinematicOverlay->handleInputEvent(event);
    } else if (m_state == MainAppState::Title) {
      if (!(processed = m_cinematicOverlay->handleInputEvent(event)))
        processed = m_titleScreen->handleInputEvent(event);

    } else if (m_state == MainAppState::SinglePlayer || m_state == MainAppState::MultiPlayer) {
      if (!(processed = m_cinematicOverlay->handleInputEvent(event)))
        processed = m_mainInterface->handleInputEvent(event);
    }
  }

  m_input->handleInput(event, processed);
}

void ClientApplication::update() {
  STAR_TRACE_ZONE("Client update");
  float dt = GlobalTimestep * GlobalTimescale;
  // OT-400: decay soft trackpad pointer idle window once per frame.
  GamepadExtra::tickSoftPointer();
  auto& app = appController();
  if (m_state >= MainAppState::Title) {
    if (auto p2pNetworkingService = app->p2pNetworkingService()) {
      if (auto join = p2pNetworkingService->pullPendingJoin()) {
        m_pendingMultiPlayerConnection = PendingMultiPlayerConnection{join.takeValue(), {}, {}, false};
        changeState(MainAppState::Title);
      }
      
      if (auto req = p2pNetworkingService->pullJoinRequest())
        m_mainInterface->queueJoinRequest(*req);

      p2pNetworkingService->update();
    }
  }

  if (!m_errorScreen->accepted())
    m_errorScreen->update(dt);

  // This warning is only applicable to Linux systems so no need to process it otherwise.
  #ifdef STAR_ENABLE_STEAM_INTEGRATION
  #ifdef STAR_SYSTEM_LINUX
  if (m_state == MainAppState::SteamFlatpakWarning)
    updateSteamFlatpakWarning(dt);
  else
  #endif
  #endif

  if (m_state == MainAppState::Mods)
    updateMods(dt);
  else if (m_state == MainAppState::ModsWarning)
    updateModsWarning(dt);

  if (m_state == MainAppState::Splash)
    updateSplash(dt);
  else if (m_state == MainAppState::Error)
    updateError(dt);
  else if (m_state == MainAppState::Title)
    updateTitle(dt);
  else if (m_state > MainAppState::Title)
    updateRunning(dt);
  
  // Swallow leftover encoded voice data if we aren't in-game to allow mic read to continue for settings.
  if (m_state <= MainAppState::Title) {
    DataStreamBuffer ext;
    m_voice->send(ext);
  } // TODO: directly disable encoding at menu so we don't have to do this

  m_guiContext->cleanup();
  m_edgeKeyEvents.clear();
  m_input->update();
  ++m_framesSkipped;
}

void ClientApplication::render() {
  STAR_TRACE_ZONE("Client render");
  STAR_TRACE_FRAME("Client frame");
  m_framesSkipped = 0;
  auto config = m_root->configuration();
  auto assets = m_root->assets();
  auto& renderer = Application::renderer();

  renderer->setMultiSampling(config->get("antiAliasing").optBool().value(false) ? 4 : 0);
  renderer->setMainHDR(config->get("hdr").optBool().value(true));
  renderer->switchEffectConfig("interface");

  if (auto interfaceScale = config->get("interfaceScale").optFloat().value(); interfaceScale != 0)
    m_guiContext->setInterfaceScale(interfaceScale);
  else if (m_guiContext->windowWidth() >= m_crossoverRes[0] && m_guiContext->windowHeight() >= m_crossoverRes[1])
    m_guiContext->setInterfaceScale(m_maxInterfaceScale);
  else
    m_guiContext->setInterfaceScale(m_minInterfaceScale);

  if (m_state == MainAppState::Mods || m_state == MainAppState::Splash) {
    m_cinematicOverlay->render();

  } else if (m_state == MainAppState::Title) {
    m_titleScreen->render();
    m_cinematicOverlay->render();

  } else if (m_state > MainAppState::Title) {
    WorldClientPtr worldClient = m_universeClient->worldClient();
    if (worldClient) {
      auto totalStart = Time::monotonicMicroseconds();
      renderer->switchEffectConfig("world");
      auto clientStart = totalStart;
      worldClient->render(m_renderData, TilePainter::BorderTileSize);
      LogMap::set("client_render_world_client", strf(u8"{:05d}\u00b5s", Time::monotonicMicroseconds() - clientStart));

      auto paintStart = Time::monotonicMicroseconds();
      m_worldPainter->render(m_renderData, [&]() -> bool {
        return worldClient->waitForLighting(&m_renderData);
      });
      LogMap::set("client_render_world_painter", strf(u8"{:05d}\u00b5s", Time::monotonicMicroseconds() - paintStart));
      LogMap::set("client_render_world_total", strf(u8"{:05d}\u00b5s", Time::monotonicMicroseconds() - totalStart));
      
      auto size = Vec2F(renderer->screenSize());
      auto quad = renderFlatRect(RectF::withSize(size / -2, size), Vec4B::filled(0), 0.0f);
      for (auto& layer : m_postProcessLayers) {
        if (layer.group ? layer.group->enabled : true) {
          for (unsigned i = 0; i < layer.passes; i++) {
            for (auto& effect : layer.effects) {
              renderer->switchEffectConfig(effect);
              renderer->render(quad);
            }
          }
        }
      }
    }
    renderer->switchEffectConfig("interface");
    auto start = Time::monotonicMicroseconds();
    m_mainInterface->renderInWorldElements();
    m_mainInterface->render();
    m_cinematicOverlay->render();
    LogMap::set("client_render_interface", strf(u8"{:05d}\u00b5s", Time::monotonicMicroseconds() - start));
  }

  if (!m_errorScreen->accepted())
    m_errorScreen->render();

  flushPendingAgentScreenshot();
}

void ClientApplication::getAudioData(int16_t* sampleData, size_t frameCount) {
  if (m_mainMixer) {
    m_mainMixer->read(sampleData, frameCount, [&](int16_t* buffer, size_t frames, unsigned channels) {
      if (m_voice)
        m_voice->mix(buffer, frames, channels);
    });
  }
}

auto postProcessGroupsRoot = "postProcessGroups";

void ClientApplication::renderReload() {
  auto assets = m_root->assets();
  auto renderer = Application::renderer();

  auto loadEffectConfig = [&](String const& name) {
    String path = strf("/rendering/effects/{}.config", name);
    if (assets->assetExists(path)) {
      StringMap<String> shaders;
      auto config = assets->json(path);
      auto shaderConfig = config.getObject("effectShaders");
      for (auto& entry : shaderConfig) {
        if (entry.second.isType(Json::Type::String)) {
          String shader = entry.second.toString();
          if (!shader.hasChar('\n')) {
            auto shaderBytes = assets->bytes(AssetPath::relativeTo(path, shader),true);
            shader = std::string(shaderBytes->ptr(), shaderBytes->size());
          }
          shaders[entry.first] = shader;
        }
      }

      renderer->loadEffectConfig(name, config, shaders);
    } else
      Logger::warn("No rendering config found for renderer with id '{}'", renderer->rendererId());
  };

  renderer->loadConfig(assets->json("/rendering/opengl.config"));
  
  loadEffectConfig("world");
  
  // define post process groups and set them to be enabled/disabled based on config
  
  auto config = m_root->configuration();
  if (!config->get(postProcessGroupsRoot).isType(Json::Type::Object))
    config->set(postProcessGroupsRoot, JsonObject());
  auto groupsConfig = config->get(postProcessGroupsRoot);
  
  m_postProcessGroups.clear();
  auto postProcessGroups = assets->json("/client.config:postProcessGroups").toObject();
  for (auto& pair : postProcessGroups) {
    auto name = pair.first;
    auto groupConfig = groupsConfig.opt(name);
    auto def = pair.second.getBool("enabledDefault",true);
    if (!groupConfig)
      config->setPath(strf("{}.{}", postProcessGroupsRoot, name),JsonObject());
    m_postProcessGroups.add(name,PostProcessGroup{ groupConfig ? groupConfig.value().getBool("enabled", def) : def });
  }
  
  // define post process layers and optionally assign them to groups
  m_postProcessLayers.clear();
  m_labelledPostProcessLayers.clear();
  auto postProcessLayers = assets->json("/client.config:postProcessLayers").toArray();
  for (auto& layer : postProcessLayers) {
    auto effects = jsonToStringList(layer.getArray("effects"));
    for (auto& effect : effects)
      loadEffectConfig(effect);
    PostProcessGroup* group = nullptr;
    auto gname = layer.optString("group");
    if (gname) {
      group = &m_postProcessGroups.get(gname.value());
    }
    // I'd think a string map for all of these would be better, but the order does matter here, and does make sense to depend on mod priority, so...
    // guess a string map of indices works
    // I tried pointers but for whatever reason the behaviour was highly inconsistent and only worked after reload...
    auto label = layer.optString("name");
    if (label) {
      m_labelledPostProcessLayers.add(label.value(),m_postProcessLayers.count());
    }
    m_postProcessLayers.append(PostProcessLayer{ std::move(effects), (unsigned)layer.getUInt("passes", 1), group });
  }

  loadEffectConfig("interface");
}

void ClientApplication::setPostProcessLayerPasses(String const& layer, unsigned const& passes) {
  m_postProcessLayers.at(m_labelledPostProcessLayers.get(layer)).passes = passes;
}
void ClientApplication::setPostProcessGroupEnabled(String const& group, bool const& enabled, Maybe<bool> const& save) {
  m_postProcessGroups.get(group).enabled = enabled;
  if (save && save.value())
    m_root->configuration()->setPath(strf("{}.{}.enabled", postProcessGroupsRoot, group),enabled);
}
bool ClientApplication::postProcessGroupEnabled(String const& group) {
  return m_postProcessGroups.get(group).enabled;
}

Json ClientApplication::postProcessGroups() {
  return m_root->assets()->json("/client.config:postProcessGroups");
}

unsigned ClientApplication::framesSkipped() const {
  return m_framesSkipped;
}

void ClientApplication::changeState(MainAppState newState) {
  MainAppState oldState = m_state;
  m_state = newState;
  auto& app = appController();

  if (m_state == MainAppState::Quit)
    app->quit();

  if (newState == MainAppState::Mods)
    m_cinematicOverlay->load(m_root->assets()->json("/cinematics/mods/modloading.cinematic"));

  if (newState == MainAppState::Splash) {
    m_cinematicOverlay->load(m_root->assets()->json("/cinematics/splash.cinematic"));
    m_rootLoader = Thread::invoke("Async root loader", [this]() {
        m_root->fullyLoad();
      });
  }

  if (oldState > MainAppState::Title && m_state <= MainAppState::Title) {
    if (m_universeClient)
      m_universeClient->disconnect();

    if (m_universeServer) {
      m_universeServer->stop();
      m_universeServer->join();
      m_universeServer.reset();
    }
    m_cinematicOverlay->stop();

    // Clear HTTP trust request callback
    LuaBindings::clearHttpTrustRequestCallback();

    m_mainInterface.reset();

    m_voice->clearSpeakers();

    if (auto p2pNetworkingService = app->p2pNetworkingService()) {
      p2pNetworkingService->setJoinUnavailable();
      p2pNetworkingService->setAcceptingP2PConnections(false);
    }
  }

  if (oldState > MainAppState::Title && m_state == MainAppState::Title) {
    m_titleScreen->resetState();
    m_mainMixer->setUniverseClient({});
  }
  if (oldState >= MainAppState::Title && m_state < MainAppState::Title) {
    m_playerStorage.reset();

    if (m_statistics) {
      m_statistics->writeStatistics();
      m_statistics.reset();
    }

    m_universeClient.reset();
    m_mainMixer->setUniverseClient({});
    m_titleScreen.reset();
  }

  if (oldState < MainAppState::Title && m_state >= MainAppState::Title) {
    if (m_rootLoader)
      m_rootLoader.finish();

    m_cinematicOverlay->stop();

    m_playerStorage = make_shared<PlayerStorage>(m_root->toStoragePath("player"));
    m_statistics = make_shared<Statistics>(m_root->toStoragePath("player"), app->statisticsService());
    m_universeClient = make_shared<UniverseClient>(m_playerStorage, m_statistics, m_root->toStoragePath("universeclient"));

    m_universeClient->setLuaCallbacks("universe", LuaBindings::makeUniverseClientCallbacks(m_universeClient.get()));
    m_universeClient->setLuaCallbacks("input", LuaBindings::makeInputCallbacks());
    m_universeClient->setLuaCallbacks("voice", LuaBindings::makeVoiceCallbacks());
    m_universeClient->setLuaCallbacks("camera", LuaBindings::makeCameraCallbacks(&m_worldPainter->camera()));
    m_universeClient->setLuaCallbacks("renderer", LuaBindings::makeRenderingCallbacks(this));

    Json alwaysAllow = m_root->configuration()->getPath("safe.alwaysAllowClipboard");
    m_universeClient->setLuaCallbacks("clipboard", LuaBindings::makeClipboardCallbacks(app, alwaysAllow && alwaysAllow.toBool()));

    auto heldScriptPanes = make_shared<List<MainInterface::ScriptPaneInfo>>();

    m_universeClient->playerReloadPreCallback() = [&, heldScriptPanes](bool resetInterface) {
      if (!resetInterface)
        return;

      m_mainInterface->takeScriptPanes(*heldScriptPanes);
    };

    m_universeClient->playerReloadCallback() = [&, heldScriptPanes](bool resetInterface) {
      auto paneManager = m_mainInterface->paneManager();
      if (auto inventory = paneManager->registeredPane<InventoryPane>(MainInterfacePanes::Inventory))
        inventory->clearChangedSlots();

      if (resetInterface) {
        m_mainInterface->reviveScriptPanes(*heldScriptPanes);
        heldScriptPanes->clear();
      }
    };

    m_mainMixer->setUniverseClient(m_universeClient);
    m_titleScreen = make_shared<TitleScreen>(m_playerStorage, m_mainMixer->mixer(), m_universeClient);
    if (auto renderer = Application::renderer())
      m_titleScreen->renderInit(renderer);
  }

  if (m_state == MainAppState::Title) {
    auto configuration = m_root->configuration();

    if (m_pendingMultiPlayerConnection) {
      if (auto address = m_pendingMultiPlayerConnection->server.ptr<HostAddressWithPort>()) {
        m_titleScreen->setMultiPlayerAddress(toString(address->address()));
        m_titleScreen->setMultiPlayerPort(toString(address->port()));
        m_titleScreen->setMultiPlayerAccount(configuration->getPath("title.multiPlayerAccount").toString());
        m_titleScreen->setMultiPlayerForceLegacy(configuration->getPath("title.multiPlayerForceLegacy").optBool().value(false));
        m_titleScreen->goToMultiPlayerSelectCharacter(false);
      } else {
        m_titleScreen->goToMultiPlayerSelectCharacter(true);
      }
    } else {
      m_titleScreen->setMultiPlayerAddress(configuration->getPath("title.multiPlayerAddress").toString());
      m_titleScreen->setMultiPlayerPort(configuration->getPath("title.multiPlayerPort").toString());
      m_titleScreen->setMultiPlayerAccount(configuration->getPath("title.multiPlayerAccount").toString());
      m_titleScreen->setMultiPlayerForceLegacy(configuration->getPath("title.multiPlayerForceLegacy").optBool().value(false));
    }
  }

  if (m_state > MainAppState::Title) {
    if (m_titleScreen->currentlySelectedPlayer()) {
      m_player = m_titleScreen->currentlySelectedPlayer();
    } else {
      if (auto uuid = m_playerStorage->playerUuidAt(0))
        m_player = m_playerStorage->loadPlayer(*uuid);

      if (!m_player) {
        setError("Error loading player!");
        return;
      }
    }

    m_mainMixer->setUniverseClient(m_universeClient);
    m_universeClient->setMainPlayer(m_player);
    m_cinematicOverlay->setPlayer(m_player);
    m_timeSinceJoin = (int64_t)Time::millisecondsSinceEpoch() / 1000;

    auto assets = m_root->assets();
    String loadingCinematic = assets->json("/client.config:loadingCinematic").toString();
    m_cinematicOverlay->load(assets->json(loadingCinematic));
    if (!m_player->log()->introComplete()) {
      String introCinematic = assets->json("/client.config:introCinematic").toString();
      introCinematic = introCinematic.replaceTags(StringMap<String>{{"species", m_player->species()}});
      m_player->setPendingCinematic(Json(introCinematic));
    } else {
      m_player->setPendingCinematic(Json());
    }

    if (m_state == MainAppState::MultiPlayer) {
      PacketSocketUPtr packetSocket;

      auto multiPlayerConnection = m_pendingMultiPlayerConnection.take();

      if (auto address = multiPlayerConnection.server.ptr<HostAddressWithPort>()) {
        try {
          packetSocket = TcpPacketSocket::open(TcpSocket::connectTo(*address));
        } catch (StarException const& e) {
          setError(strf("Join failed! Error connecting to '{}'", *address), e);
          return;
        }

      } else {
        auto p2pPeerId = multiPlayerConnection.server.ptr<P2PNetworkingPeerId>();

        if (auto p2pNetworkingService = app->p2pNetworkingService()) {
          auto result = p2pNetworkingService->connectToPeer(*p2pPeerId);
          if (result.isLeft()) {
            setError(strf("Cannot join peer: {}", result.left()));
            return;
          } else {
            packetSocket = P2PPacketSocket::open(std::move(result.right()));
          }
        } else {
          setError("Internal error, no p2p networking service when joining p2p networking peer");
          return;
        }
      }

      bool allowAssetsMismatch = m_root->configuration()->get("allowAssetsMismatch").toBool();
      if (auto errorMessage = m_universeClient->connect(UniverseConnection(std::move(packetSocket)), allowAssetsMismatch,
            multiPlayerConnection.account, multiPlayerConnection.password, multiPlayerConnection.forceLegacy)) {
        setError(*errorMessage);
        return;
      }

      if (auto address = multiPlayerConnection.server.ptr<HostAddressWithPort>())
        m_currentRemoteJoin = *address;
      else
        m_currentRemoteJoin.reset();

    } else {
      if (!m_universeServer) {
        try {
          m_universeServer = make_shared<UniverseServer>(m_root->toStoragePath("universe"),true);
          m_universeServer->start();
        } catch (StateFileException const& e) {
          m_universeServer.reset();
          setError(e.message());
          return;
        } catch (StarException const& e) {
          setError("Unable to start local server", e);
          return;
        }
      }

      if (auto errorMessage = m_universeClient->connect(m_universeServer->addLocalClient(), "", "")) {
        setError(strf("Error connecting locally: {}", *errorMessage));
        return;
      }
    }

    m_titleScreen->stopMusic();

    m_universeClient->restartLua();
    m_mainInterface = make_shared<MainInterface>(m_universeClient, m_worldPainter, m_cinematicOverlay);
    m_universeClient->setLuaCallbacks("interface", LuaBindings::makeInterfaceCallbacks(m_mainInterface.get()));
    m_universeClient->setLuaCallbacks("chat", LuaBindings::makeChatCallbacks(m_mainInterface.get(), m_universeClient.get()));
    m_universeClient->setLuaCallbacks("celestial", LuaBindings::makeCelestialCallbacks(m_universeClient.get()));
    m_universeClient->setLuaCallbacks("team", LuaBindings::makeTeamClientCallbacks(m_universeClient->teamClient().get()));
    m_universeClient->setLuaCallbacks("world", LuaBindings::makeWorldCallbacks(m_universeClient->worldClient().get()));

    LuaBindings::setHttpTrustRequestCallback([mainInterface = m_mainInterface.get(), universeClient = m_universeClient.get()](String domain) {
      universeClient->executeActionLater([mainInterface,domain](Universe*) {
        const auto paneManager = mainInterface->paneManager();
        const auto httpTrustDialog = paneManager->registeredPane<HttpTrustDialog>(MainInterfacePanes::HttpTrustDialog);

        httpTrustDialog->displayRequest(domain, [domain](const HttpTrustReply reply, bool remember) {
          const bool allowed = (reply == HttpTrustReply::Allow);
          LuaBindings::handleHttpTrustReply(domain, allowed);
        });
        paneManager->displayRegisteredPane(MainInterfacePanes::HttpTrustDialog);
      });
    });


    m_mainInterface->displayDefaultPanes();
    m_universeClient->startLuaScripts();

    m_mainMixer->setWorldPainter(m_worldPainter);

    if (auto renderer = Application::renderer()) {
      m_worldPainter->renderInit(renderer);
    }
  }
}

void ClientApplication::setError(String const& error) {
  Logger::error(error.utf8Ptr());
  m_errorScreen->setMessage(error);
  m_titleScreen->resetState();
  changeState(MainAppState::Title);
}

void ClientApplication::setError(String const& error, std::exception const& e) {
  Logger::error("{}\n{}", error, outputException(e, true));
  m_errorScreen->setMessage(strf("{}\n{}", error, outputException(e, false)));
  m_titleScreen->resetState();
  changeState(MainAppState::Title);
}

void ClientApplication::loadMods() {
  auto ugcService = appController()->userGeneratedContentService();
  auto configuration = m_root->configuration();
  bool includeUGC = configuration->get("includeUGC", m_root->settings().includeUGC).toBool();
  if (ugcService && includeUGC) {
    StringList modDirectories;
    Logger::info("Checking for user generated content...");
    for (auto& contentId : ugcService->subscribedContentIds()) {
      if (auto contentDirectory = ugcService->contentDownloadDirectory(contentId)) {
        Logger::info("Loading mods from user generated content with id '{}' from directory '{}'", contentId, *contentDirectory);
        modDirectories.append(*contentDirectory);
      } else {
        Logger::warn("User generated content with id '{}' is not available", contentId);
      }
    }

    if (modDirectories.empty()) {
      Logger::info("No subscribed user generated content");
    } else {
      Root::singleton().loadMods(modDirectories, false);
      auto assets = m_root->assets();
    }
  }
}

void ClientApplication::updateSteamFlatpakWarning(float) {
  if (m_errorScreen->accepted())
    changeState(MainAppState::Mods);
}

void ClientApplication::updateMods(float dt) {
  m_cinematicOverlay->update(dt);
  auto ugcService = appController()->userGeneratedContentService();
  auto configuration = m_root->configuration();
  bool includeUGC = configuration->get("includeUGC", m_root->settings().includeUGC).toBool();
  if (ugcService && includeUGC) {
    // Prevent unnecessary log spam when UGC needs to be downloaded
    if (!m_loggedUGCCheck) {
      Logger::info("Checking for user generated content updates...");
      m_loggedUGCCheck = true;
    }
    
    if (ugcService->triggerContentDownload() == UserGeneratedContentService::UGCState::NoDownload) {
      changeState(MainAppState::Splash);
    } else {
      if (ugcService->triggerContentDownload() == UserGeneratedContentService::UGCState::Finished) {
        Logger::info("Loading updated user generated content...");
        StringList modDirectories;
        for (auto& contentId : ugcService->subscribedContentIds()) {
          if (auto contentDirectory = ugcService->contentDownloadDirectory(contentId)) {
            Logger::info("Loading mods from user generated content with id '{}' from directory '{}'", contentId, *contentDirectory);
            modDirectories.append(*contentDirectory);
          } else {
            Logger::warn("User generated content with id '{}' is not available", contentId);
          }
        }

        if (modDirectories.empty()) {
          changeState(MainAppState::Splash);
        } else {
          Logger::info("Reloading to include updated user generated content");
          Root::singleton().loadMods(modDirectories);

          // We've just reloaded, so make sure to grab our config again!
          // If we don't do this, we'll be able to read modsWarningShown
          // just fine, but we won't be able to write it back to the file.
          configuration = m_root->configuration();
        }

        auto assets = m_root->assets();

        if (configuration->get("modsWarningShown").optBool().value()) {
          changeState(MainAppState::Splash);
        } else {
          configuration->set("modsWarningShown", true);
          m_errorScreen->setMessage(assets->json("/interface.config:modsWarningMessage").toString());
          changeState(MainAppState::ModsWarning);
        }
      }
    }
  } else {
    changeState(MainAppState::Splash);
  }
}

void ClientApplication::updateModsWarning(float) {
  if (m_errorScreen->accepted())
    changeState(MainAppState::Splash);
}

void ClientApplication::updateSplash(float dt) {
  m_cinematicOverlay->update(dt);
  if (!m_rootLoader.isRunning() && (m_cinematicOverlay->completable() || m_cinematicOverlay->completed()))
    changeState(MainAppState::Title);
}

void ClientApplication::updateError(float) {
  pollAgentUiBridge();
  if (m_errorScreen->accepted())
    changeState(MainAppState::Title);
}

void ClientApplication::flushPendingAgentScreenshot() {
  if (!m_pendingAgentScreenshotPath || !m_root)
    return;
  String path = *m_pendingAgentScreenshotPath;
  String reqId = m_pendingAgentScreenshotId.value("");
  m_pendingAgentScreenshotPath.reset();
  m_pendingAgentScreenshotId.reset();

  String bridgeDir = m_root->toStoragePath(AgentUi::BridgeDirName);
  try {
    auto renderer = Application::renderer();
    ImagePtr image;
    if (renderer)
      image = renderer->captureScreenshot();
    if (!image) {
      AgentUi::writeResponse(bridgeDir,
          AgentUi::errorResult(reqId.empty() ? Json() : Json(reqId), "screenshot_unavailable",
              String(strf("GL capture failed; Desktop OS-capture or write PNG to {}", path))));
      return;
    }
    auto buffer = make_shared<Buffer>();
    image->writePng(buffer);
    auto parent = File::dirName(path);
    if (!parent.empty() && parent != "." && !File::isDirectory(parent))
      File::makeDirectoryRecursive(parent);
    auto file = File::open(path, IOMode::Write | IOMode::Truncate);
    file->writeFull(buffer->ptr(), buffer->size());
    file->close();
    AgentUi::writeResponse(bridgeDir,
        AgentUi::okResult(reqId.empty() ? Json() : Json(reqId),
            JsonObject{{"path", path}, {"width", image->width()}, {"height", image->height()}}));
  } catch (std::exception const& e) {
    AgentUi::writeResponse(bridgeDir,
        AgentUi::errorResult(reqId.empty() ? Json() : Json(reqId), "screenshot_failed", String(e.what())));
  }
}

void ClientApplication::applyAgentStickInject() {
  if (!m_agentStickInject) {
    if (GamepadExtra::agentStickInjectLatch())
      GamepadExtra::setAgentStickInjectLatch(false);
    return;
  }

  auto& inj = *m_agentStickInject;
  GamepadExtra::setAgentStickInjectLatch(true);
  if (inj.writeLeft)
    m_controllerLeftStick = inj.left;
  if (inj.writeRight)
    m_controllerRightStick = inj.right;

  if (--inj.ticksRemaining <= 0) {
    m_agentStickInject.reset();
    GamepadExtra::setAgentStickInjectLatch(false);
    if (!GamepadExtra::deviceConnected()) {
      m_controllerLeftStick = Vec2F();
      m_controllerRightStick = Vec2F();
    }
  }
}

void ClientApplication::applyAgentPlayArms() {
  if (!m_player)
    return;
  if (m_mainInterface && m_mainInterface->inputFocus())
    return;
  if (m_cinematicOverlay && m_cinematicOverlay->suppressInput())
    return;

  // P4b F2 — prefer Dir (pendingMoves) over Vector; Vector can be cleared by KBM path.
  auto armPreferDir = [](AgentPlayMoveArm& arm, Vec2F delta, String const& mode, bool shift) {
    arm.shift = shift;
    if (mode == "jump") {
      arm.kind = AgentPlayMoveArm::Kind::Dir;
      arm.dir = "jump";
      return;
    }
    float adx = fabs(delta[0]);
    float ady = fabs(delta[1]);
    float const eps = 0.05f;
    if (adx >= ady && adx > eps) {
      arm.kind = AgentPlayMoveArm::Kind::Dir;
      arm.dir = delta[0] < 0.f ? "left" : "right";
    } else if (ady > eps) {
      arm.kind = AgentPlayMoveArm::Kind::Dir;
      arm.dir = delta[1] < 0.f ? "down" : "up";
    } else {
      arm.kind = AgentPlayMoveArm::Kind::Vector;
      arm.vector = delta;
    }
  };

  // G-W4d — sticky follow: when move arm expires, re-arm toward current WP / dest.
  if (m_agentPlayGotoFollow && m_agentPlayGotoFollow->active && !m_agentPlayMoveArm) {
    auto& fol = *m_agentPlayGotoFollow;
    Vec2F pos = m_player->position();
    float tol2 = fol.tolerance * fol.tolerance;
    float dxDest = pos[0] - fol.dest[0];
    float dyDest = pos[1] - fol.dest[1];
    if (dxDest * dxDest + dyDest * dyDest <= tol2) {
      fol.active = false;
      m_agentPlayGotoFollow.reset();
    } else {
      // F3: aim current waypoint; advance pathIndex only when player near WP.
      Vec2F aim = fol.dest;
      while (fol.pathIndex < (int)fol.waypoints.size()) {
        Vec2F wp = fol.waypoints[fol.pathIndex];
        float ax = pos[0] - wp[0];
        float ay = pos[1] - wp[1];
        if (ax * ax + ay * ay <= tol2) {
          fol.pathIndex += 1;
          continue;
        }
        aim = wp;
        break;
      }
      AgentPlayMoveArm arm;
      armPreferDir(arm, aim - pos, fol.mode, fol.shift);
      arm.ticksRemaining = clamp(fol.stepTicks * 4, 1, 120);
      m_agentPlayMoveArm = arm;
    }
  }

  if (m_agentPlayMoveArm) {
    auto& arm = *m_agentPlayMoveArm;
    m_player->setShifting(arm.shift);
    if (arm.kind == AgentPlayMoveArm::Kind::Vector) {
      m_player->setMoveVector(arm.vector);
    } else {
      String const& d = arm.dir;
      if (d == "left")
        m_player->moveLeft();
      else if (d == "right")
        m_player->moveRight();
      else if (d == "up")
        m_player->moveUp();
      else if (d == "down")
        m_player->moveDown();
      else if (d == "jump")
        m_player->jump();
    }
    if (--arm.ticksRemaining <= 0)
      m_agentPlayMoveArm.reset();
  }

  if (m_agentPlayFireHoldTicks > 0 && m_agentPlayFireHand) {
    if (*m_agentPlayFireHand == "alt")
      m_player->beginAltFire();
    else
      m_player->beginPrimaryFire();
    if (--m_agentPlayFireHoldTicks <= 0) {
      if (*m_agentPlayFireHand == "alt")
        m_player->endAltFire();
      else
        m_player->endPrimaryFire();
      m_agentPlayFireHand.reset();
    }
  }
}

Json ClientApplication::handleAgentPlayMethod(String const& method, Json const& params) {
  auto notInWorld = [&]() { return AgentUi::errorResult(Json(), "not_in_world"); };
  auto missingParam = [&](String const& hint) {
    return AgentUi::errorResult(Json(), "missing_param", hint);
  };

  auto player = m_player ? m_player : (m_universeClient ? m_universeClient->mainPlayer() : PlayerPtr());
  auto world = m_universeClient ? m_universeClient->worldClient() : WorldClientPtr();
  bool inWorld = player && world && world->inWorld();

  auto inputBlocked = [&]() {
    if (m_mainInterface && m_mainInterface->inputFocus())
      return true;
    if (m_cinematicOverlay && m_cinematicOverlay->suppressInput())
      return true;
    return false;
  };

  auto vec2fJson = [](Vec2F const& v) {
    return JsonObject{{"x", v[0]}, {"y", v[1]}};
  };

  auto itemJson = [](ItemPtr const& item) -> Json {
    if (!item)
      return Json();
    return JsonObject{{"name", item->name()}, {"count", (int64_t)item->count()},
        {"friendlyName", item->friendlyName()}, {"descriptor", item->descriptor().toJson()}};
  };

  auto materialJson = [&](MaterialId id) -> Json {
    if (id == NullMaterialId)
      return Json();
    if (id == EmptyMaterialId)
      return String("empty");
    try {
      if (m_root)
        return m_root->materialDatabase()->materialName(id);
    } catch (...) {
    }
    return (int64_t)id;
  };

  auto modJson = [&](ModId id) -> Json {
    if (!isRealMod(id))
      return Json();
    try {
      if (m_root)
        return m_root->materialDatabase()->modName(id);
    } catch (...) {
    }
    return (int64_t)id;
  };

  if (method == "world.query") {
    if (!inWorld)
      return notInWorld();
    JsonArray include = params.getArray("include", JsonArray{"player", "worldId", "aim"});
    HashSet<String> want;
    for (auto const& v : include)
      want.add(v.toString());
    if (include.empty()) {
      want.add("player");
      want.add("worldId");
      want.add("aim");
    }

    JsonObject result;
    if (want.contains("worldId") && m_universeClient)
      result["worldId"] = printWorldId(m_universeClient->playerWorld());
    if (want.contains("player") || want.contains("aim")) {
      if (want.contains("player")) {
        result["player"] = JsonObject{{"pos", vec2fJson(player->position())}, {"vel", vec2fJson(player->velocity())},
            {"facing", DirectionNames.getRight(player->facingDirection())}, {"health", player->health()},
            {"healthPct", player->healthPercentage()}, {"energy", player->energy()},
            {"energyPct", player->energyPercentage()}, {"mode", PlayerModeNames.getRight(player->modeType())}};
      }
      if (want.contains("aim"))
        result["aim"] = vec2fJson(player->aimPosition());
    }
    if (want.contains("camera")) {
      auto win = world->clientWindow();
      result["camera"] = JsonObject{{"window",
          JsonObject{{"x0", win.xMin()}, {"y0", win.yMin()}, {"x1", win.xMax()}, {"y1", win.yMax()}}}};
    }
    // G-W1b deepen — time / planet / counts (perf baseline).
    if (want.contains("time")) {
      result["time"] = JsonObject{{"epochTime", world->epochTime()}, {"day", (int64_t)world->day()},
          {"dayLength", world->dayLength()}, {"timeOfDay", world->timeOfDay()}};
    }
    if (want.contains("planet")) {
      JsonObject planet;
      if (auto tmpl = world->currentTemplate()) {
        planet["worldName"] = tmpl->worldName();
        auto sz = tmpl->size();
        planet["size"] = JsonObject{{"w", (int64_t)sz[0]}, {"h", (int64_t)sz[1]}};
        if (auto wp = tmpl->worldParameters()) {
          String typeStr = "unknown";
          if (as<TerrestrialWorldParameters>(wp))
            typeStr = "terrestrial";
          else if (as<AsteroidsWorldParameters>(wp))
            typeStr = "asteroids";
          else if (as<FloatingDungeonWorldParameters>(wp))
            typeStr = "floatingDungeon";
          else if (!wp->typeName.empty())
            typeStr = wp->typeName;
          planet["type"] = typeStr;
        }
      }
      result["planet"] = planet;
    }
    if (want.contains("counts")) {
      result["counts"] = JsonObject{{"entities", (int64_t)world->entityCount()},
          {"loadedSectors", (int64_t)world->loadedSectorCount()}};
    }
    // G-W1e — statusEffects / liquidAt / biome (thin).
    if (want.contains("statusEffects") || want.contains("statuseffects")) {
      JsonArray effects;
      for (auto const& pair : player->activeUniqueStatusEffectSummary()) {
        JsonObject row{{"name", pair.first}};
        if (pair.second)
          row["durationPct"] = *pair.second;
        effects.append(move(row));
      }
      result["statusEffects"] = move(effects);
    }
    if (want.contains("liquidAt") || want.contains("liquidat")) {
      Vec2I feet = Vec2I::floor(player->position());
      auto liq = world->liquidLevel(feet);
      if (liq.liquid != EmptyLiquidId) {
        Json liquidIdJson = (int64_t)liq.liquid;
        try {
          if (m_root)
            liquidIdJson = m_root->liquidsDatabase()->liquidName(liq.liquid);
        } catch (...) {
        }
        result["liquidAt"] = JsonObject{{"id", liquidIdJson}, {"level", liq.level}, {"x", feet[0]}, {"y", feet[1]}};
      } else {
        result["liquidAt"] = Json();
      }
    }
    if (want.contains("biome")) {
      Json biomeJson;
      if (auto tmpl = world->currentTemplate()) {
        Vec2I feet = Vec2I::floor(player->position());
        auto block = tmpl->blockInfo(feet[0], feet[1]);
        if (auto biome = tmpl->biome(block.blockBiomeIndex)) {
          biomeJson = JsonObject{{"name", biome->baseName}, {"x", feet[0]}, {"y", feet[1]}};
        }
      }
      result["biome"] = biomeJson;
    }
    return JsonObject{{"ok", true}, {"result", result}};
  }

  // Extra5 #42 stick inject — MCP overwrite of SDL axes (DenseUint32 OFF).
  // input.stick / play.stickAim share arm; HybridDeck must be ON. Latch opens
  // active() without physical pad (ViGEm/hardware remains Desktop contrast).
  if (method == "input.stick" || method == "play.stickAim") {
    if (params.getBool("clear", false)) {
      m_agentStickInject.reset();
      GamepadExtra::setAgentStickInjectLatch(false);
      if (!GamepadExtra::deviceConnected()) {
        m_controllerLeftStick = Vec2F();
        m_controllerRightStick = Vec2F();
      }
      return JsonObject{{"ok", true},
          {"result", JsonObject{{"cleared", true}, {"injected", false}, {"ticksRemaining", 0}}}};
    }

    if (GamepadExtra::mode() == GamepadExtraMode::Off)
      return AgentUi::errorResult(Json(), "gamepad_mode_off",
          String("HybridDeck Off — enable controllerInput / HybridDeck for stick inject"));

    auto clampAxis = [](float v) { return clamp(v, -1.0f, 1.0f); };
    auto dirToStick = [](String const& dir) -> Maybe<Vec2F> {
      String d = dir.toLower();
      // SDL stick Y+ down; dir up/down are screen-facing (Y flipped in screenEdge).
      if (d == "left")
        return Vec2F(-1, 0);
      if (d == "right")
        return Vec2F(1, 0);
      if (d == "up")
        return Vec2F(0, -1);
      if (d == "down")
        return Vec2F(0, 1);
      if (d == "ne" || d == "upright")
        return Vec2F(0.70710678f, -0.70710678f);
      if (d == "nw" || d == "upleft")
        return Vec2F(-0.70710678f, -0.70710678f);
      if (d == "se" || d == "downright")
        return Vec2F(0.70710678f, 0.70710678f);
      if (d == "sw" || d == "downleft")
        return Vec2F(-0.70710678f, 0.70710678f);
      return {};
    };

    String stickName = params.getString("stick", "R").toUpper();
    bool writeLeft = stickName == "L" || stickName == "LEFT" || stickName == "BOTH";
    bool writeRight = stickName == "R" || stickName == "RIGHT" || stickName == "BOTH" || stickName.empty();
    if (!writeLeft && !writeRight)
      return AgentUi::errorResult(Json(), "invalid_stick", String("stick must be R|L|BOTH"));

    Maybe<Vec2F> value;
    if (params.contains("dir") && !params.get("dir").isNull()) {
      value = dirToStick(params.getString("dir"));
      if (!value)
        return AgentUi::errorResult(Json(), "invalid_dir",
            String("dir must be left|right|up|down|ne|nw|se|sw"));
    } else {
      float x = 0.0f;
      float y = 0.0f;
      bool have = false;
      if (params.contains("x") || params.contains("y")) {
        x = params.getFloat("x", 0.0f);
        y = params.getFloat("y", 0.0f);
        have = true;
      } else if (params.contains("dx") || params.contains("dy")) {
        // Stick-space (same as x,y); not world coords — play.aim remains world path.
        x = params.getFloat("dx", 0.0f);
        y = params.getFloat("dy", 0.0f);
        have = true;
      }
      if (!have)
        return AgentUi::errorResult(Json(), "missing_stick",
            String("provide x,y | dx,dy | dir (or clear:true)"));
      value = Vec2F(clampAxis(x), clampAxis(y));
    }

    int ticks = (int)clamp(params.getInt("ticks", 45), (int64_t)1, (int64_t)600);
    AgentStickInject inj;
    inj.writeLeft = writeLeft;
    inj.writeRight = writeRight;
    inj.left = writeLeft ? *value : Vec2F();
    inj.right = writeRight ? *value : Vec2F();
    inj.ticksRemaining = ticks;
    m_agentStickInject = inj;
    GamepadExtra::setAgentStickInjectLatch(true);
    AgentUi::logInputEvent("stick",
        JsonObject{{"stick", stickName.empty() ? String("R") : stickName}, {"x", (*value)[0]}, {"y", (*value)[1]},
            {"ticks", ticks}, {"source", String("inject")}});

    JsonObject result{{"injected", true}, {"ticks", ticks}, {"stick", stickName.empty() ? String("R") : stickName},
        {"value", vec2fJson(*value)}, {"mode", String("HybridDeck")}, {"method", method},
        {"denseUint32", String("OFF")}};
    if (auto windowSize = m_guiContext ? Maybe<Vec2U>(m_guiContext->windowSize()) : Maybe<Vec2U>()) {
      if (auto predicted = GamepadExtra::screenEdgeAimScreenPos(*value, *windowSize))
        result["predictedScreen"] = vec2fJson(*predicted);
    }
    return JsonObject{{"ok", true}, {"result", result}};
  }

  // Extra5 OT-351 telemetry — stick → bolinhaScreen / predictedScreen (read-only).
  // Usable Title/World; aim/bolinha null when ¬player / ¬drawn. DenseUint32 OFF.
  if (method == "gamepad.query") {
    JsonArray include = params.getArray("include",
        JsonArray{"stickR", "stickL", "outDz", "windowSize", "bolinhaScreen", "predictedScreen", "aim", "mode",
            "active", "family", "inject", "aimControlMode"});
    HashSet<String> want;
    for (auto const& v : include)
      want.add(v.toString());
    if (want.empty()) {
      want.add("stickR");
      want.add("stickL");
      want.add("outDz");
      want.add("windowSize");
      want.add("bolinhaScreen");
      want.add("predictedScreen");
      want.add("aim");
      want.add("mode");
      want.add("active");
      want.add("family");
      want.add("inject");
      want.add("aimControlMode");
    }

    float dz = GamepadExtra::deadzone();
    Vec2F stickR = m_controllerRightStick;
    Vec2F stickL = m_controllerLeftStick;
    bool rOut = GamepadExtra::applyDeadzone(stickR, dz).magnitudeSquared() > 0.0f;
    bool lOut = GamepadExtra::applyDeadzone(stickL, dz).magnitudeSquared() > 0.0f;
    bool outDz = rOut || (GamepadExtra::moveStickAim() && lOut);

    Maybe<Vec2U> windowSize;
    if (m_guiContext)
      windowSize = m_guiContext->windowSize();

    JsonObject result;
    if (want.contains("stickR"))
      result["stickR"] = vec2fJson(stickR);
    if (want.contains("stickL"))
      result["stickL"] = vec2fJson(stickL);
    if (want.contains("outDz"))
      result["outDz"] = outDz;
    if (want.contains("windowSize")) {
      if (windowSize)
        result["windowSize"] = JsonObject{{"w", (int64_t)(*windowSize)[0]}, {"h", (int64_t)(*windowSize)[1]}};
      else
        result["windowSize"] = Json();
    }
    if (want.contains("bolinhaScreen")) {
      if (m_mainInterface && m_mainInterface->stickBolinhaScreenPos())
        result["bolinhaScreen"] = vec2fJson(*m_mainInterface->stickBolinhaScreenPos());
      else
        result["bolinhaScreen"] = Json();
    }
    if (want.contains("predictedScreen")) {
      Json predicted = Json();
      if (windowSize) {
        Vec2F stick = rOut ? stickR : (GamepadExtra::moveStickAim() && lOut ? stickL : Vec2F());
        if (auto screenPos = GamepadExtra::screenEdgeAimScreenPos(stick, *windowSize, dz))
          predicted = vec2fJson(*screenPos);
      }
      result["predictedScreen"] = predicted;
    }
    if (want.contains("aim")) {
      if (player)
        result["aim"] = vec2fJson(player->aimPosition());
      else
        result["aim"] = Json();
    }
    if (want.contains("mode")) {
      result["mode"] = GamepadExtra::mode() == GamepadExtraMode::HybridDeck ? String("HybridDeck") : String("Off");
    }
    if (want.contains("active"))
      result["active"] = GamepadExtra::active();
    if (want.contains("family")) {
      auto facing = GamepadExtra::playerFacingFamily(GamepadExtra::primaryDeviceFamily());
      result["family"] = String(GamepadExtra::familyLabel(facing));
    }
    if (want.contains("inject")) {
      if (m_agentStickInject) {
        result["inject"] = JsonObject{{"armed", true}, {"ticksRemaining", m_agentStickInject->ticksRemaining},
            {"writeLeft", m_agentStickInject->writeLeft}, {"writeRight", m_agentStickInject->writeRight},
            {"latch", GamepadExtra::agentStickInjectLatch()}};
      } else {
        result["inject"] = JsonObject{{"armed", false}, {"latch", GamepadExtra::agentStickInjectLatch()}};
      }
    }
    // OT-383: aimControlMode Mouse|Bolinha (default Bolinha · OT-351 regress).
    if (want.contains("aimControlMode") || want.contains("aimMode")) {
      result["aimControlMode"] = String(GamepadExtra::aimControlModeLabel(GamepadExtra::aimControlMode()));
      result["stickBolinhaAimActive"] = GamepadExtra::stickBolinhaAimActive();
    }
    return JsonObject{{"ok", true}, {"result", result}};
  }

  // OT-383: set/query aim Mouse ↔ Bolinha (MCP nativo · ¬trackpad toggle).
  if (method == "input.aimMode" || method == "play.aimMode") {
    if (params.contains("mode") || params.contains("aimControlMode") || params.getBool("toggle", false)) {
      if (params.getBool("toggle", false)) {
        GamepadExtra::toggleAimControlMode();
      } else {
        String mode = params.getString("mode", params.getString("aimControlMode", ""));
        String m = mode.toLower();
        if (m == "mouse" || m == "kbm" || m == "cursor")
          GamepadExtra::setAimControlMode(GamepadExtra::AimControlMode::Mouse);
        else if (m == "bolinha" || m == "joystick" || m == "stick" || m == "pad")
          GamepadExtra::setAimControlMode(GamepadExtra::AimControlMode::Bolinha);
        else
          return AgentUi::errorResult(Json(), "invalid_aim_mode",
              String("mode must be Mouse|Bolinha (or toggle:true)"));
      }
      if (m_mainInterface && GamepadExtra::aimControlMode() != GamepadExtra::AimControlMode::Bolinha)
        m_mainInterface->setStickBolinhaScreenPos({});
    }
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"aimControlMode", String(GamepadExtra::aimControlModeLabel(GamepadExtra::aimControlMode()))},
                {"stickBolinhaAimActive", GamepadExtra::stickBolinhaAimActive()},
                {"hybrid", GamepadExtra::mode() == GamepadExtraMode::HybridDeck},
                {"method", method}}}};
  }

  // OT-382: unified input snapshot (KBM + pad + agent arms) for Game Bar sync.
  if (method == "input.query") {
    JsonArray include = params.getArray("include",
        JsonArray{"keyboard", "pad", "sticks", "arms", "inject", "camera", "mode", "active", "windowSize",
            "aimControlMode"});
    HashSet<String> want;
    for (auto const& v : include)
      want.add(v.toString());
    if (want.empty()) {
      want.add("keyboard");
      want.add("pad");
      want.add("sticks");
      want.add("arms");
      want.add("inject");
      want.add("camera");
      want.add("mode");
      want.add("active");
      want.add("windowSize");
      want.add("aimControlMode");
    }

    JsonObject result;
    if (want.contains("keyboard")) {
      JsonObject kb;
      JsonArray held;
      auto pushIf = [&](bool on, String const& name) {
        if (on)
          held.append(name);
      };
      pushIf(isActionTaken(InterfaceAction::CameraShift), "CameraShift");
      pushIf(isActionTaken(InterfaceAction::PlayerLeft), "PlayerLeft");
      pushIf(isActionTaken(InterfaceAction::PlayerRight), "PlayerRight");
      pushIf(isActionTaken(InterfaceAction::PlayerUp), "PlayerUp");
      pushIf(isActionTaken(InterfaceAction::PlayerDown), "PlayerDown");
      pushIf(isActionTaken(InterfaceAction::PlayerJump), "PlayerJump");
      kb["actionsHeld"] = held;
      result["keyboard"] = kb;
    }
    if (want.contains("mouse")) {
      // Privacy: mouse pos only when explicitly included.
      JsonObject mouse;
      if (m_input) {
        JsonArray buttons;
        if (m_input->mouseHeld(MouseButton::Left))
          buttons.append("Left");
        if (m_input->mouseHeld(MouseButton::Right))
          buttons.append("Right");
        if (m_input->mouseHeld(MouseButton::Middle))
          buttons.append("Middle");
        mouse["buttons"] = buttons;
        auto pos = m_input->mousePosition();
        mouse["pos"] = JsonObject{{"x", pos[0]}, {"y", pos[1]}};
      } else {
        mouse["buttons"] = JsonArray{};
        mouse["pos"] = Json();
      }
      result["mouse"] = mouse;
    }
    if (want.contains("pad") || want.contains("sticks")) {
      float dz = GamepadExtra::deadzone();
      Vec2F stickR = m_controllerRightStick;
      Vec2F stickL = m_controllerLeftStick;
      bool rOut = GamepadExtra::applyDeadzone(stickR, dz).magnitudeSquared() > 0.0f;
      bool lOut = GamepadExtra::applyDeadzone(stickL, dz).magnitudeSquared() > 0.0f;
      if (want.contains("sticks")) {
        result["sticks"] = JsonObject{{"stickR", vec2fJson(stickR)}, {"stickL", vec2fJson(stickL)},
            {"outDz", rOut || (GamepadExtra::moveStickAim() && lOut)}, {"rOutDz", rOut}, {"lOutDz", lOut}};
      }
      if (want.contains("pad")) {
        JsonArray buttons;
        if (m_input && m_controllerInput) {
          auto pushBind = [&](String const& name) {
            if (m_input->bindHeld("gamepad", name))
              buttons.append(name);
          };
          pushBind("cameraClick");
          pushBind("jump");
          pushBind("primaryFire");
          pushBind("altFire");
          pushBind("hotbarPrev");
          pushBind("hotbarNext");
        }
        result["pad"] = JsonObject{{"buttonsHeld", buttons}, {"triggerL", m_controllerTriggerLeft},
            {"triggerR", m_controllerTriggerRight}, {"connected", GamepadExtra::deviceConnected()}};
      }
    }
    if (want.contains("arms")) {
      JsonObject arms;
      if (m_agentPlayMoveArm) {
        arms["move"] = JsonObject{{"kind", m_agentPlayMoveArm->kind == AgentPlayMoveArm::Kind::Dir ? String("Dir") : String("Vector")},
            {"dir", m_agentPlayMoveArm->dir}, {"ticksRemaining", m_agentPlayMoveArm->ticksRemaining},
            {"shift", m_agentPlayMoveArm->shift}};
      } else {
        arms["move"] = Json();
      }
      if (m_agentPlayGotoFollow && m_agentPlayGotoFollow->active) {
        arms["gotoFollow"] = JsonObject{{"following", true}, {"pathIndex", m_agentPlayGotoFollow->pathIndex},
            {"budget", m_agentPlayGotoFollow->budget}, {"mode", m_agentPlayGotoFollow->mode}};
      } else {
        arms["gotoFollow"] = JsonObject{{"following", false}};
      }
      if (m_agentPlayFireHoldTicks > 0 && m_agentPlayFireHand) {
        arms["fire"] = JsonObject{{"hand", *m_agentPlayFireHand}, {"ticksRemaining", m_agentPlayFireHoldTicks}};
      } else {
        arms["fire"] = Json();
      }
      result["arms"] = arms;
    }
    if (want.contains("inject")) {
      if (m_agentStickInject) {
        result["inject"] = JsonObject{{"armed", true}, {"ticksRemaining", m_agentStickInject->ticksRemaining},
            {"writeLeft", m_agentStickInject->writeLeft}, {"writeRight", m_agentStickInject->writeRight},
            {"latch", GamepadExtra::agentStickInjectLatch()}};
      } else {
        result["inject"] = JsonObject{{"armed", false}, {"latch", GamepadExtra::agentStickInjectLatch()}};
      }
    }
    if (want.contains("camera")) {
      bool l1Held = m_controllerInput && (m_gamepadShoulderPrevHeld
          || (m_input && m_input->bindHeld("gamepad", "hotbarPrev")));
      bool kbmCamera = isActionTaken(InterfaceAction::CameraShift) && !l1Held;
      bool gamepadCamera = m_controllerInput && m_input && GamepadExtra::usesStickAim()
          && m_input->bindHeld("gamepad", "cameraClick");
      result["camera"] = JsonObject{{"kbmCamera", kbmCamera}, {"gamepadCamera", gamepadCamera},
          {"r3Held", gamepadCamera}, {"l1SuppressCtrl", l1Held}};
    }
    if (want.contains("mode"))
      result["mode"] = GamepadExtra::mode() == GamepadExtraMode::HybridDeck ? String("HybridDeck") : String("Off");
    if (want.contains("active"))
      result["active"] = GamepadExtra::active();
    if (want.contains("windowSize")) {
      if (m_guiContext) {
        auto ws = m_guiContext->windowSize();
        result["windowSize"] = JsonObject{{"w", (int64_t)ws[0]}, {"h", (int64_t)ws[1]}};
      } else {
        result["windowSize"] = Json();
      }
    }
    if (want.contains("osd"))
      result["osd"] = String(AgentUi::inputOsdModeLabel(AgentUi::inputOsdMode()));
    // Soft OT-383 field now that #250 is on INT.
    if (want.contains("aimControlMode") || want.contains("aimMode")) {
      result["aimControlMode"] = String(GamepadExtra::aimControlModeLabel(GamepadExtra::aimControlMode()));
      result["stickBolinhaAimActive"] = GamepadExtra::stickBolinhaAimActive();
    }
    result["eventsEnabled"] = AgentUi::inputEventLogEnabled();
    return JsonObject{{"ok", true}, {"result", result}};
  }

  if (method == "input.events") {
    if (m_root)
      AgentUi::bindInputEventLogBridge(m_root->toStoragePath(AgentUi::BridgeDirName));
    return AgentUi::handleInputEventsRequest(params);
  }

  if (method == "input.osd") {
    if (params.contains("mode") || params.contains("osd")) {
      String mode = params.getString("mode", params.getString("osd", "off"));
      auto osd = AgentUi::parseInputOsdMode(mode);
      AgentUi::setInputOsdMode(osd);
      // Persist outside StarAgentUi (NoAssets agent_ui_tests ¬link Root).
      if (m_root)
        if (auto configuration = m_root->configuration())
          configuration->set("agentInputOsd", String(AgentUi::inputOsdModeLabel(osd)));
    }
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"osd", String(AgentUi::inputOsdModeLabel(AgentUi::inputOsdMode()))},
                {"default", String("off")}}}};
  }

  if (method == "sectors.list") {
    if (!inWorld)
      return notInWorld();
    String detail = params.getString("detail", "bounds");
    int limit = (int)clamp(params.getInt("limit", 256), (int64_t)1, (int64_t)256);
    Maybe<float> radius;
    if (params.contains("radius") && !params.get("radius").isNull())
      radius = params.getFloat("radius");

    // G-W1c — metrics only when Extra1 heat already ON; never setEnabled(true).
    bool wantMetrics = detail.equalsIgnoreCase("metrics");
    bool metricsAvailable = false;
    HashMap<Vec2I, SectorHeatMapCell> heatBySector;
    if (wantMetrics && SectorHeatMapExtra::enabled()) {
      if (auto snap = SectorHeatMapExtra::latest()) {
        metricsAvailable = true;
        for (size_t i = 0; i < snap->gridN * snap->gridN && i < snap->cells.size(); ++i) {
          auto const& cell = snap->cells[i];
          heatBySector[Vec2I(cell.sx, cell.sy)] = cell;
        }
      }
    }

    auto sectors = world->loadedSectors();
    Vec2S playerSector;
    if (radius)
      playerSector = world->sectorForTile(Vec2I::floor(player->position()));

    JsonArray out;
    bool truncated = false;
    for (auto const& sector : sectors) {
      if (radius) {
        float dx = (float)sector[0] - (float)playerSector[0];
        float dy = (float)sector[1] - (float)playerSector[1];
        float sectorRadius = (*radius) / (float)WorldSectorSize;
        if (dx * dx + dy * dy > sectorRadius * sectorRadius)
          continue;
      }
      if ((int)out.size() >= limit) {
        truncated = true;
        break;
      }
      JsonObject entry{{"sx", (int64_t)sector[0]}, {"sy", (int64_t)sector[1]}};
      if (detail != "ids") {
        auto corner = world->sectorCornerTile(sector);
        entry["x0"] = corner[0];
        entry["y0"] = corner[1];
        entry["x1"] = corner[0] + (int)WorldSectorSize;
        entry["y1"] = corner[1] + (int)WorldSectorSize;
      }
      if (wantMetrics) {
        entry["state"] = "loaded";
        if (metricsAvailable) {
          if (auto cell = heatBySector.maybe(Vec2I((int)sector[0], (int)sector[1]))) {
            entry["cpuTick"] = cell->cpuTick;
            entry["queueLoad"] = cell->queueLoad;
            if (cell->state == SectorHeatMapCellState::Unloaded)
              entry["state"] = "unloaded";
            else if (cell->state == SectorHeatMapCellState::Missing)
              entry["state"] = "missing";
          } else {
            entry["cpuTick"] = Json();
            entry["queueLoad"] = Json();
          }
        } else {
          entry["cpuTick"] = Json();
          entry["queueLoad"] = Json();
        }
      }
      out.append(entry);
    }
    JsonObject result{{"count", (int64_t)out.size()}, {"truncated", truncated},
        {"sectorSize", (int64_t)WorldSectorSize}, {"sectors", out}};
    if (wantMetrics)
      result["metricsAvailable"] = metricsAvailable;
    return JsonObject{{"ok", true}, {"result", result}};
  }

  if (method == "tile.get") {
    if (!inWorld)
      return notInWorld();
    if (!params.contains("x") || !params.contains("y"))
      return missingParam("x,y required");
    int x = params.getInt("x");
    int y = params.getInt("y");
    String layerName = params.getString("layer", "foreground");
    TileLayer layer = TileLayer::Foreground;
    if (layerName.equalsIgnoreCase("background"))
      layer = TileLayer::Background;
    else if (!layerName.equalsIgnoreCase("foreground"))
      return AgentUi::errorResult(Json(), "missing_param", String("layer must be foreground|background"));
    int radius = (int)clamp(params.getInt("radius", 0), (int64_t)0, (int64_t)7);
    JsonArray include = params.getArray("include", JsonArray{"material", "mod", "liquid"});
    HashSet<String> want;
    for (auto const& v : include)
      want.add(v.toString());
    if (want.empty()) {
      want.add("material");
      want.add("mod");
      want.add("liquid");
    }

    JsonArray cells;
    for (int dy = -radius; dy <= radius; ++dy) {
      for (int dx = -radius; dx <= radius; ++dx) {
        Vec2I pos{x + dx, y + dy};
        bool loaded = world->tileLoaded(pos);
        JsonObject cell{{"x", pos[0]}, {"y", pos[1]}, {"loaded", loaded},
            {"layer", layer == TileLayer::Foreground ? "foreground" : "background"}};
        if (loaded) {
          if (want.contains("material"))
            cell["material"] = materialJson(world->material(pos, layer));
          if (want.contains("mod"))
            cell["mod"] = modJson(world->mod(pos, layer));
          if (want.contains("liquid")) {
            auto liq = world->liquidLevel(pos);
            if (liq.liquid != EmptyLiquidId) {
              Json liquidIdJson = (int64_t)liq.liquid;
              try {
                if (m_root)
                  liquidIdJson = m_root->liquidsDatabase()->liquidName(liq.liquid);
              } catch (...) {
              }
              cell["liquid"] = JsonObject{{"id", liquidIdJson}, {"level", liq.level}};
            } else {
              cell["liquid"] = Json();
            }
          }
          if (want.contains("occupied"))
            cell["occupied"] = world->tileIsOccupied(pos, layer);
          if (want.contains("protected"))
            cell["protected"] = world->isTileProtected(pos);
        }
        cells.append(cell);
      }
    }

    if (radius == 0 && cells.size() == 1 && !cells[0].getBool("loaded"))
      return AgentUi::errorResult(Json(), "not_loaded", String(strf("tile {},{}", x, y)));
    return JsonObject{{"ok", true}, {"result", JsonObject{{"cells", cells}}}};
  }

  // G-W2b — player-path tile.damage. DenseUint32 OFF.
  if (method == "tile.damage") {
    if (!inWorld)
      return notInWorld();
    if (inputBlocked())
      return AgentUi::errorResult(Json(), "input_blocked");
    if (!params.contains("x") || !params.contains("y"))
      return missingParam("x,y required");
    int x = params.getInt("x");
    int y = params.getInt("y");
    String layerName = params.getString("layer", "foreground");
    TileLayer layer = TileLayer::Foreground;
    if (layerName.equalsIgnoreCase("background"))
      layer = TileLayer::Background;
    else if (!layerName.equalsIgnoreCase("foreground"))
      return AgentUi::errorResult(Json(), "missing_param", String("layer must be foreground|background"));
    float amount = params.getFloat("amount", 1.0f);
    unsigned harvestLevel = (unsigned)clamp(params.getInt("harvestLevel", 1), (int64_t)0, (int64_t)99);
    int radius = (int)clamp(params.getInt("radius", 0), (int64_t)0, (int64_t)3);
    String typeName = params.getString("type", "blockish").toLower();
    if (typeName == "protected")
      return AgentUi::errorResult(Json(), "missing_param", String("type protected not allowed"));
    TileDamageType dtype = TileDamageType::Blockish;
    try {
      dtype = TileDamageTypeNames.getLeft(typeName);
    } catch (...) {
      return AgentUi::errorResult(Json(), "missing_param",
          String("type must be plantish|blockish|beamish|explosive|fire|tilling"));
    }
    if (dtype == TileDamageType::Protected)
      return AgentUi::errorResult(Json(), "missing_param", String("type protected not allowed"));

    List<Vec2I> positions;
    for (int dy = -radius; dy <= radius; ++dy) {
      for (int dx = -radius; dx <= radius; ++dx)
        positions.append(Vec2I{x + dx, y + dy});
    }
    if (radius == 0 && !world->tileLoaded(Vec2I{x, y}))
      return AgentUi::errorResult(Json(), "not_loaded", String(strf("tile {},{}", x, y)));

    TileDamage damage(dtype, amount, harvestLevel);
    auto res = world->damageTiles(positions, layer, player->position(), damage, player->entityId());
    String resName = "none";
    if (res == TileDamageResult::Normal)
      resName = "normal";
    else if (res == TileDamageResult::Protected)
      resName = "protected";
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"x", x}, {"y", y},
                {"layer", layer == TileLayer::Foreground ? "foreground" : "background"},
                {"damageResult", resName}, {"tilesHit", (int64_t)positions.size()},
                {"protected", res == TileDamageResult::Protected}}}};
  }

  // NG-TILESET — tile.set write material via PlaceMaterial / modifyTile. DenseUint32 OFF · ¬mouse.
  if (method == "tile.set") {
    if (!inWorld)
      return notInWorld();
    bool dryRun = params.getBool("dryRun", false);
    if (!dryRun && inputBlocked())
      return AgentUi::errorResult(Json(), "input_blocked");
    if (!params.contains("x") || !params.contains("y"))
      return missingParam("x,y required");
    if (!params.contains("material"))
      return missingParam("material required");
    int x = params.getInt("x");
    int y = params.getInt("y");
    Vec2I pos{x, y};
    String layerName = params.getString("layer", "foreground");
    PlaceMaterial placeMaterial;
    if (layerName.equalsIgnoreCase("background"))
      placeMaterial.layer = TileLayer::Background;
    else if (layerName.equalsIgnoreCase("foreground"))
      placeMaterial.layer = TileLayer::Foreground;
    else
      return AgentUi::errorResult(Json(), "missing_param", String("layer must be foreground|background"));

    if (!m_root)
      return AgentUi::errorResult(Json(), "not_in_world", String("no root"));
    auto materialDatabase = m_root->materialDatabase();
    if (!materialDatabase)
      return AgentUi::errorResult(Json(), "not_in_world", String("no materialDatabase"));

    MaterialId matId = NullMaterialId;
    Json materialParam = params.get("material");
    try {
      if (materialParam.isType(Json::Type::String)) {
        String matName = materialParam.toString();
        if (matName.equalsIgnoreCase("empty"))
          matId = EmptyMaterialId;
        else
          matId = materialDatabase->materialId(matName);
      } else if (materialParam.isType(Json::Type::Int) || materialParam.isType(Json::Type::Float)) {
        matId = (MaterialId)materialParam.toInt();
      } else {
        return AgentUi::errorResult(Json(), "missing_param", String("material must be name|id"));
      }
    } catch (...) {
      return AgentUi::errorResult(Json(), "not_found", String("unknown material"));
    }
    if (matId == NullMaterialId || !materialDatabase->isValidMaterialId(matId))
      return AgentUi::errorResult(Json(), "not_found", String("unknown material"));
    placeMaterial.material = matId;

    if (params.contains("hueShift"))
      placeMaterial.materialHueShift = (MaterialHue)clamp(params.getInt("hueShift"), (int64_t)0, (int64_t)255);
    bool allowOverlap = params.getBool("allowOverlap", false);

    if (!world->tileLoaded(pos))
      return AgentUi::errorResult(Json(), "not_loaded", String(strf("tile {},{}", x, y)));
    if (world->isTileProtected(pos))
      return AgentUi::errorResult(Json(), "denied", String(strf("protected {},{}", x, y)));

    bool canPlace = world->canModifyTile(pos, placeMaterial, allowOverlap);
    if (dryRun) {
      return JsonObject{{"ok", true},
          {"result",
              JsonObject{{"x", x}, {"y", y},
                  {"layer", placeMaterial.layer == TileLayer::Foreground ? "foreground" : "background"},
                  {"material", materialJson(matId)}, {"wouldPlace", canPlace}, {"dryRun", true},
                  {"protected", false}}}};
    }
    if (!canPlace)
      return AgentUi::errorResult(Json(), "denied", String(strf("cannot place {},{}", x, y)));
    bool placed = world->modifyTile(pos, placeMaterial, allowOverlap);
    if (!placed)
      return AgentUi::errorResult(Json(), "denied", String(strf("modifyTile failed {},{}", x, y)));
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"x", x}, {"y", y},
                {"layer", placeMaterial.layer == TileLayer::Foreground ? "foreground" : "background"},
                {"material", materialJson(matId)}, {"placed", true}, {"dryRun", false},
                {"after", materialJson(world->material(pos, placeMaterial.layer))}}}};
  }

  // G-W2c — tile.scan paginated region dump (DenseUint32 OFF).
  if (method == "tile.scan") {
    if (!inWorld)
      return notInWorld();
    if (!params.contains("x0") || !params.contains("y0") || !params.contains("x1") || !params.contains("y1"))
      return missingParam("x0,y0,x1,y1 required");
    int x0 = params.getInt("x0");
    int y0 = params.getInt("y0");
    int x1 = params.getInt("x1");
    int y1 = params.getInt("y1");
    if (x1 < x0)
      std::swap(x0, x1);
    if (y1 < y0)
      std::swap(y0, y1);
    int64_t area = (int64_t)(x1 - x0 + 1) * (int64_t)(y1 - y0 + 1);
    if (area <= 0 || area > 1024)
      return AgentUi::errorResult(Json(), "out_of_range", String("bbox cells must be 1..1024"));
    String layerName = params.getString("layer", "foreground");
    TileLayer layer = TileLayer::Foreground;
    if (layerName.equalsIgnoreCase("background"))
      layer = TileLayer::Background;
    else if (!layerName.equalsIgnoreCase("foreground"))
      return AgentUi::errorResult(Json(), "missing_param", String("layer must be foreground|background"));
    int limit = (int)clamp(params.getInt("limit", 256), (int64_t)1, (int64_t)256);
    int cursor = (int)clamp(params.getInt("cursor", 0), (int64_t)0, (int64_t)area);
    JsonArray include = params.getArray("include", JsonArray{"material", "mod", "liquid", "collision"});
    HashSet<String> want;
    for (auto const& v : include)
      want.add(v.toString());
    if (want.empty()) {
      want.add("material");
      want.add("mod");
      want.add("liquid");
      want.add("collision");
    }

    JsonArray cells;
    int skippedUnloaded = 0;
    int width = x1 - x0 + 1;
    int i = cursor;
    while (i < (int)area && (int)cells.size() < limit) {
      int x = x0 + (i % width);
      int y = y0 + (i / width);
      ++i;
      Vec2I pos{x, y};
      bool loaded = world->tileLoaded(pos);
      if (!loaded) {
        ++skippedUnloaded;
        continue;
      }
      JsonObject cell{{"x", pos[0]}, {"y", pos[1]}, {"loaded", true},
          {"layer", layer == TileLayer::Foreground ? "foreground" : "background"}};
      if (want.contains("material"))
        cell["material"] = materialJson(world->material(pos, layer));
      if (want.contains("mod"))
        cell["mod"] = modJson(world->mod(pos, layer));
      if (want.contains("liquid")) {
        auto liq = world->liquidLevel(pos);
        if (liq.liquid != EmptyLiquidId) {
          Json liquidIdJson = (int64_t)liq.liquid;
          try {
            if (m_root)
              liquidIdJson = m_root->liquidsDatabase()->liquidName(liq.liquid);
          } catch (...) {
          }
          cell["liquid"] = JsonObject{{"id", liquidIdJson}, {"level", liq.level}};
        } else {
          cell["liquid"] = Json();
        }
      }
      if (want.contains("collision")) {
        bool solid = world->pointTileCollision(Vec2F(pos[0] + 0.5f, pos[1] + 0.5f));
        cell["collision"] = solid ? "solid" : "empty";
      }
      if (want.contains("occupied"))
        cell["occupied"] = world->tileIsOccupied(pos, layer);
      if (want.contains("protected"))
        cell["protected"] = world->isTileProtected(pos);
      cells.append(move(cell));
    }
    int nextCursor = i;
    bool truncated = nextCursor < (int)area;
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"cells", move(cells)}, {"count", (int64_t)cells.size()},
                {"nextCursor", (int64_t)nextCursor}, {"truncated", truncated},
                {"skippedUnloaded", (int64_t)skippedUnloaded},
                {"layer", layer == TileLayer::Foreground ? "foreground" : "background"}}}};
  }

  // G-W4c/G-W4d / NG-PATH — play.goto thin|deep + agent path[] + sticky follow (¬PlatformerA* · DenseUint32 OFF).
  if (method == "play.goto") {
    if (!inWorld)
      return notInWorld();
    bool dryRun = params.getBool("dryRun", false);
    bool follow = params.getBool("follow", false);
    bool resume = params.getBool("resume", false);
    // N1: explicit follow:false clears sticky (wins over resume on same call).
    if (params.contains("follow") && !follow) {
      m_agentPlayGotoFollow.reset();
      m_agentPlayMoveArm.reset();
    }
    // D-C / NG.5: resume with live session continues sticky (ACEITA P5 · following:true).
    if (resume && m_agentPlayGotoFollow)
      follow = true;
    if (!dryRun && inputBlocked())
      return AgentUi::errorResult(Json(), "input_blocked");

    Vec2F dest;
    bool haveTo = params.contains("to") && params.get("to").isType(Json::Type::Object);
    if (haveTo) {
      auto toObj = params.getObject("to");
      if (!toObj.contains("x") || !toObj.contains("y"))
        return missingParam("to.x,to.y required");
      dest = Vec2F(toObj.get("x").toFloat(), toObj.get("y").toFloat());
    } else if ((resume || follow) && m_agentPlayGotoFollow) {
      dest = m_agentPlayGotoFollow->dest;
    } else if (resume) {
      // OT-378: P5 ACEITA — tipado (≠ missing_param genérico).
      return AgentUi::errorResult(Json(), "no_follow_session",
          String("resume requires active follow session (follow while !playerReached)"));
    } else {
      return missingParam("to:{x,y} required (or resume/follow with session)");
    }

    String planner = params.getString("planner",
        m_agentPlayGotoFollow ? m_agentPlayGotoFollow->planner : String("thin"))
                         .toLower();
    if (planner != "thin" && planner != "deep")
      return missingParam("planner must be thin|deep");

    int budgetCap = planner == "deep" ? 512 : 120;
    int budget = (int)clamp(params.getInt("budget",
            m_agentPlayGotoFollow ? m_agentPlayGotoFollow->budget : (planner == "deep" ? 256 : 60)),
        (int64_t)1, (int64_t)budgetCap);
    int stepTicks = (int)clamp(params.getInt("stepTicks",
            m_agentPlayGotoFollow ? m_agentPlayGotoFollow->stepTicks : 4),
        (int64_t)1, (int64_t)8);
    float tolerance = params.getFloat("tolerance",
        m_agentPlayGotoFollow ? m_agentPlayGotoFollow->tolerance : 1.5f);
    if (tolerance < 0.1f || tolerance > 32.f)
      return AgentUi::errorResult(Json(), "out_of_range", String("tolerance must be 0.1..32"));
    String mode = params.getString("mode",
        m_agentPlayGotoFollow ? m_agentPlayGotoFollow->mode : String("run"))
                      .toLower();
    bool shift = true;
    if (mode == "walk")
      shift = false;
    else if (mode == "run")
      shift = true;
    else if (mode == "jump")
      shift = true;
    else
      return missingParam("mode must be walk|run|jump");

    Vec2F from = player->position();
    auto dist2 = [&](Vec2F a, Vec2F b) {
      float dx = a[0] - b[0];
      float dy = a[1] - b[1];
      return dx * dx + dy * dy;
    };
    float tol2 = tolerance * tolerance;
    // OT-378: reached wire = playerReached (ACEITA); pathReached is path-cursor vs to.
    if (dist2(from, dest) <= tol2) {
      m_agentPlayGotoFollow.reset();
      return JsonObject{{"ok", true},
          {"result",
              JsonObject{{"from", vec2fJson(from)}, {"to", vec2fJson(dest)}, {"path", JsonArray{}},
                  {"stepsArmed", 0}, {"reached", true}, {"playerReached", true},
                  {"pathReached", true}, {"blocked", false}, {"mode", mode},
                  {"pos", vec2fJson(from)}, {"dryRun", dryRun}, {"following", false},
                  {"pathIndex", 0}, {"planner", planner}, {"side", "host"}}}};
    }

    auto blockedAt = [&](Vec2F p) -> bool {
      Vec2I tile = Vec2I::floor(p);
      if (!world->tileLoaded(tile))
        return true;
      return world->pointTileCollision(p);
    };

    // NG-PATH: optional agent-supplied waypoints (agent-side A* via MCP pathfind).
    List<Vec2F> agentWaypoints;
    bool haveAgentPath = false;
    if (params.contains("path") && params.get("path").isType(Json::Type::Array)) {
      haveAgentPath = true;
      for (auto const& node : params.getArray("path")) {
        if (!node.isType(Json::Type::Object))
          continue;
        auto o = node.toObject();
        if (!o.contains("x") || !o.contains("y"))
          continue;
        agentWaypoints.append(Vec2F(o.get("x").toFloat(), o.get("y").toFloat()));
      }
    } else if (resume && m_agentPlayGotoFollow && !m_agentPlayGotoFollow->waypoints.empty()) {
      haveAgentPath = true;
      agentWaypoints = m_agentPlayGotoFollow->waypoints;
    }

    JsonArray path;
    Vec2F cursor = from;
    bool blocked = false;
    String side = haveAgentPath ? String("agent") : String("host");

    int agentPathIndexStart = 0;
    if (haveAgentPath) {
      // F3: one WP at a time — skip WPs player already reached; ¬consume whole path.
      agentPathIndexStart = m_agentPlayGotoFollow ? m_agentPlayGotoFollow->pathIndex : 0;
      agentPathIndexStart = clamp(agentPathIndexStart, 0, (int)agentWaypoints.size());
      while (agentPathIndexStart < (int)agentWaypoints.size()
          && dist2(from, agentWaypoints[agentPathIndexStart]) <= tol2)
        ++agentPathIndexStart;
      if (agentPathIndexStart < (int)agentWaypoints.size()) {
        Vec2F wp = agentWaypoints[agentPathIndexStart];
        if (blockedAt(Vec2F(wp[0], wp[1] + 0.5f))) {
          blocked = true;
        } else {
          cursor = wp;
          path.append(JsonObject{{"x", cursor[0]}, {"y", cursor[1]}});
        }
      }
    } else if (planner == "deep") {
      // Host-side bounded A* on tile collision (¬PlatformerA* · DenseUint32 OFF).
      Vec2I start = Vec2I::floor(from);
      Vec2I goal = Vec2I::floor(dest);
      HashMap<Vec2I, Vec2I> came;
      HashMap<Vec2I, float> gScore;
      struct Node {
        Vec2I p;
        float f;
      };
      std::vector<Node> open;
      auto h = [&](Vec2I a) {
        return (float)max(abs(a[0] - goal[0]), abs(a[1] - goal[1]));
      };
      gScore[start] = 0.f;
      open.push_back(Node{start, h(start)});
      HashSet<Vec2I> closed;
      bool found = false;
      Vec2I foundAt = start;
      int explored = 0;
      while (!open.empty() && explored < budget) {
        size_t best = 0;
        for (size_t i = 1; i < open.size(); ++i) {
          if (open[i].f < open[best].f)
            best = i;
        }
        Node cur = open[best];
        open[best] = open.back();
        open.pop_back();
        if (closed.contains(cur.p))
          continue;
        closed.add(cur.p);
        ++explored;
        if (cur.p == goal) {
          found = true;
          foundAt = cur.p;
          break;
        }
        static int const dirs[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
        for (auto const& d : dirs) {
          Vec2I np{cur.p[0] + d[0], cur.p[1] + d[1]};
          if (closed.contains(np))
            continue;
          Vec2F probe(np[0] + 0.5f, np[1] + 0.5f);
          if (blockedAt(probe))
            continue;
          if (d[0] != 0 && d[1] != 0) {
            if (blockedAt(Vec2F(cur.p[0] + d[0] + 0.5f, cur.p[1] + 0.5f))
                || blockedAt(Vec2F(cur.p[0] + 0.5f, cur.p[1] + d[1] + 0.5f)))
              continue;
          }
          float stepCost = (d[0] != 0 && d[1] != 0) ? 1.414f : 1.f;
          float tentative = gScore[cur.p] + stepCost;
          if (gScore.contains(np) && tentative >= gScore[np])
            continue;
          came[np] = cur.p;
          gScore[np] = tentative;
          open.push_back(Node{np, tentative + h(np)});
        }
      }
      if (found) {
        List<Vec2I> rev;
        Vec2I c = foundAt;
        while (c != start) {
          rev.append(c);
          if (!came.contains(c))
            break;
          c = came[c];
        }
        for (size_t ri = rev.size(); ri > 0; --ri) {
          auto const& p = rev[ri - 1];
          cursor = Vec2F(p[0] + 0.5f, p[1] + 0.5f);
          path.append(JsonObject{{"x", cursor[0]}, {"y", cursor[1]}});
        }
        if (!path.empty())
          path[path.size() - 1] = JsonObject{{"x", dest[0]}, {"y", dest[1]}};
      } else {
        blocked = true;
      }
    } else {
      // thin greedy (G-W4c)
      for (int step = 0; step < budget; ++step) {
        if (dist2(cursor, dest) <= tol2)
          break;
        float dx = dest[0] - cursor[0];
        float dy = dest[1] - cursor[1];
        float sx = dx == 0.f ? 0.f : (dx > 0.f ? 1.f : -1.f);
        float sy = dy == 0.f ? 0.f : (dy > 0.f ? 1.f : -1.f);
        if (fabs(dx) < 0.5f)
          sx = 0.f;
        if (fabs(dy) < 0.5f)
          sy = 0.f;
        if (sx == 0.f && sy == 0.f)
          break;

        Vec2F candidates[3] = {cursor + Vec2F(sx, sy), cursor + Vec2F(sx, 0.f), cursor + Vec2F(0.f, sy)};
        bool advanced = false;
        for (auto const& next : candidates) {
          if (next[0] == cursor[0] && next[1] == cursor[1])
            continue;
          Vec2F probe(next[0], next[1] + 0.5f);
          if (blockedAt(probe))
            continue;
          cursor = next;
          path.append(JsonObject{{"x", cursor[0]}, {"y", cursor[1]}});
          advanced = true;
          break;
        }
        if (!advanced) {
          blocked = true;
          break;
        }
      }
    }

    // OT-378 sticky: pathReached = path-cursor vs to; playerReached = player vs to (ACEITA `reached`).
    bool pathReached = dist2(cursor, dest) <= tol2;
    bool playerReached = dist2(from, dest) <= tol2;
    int stepsArmed = 0;
    int pathIndex = haveAgentPath ? agentPathIndexStart
                                  : (m_agentPlayGotoFollow ? m_agentPlayGotoFollow->pathIndex : 0);
    // F3: stay on current WP index (advance only when player near WP in sticky tick / skip-near).
    int nextPathIndex = pathIndex;
    if (!haveAgentPath && !path.empty()) {
      // Host deep/thin: session starts at first remaining WP (0 after near-skip on rebuild).
      nextPathIndex = 0;
      while (nextPathIndex < (int)path.size()) {
        Vec2F wp(path[nextPathIndex].getFloat("x"), path[nextPathIndex].getFloat("y"));
        if (dist2(from, wp) <= tol2)
          ++nextPathIndex;
        else
          break;
      }
    }

    auto armPreferDir = [](AgentPlayMoveArm& arm, Vec2F delta, String const& modeName, bool shiftFlag) {
      arm.shift = shiftFlag;
      if (modeName == "jump") {
        arm.kind = AgentPlayMoveArm::Kind::Dir;
        arm.dir = "jump";
        return;
      }
      float adx = fabs(delta[0]);
      float ady = fabs(delta[1]);
      float const eps = 0.05f;
      if (adx >= ady && adx > eps) {
        arm.kind = AgentPlayMoveArm::Kind::Dir;
        arm.dir = delta[0] < 0.f ? "left" : "right";
      } else if (ady > eps) {
        arm.kind = AgentPlayMoveArm::Kind::Dir;
        arm.dir = delta[1] < 0.f ? "down" : "up";
      } else {
        arm.kind = AgentPlayMoveArm::Kind::Vector;
        arm.vector = delta;
      }
    };

    // Arm one WP (or dest if past-end) — F2 prefer Dir so KBM clear ¬kills motion.
    if (!dryRun && !blocked && !playerReached && (!path.empty() || haveAgentPath || follow || resume)) {
      Vec2F aimPoint = dest;
      if (haveAgentPath && agentPathIndexStart < (int)agentWaypoints.size()) {
        aimPoint = agentWaypoints[agentPathIndexStart];
      } else if (!path.empty()) {
        int aimIdx = clamp(nextPathIndex, 0, (int)path.size() - 1);
        aimPoint = Vec2F(path[aimIdx].getFloat("x"), path[aimIdx].getFloat("y"));
      }
      AgentPlayMoveArm arm;
      armPreferDir(arm, aimPoint - from, mode, shift);
      stepsArmed = 1;
      arm.ticksRemaining = clamp(max(stepTicks, 1) * 4, 1, 120);
      m_agentPlayMoveArm = arm;
    }
    // Arm sticky while player still short of dest — even if pathReached (last WP ≈ to).
    bool armFollow = !dryRun && follow && !blocked && !playerReached
        && (stepsArmed > 0 || !path.empty() || haveAgentPath || m_agentPlayGotoFollow.isValid());
    if (armFollow) {
      AgentPlayGotoFollow fol;
      fol.dest = dest;
      fol.mode = mode;
      fol.shift = shift;
      fol.budget = budget;
      fol.stepTicks = stepTicks;
      fol.tolerance = tolerance;
      fol.pathIndex = max(nextPathIndex, 0);
      fol.active = true;
      fol.planner = planner;
      if (haveAgentPath) {
        fol.waypoints = agentWaypoints;
        fol.pathIndex = agentPathIndexStart;
      } else {
        for (auto const& n : path) {
          auto o = n.toObject();
          fol.waypoints.append(Vec2F(o.get("x").toFloat(), o.get("y").toFloat()));
        }
        fol.pathIndex = nextPathIndex;
      }
      m_agentPlayGotoFollow = fol;
    } else if (playerReached || blocked) {
      m_agentPlayGotoFollow.reset();
    }

    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"from", vec2fJson(from)}, {"to", vec2fJson(dest)}, {"path", move(path)},
                {"stepsArmed", stepsArmed}, {"reached", playerReached},
                {"playerReached", playerReached}, {"pathReached", pathReached},
                {"blocked", blocked}, {"mode", mode},
                {"pos", vec2fJson(player->position())}, {"dryRun", dryRun},
                {"budget", budget}, {"stepTicks", stepTicks},
                {"following", follow && m_agentPlayGotoFollow.isValid()},
                {"pathIndex", m_agentPlayGotoFollow ? m_agentPlayGotoFollow->pathIndex : pathIndex},
                {"planner", planner}, {"side", side}}}};
  }

  if (method == "play.move" || method == "play.aim" || method == "play.use" || method == "play.interact"
      || method == "play.equip" || method == "play.place" || method == "play.mine"
      || method == "play.target" || method == "play.pickup" || method == "play.mount"
      || method == "play.dismount") {
    if (!inWorld)
      return notInWorld();
    // G-W7b: dryRun interact bypasses pane/cinematic inputBlocked for inspection.
    bool dryInteract = method == "play.interact" && params.getBool("dryRun", false);
    if (!dryInteract && inputBlocked())
      return AgentUi::errorResult(Json(), "input_blocked");

    if (method == "play.aim" || method == "play.target") {
      // G-W7d — entityId / preferHostile aim lock.
      Vec2F aim;
      Maybe<EntityId> lockedId;
      bool locked = false;
      if (params.contains("entityId") && !params.get("entityId").isNull()) {
        EntityId eid = params.getInt("entityId");
        auto e = world->entity(eid);
        if (!e)
          return AgentUi::errorResult(Json(), "nothing_in_range", String(strf("entityId {}", eid)));
        aim = e->position();
        lockedId = eid;
        locked = true;
      } else if (params.getBool("preferHostile", false) || method == "play.target") {
        float radius = clamp(params.getFloat("radius", 24.f), 0.f, 64.f);
        RectF region(player->position() - Vec2F::filled(radius), player->position() + Vec2F::filled(radius));
        EntityPtr best;
        float bestDist = radius + 1.f;
        auto playerTeam = player->getTeam();
        for (auto const& e : world->entityQuery(region)) {
          if (!e || e->entityId() == player->entityId())
            continue;
          if (!playerTeam.canDamage(e->getTeam(), false))
            continue;
          float dist = world->geometry().diff(e->position(), player->position()).magnitude();
          if (dist < bestDist) {
            bestDist = dist;
            best = e;
          }
        }
        if (!best)
          return AgentUi::errorResult(Json(), "nothing_in_range", String("no hostile in radius"));
        aim = best->position();
        lockedId = best->entityId();
        locked = true;
      } else if (params.contains("x") && params.contains("y")) {
        aim = Vec2F(params.getFloat("x"), params.getFloat("y"));
      } else if (params.contains("dx") && params.contains("dy")) {
        aim = player->position() + Vec2F(params.getFloat("dx"), params.getFloat("dy"));
      } else {
        return missingParam("entityId|preferHostile|x,y|dx,dy required");
      }
      player->aim(aim);
      JsonObject result{{"aim", vec2fJson(player->aimPosition())}, {"locked", locked}};
      if (lockedId)
        result["entityId"] = *lockedId;
      return JsonObject{{"ok", true}, {"result", result}};
    }

    if (method == "play.pickup") {
      // G-W5c — take nearest ItemDrop via WorldClient player path.
      float radius = clamp(params.getFloat("radius", 4.f), 0.f, 16.f);
      int limit = (int)clamp(params.getInt("limit", 1), (int64_t)1, (int64_t)8);
      RectF region(player->position() - Vec2F::filled(radius), player->position() + Vec2F::filled(radius));
      struct Hit {
        ItemDropPtr drop;
        float distance;
      };
      List<Hit> hits;
      for (auto const& e : world->entityQuery(region)) {
        auto drop = as<ItemDrop>(e);
        if (!drop || !drop->canTake())
          continue;
        float dist = world->geometry().diff(drop->position(), player->position()).magnitude();
        if (dist > radius)
          continue;
        hits.append(Hit{drop, dist});
      }
      sort(hits, [](Hit const& a, Hit const& b) {
        if (a.distance != b.distance)
          return a.distance < b.distance;
        return a.drop->entityId() < b.drop->entityId();
      });
      JsonArray taken;
      int n = 0;
      for (auto const& h : hits) {
        if (n >= limit)
          break;
        if (world->requestItemDropTake(h.drop->entityId())) {
          JsonObject row{{"entityId", h.drop->entityId()}, {"distance", h.distance}};
          if (auto item = h.drop->item())
            row["name"] = item->name();
          taken.append(move(row));
          ++n;
        }
      }
      if (taken.empty())
        return AgentUi::errorResult(Json(), "nothing_in_range", String("no takeable itemDrop"));
      return JsonObject{{"ok", true},
          {"result", JsonObject{{"taken", move(taken)}, {"count", n}, {"radius", radius}}}};
    }

    if (method == "play.use") {
      String hand = params.getString("hand", "primary").toLower();
      String action = params.getString("action", "fire").toLower();
      if (hand != "primary" && hand != "alt")
        return missingParam("hand must be primary|alt");
      // G-W3b — holdTicks continuous + optional burst (1–8 fire/end cycles).
      int burst = (int)clamp(params.getInt("burst", 1), (int64_t)1, (int64_t)8);
      int hold = (int)clamp(params.getInt("holdTicks", 1), (int64_t)1, (int64_t)60);
      if (action == "fire") {
        for (int b = 0; b < burst; ++b) {
          if (hand == "alt")
            player->beginAltFire();
          else
            player->beginPrimaryFire();
          if (b + 1 < burst || hold <= 1) {
            if (hand == "alt")
              player->endAltFire();
            else
              player->endPrimaryFire();
          }
        }
        if (hold > 1) {
          m_agentPlayFireHand = hand;
          m_agentPlayFireHoldTicks = hold - 1;
        } else {
          m_agentPlayFireHand.reset();
          m_agentPlayFireHoldTicks = 0;
        }
      } else if (action == "end") {
        if (hand == "alt")
          player->endAltFire();
        else
          player->endPrimaryFire();
        m_agentPlayFireHand.reset();
        m_agentPlayFireHoldTicks = 0;
      } else if (action == "trigger") {
        player->beginTrigger();
      } else if (action == "endtrigger" || action == "end_trigger") {
        player->endTrigger();
      } else {
        return missingParam("action must be fire|end|trigger|endTrigger");
      }
      JsonObject result{{"hand", hand}, {"action", action}, {"aim", vec2fJson(player->aimPosition())},
          {"holdTicks", hold}, {"burst", burst}};
      return JsonObject{{"ok", true}, {"result", result}};
    }

    if (method == "play.move") {
      // G-W4b — mode / to:{x,y} deepen; keep P0 dir|dx,dy.
      // NG.5 D3: interrupt mid sticky — overwrite move arm only; ¬reset m_agentPlayGotoFollow.
      bool dryRun = params.getBool("dryRun", false);
      int budget = (int)clamp(params.getInt("budget", params.getInt("ticks", 1)), (int64_t)1, (int64_t)60);
      int ticks = (int)clamp(params.getInt("ticks", budget), (int64_t)1, (int64_t)budget);
      bool shift = params.getBool("shift", false);
      String mode = params.getString("mode", "").toLower();
      if (mode == "walk")
        shift = false;
      else if (mode == "run")
        shift = true;
      else if (mode == "jump") {
        // jump mode arms a jump dir if no other motion specified below
      } else if (!mode.empty() && mode != "walk" && mode != "run" && mode != "jump") {
        return missingParam("mode must be walk|run|jump");
      }

      bool hasTo = params.contains("to") && params.get("to").isType(Json::Type::Object);
      bool hasDir = params.contains("dir");
      bool hasVec = params.contains("dx") && params.contains("dy");
      int exclusive = (hasTo ? 1 : 0) + (hasDir ? 1 : 0) + (hasVec ? 1 : 0);
      if (exclusive > 1)
        return missingParam("to, dir, and dx/dy are mutually exclusive");
      if (exclusive == 0 && mode != "jump")
        return missingParam("dir or dx,dy or to required");

      AgentPlayMoveArm arm;
      arm.shift = shift;
      arm.ticksRemaining = ticks;
      Maybe<Vec2F> targetPos;
      if (hasTo) {
        auto to = params.getObject("to");
        if (!to.contains("x") || !to.contains("y"))
          return missingParam("to.x,to.y required");
        Vec2F dest(to.get("x").toFloat(), to.get("y").toFloat());
        targetPos = dest;
        Vec2F delta = dest - player->position();
        arm.kind = AgentPlayMoveArm::Kind::Vector;
        arm.vector = delta;
      } else if (hasDir) {
        String dir = params.getString("dir").toLower();
        if (dir != "left" && dir != "right" && dir != "up" && dir != "down" && dir != "jump")
          return missingParam("dir must be left|right|up|down|jump");
        arm.kind = AgentPlayMoveArm::Kind::Dir;
        arm.dir = dir;
      } else if (hasVec) {
        arm.kind = AgentPlayMoveArm::Kind::Vector;
        arm.vector = Vec2F(params.getFloat("dx"), params.getFloat("dy"));
      } else {
        // mode=jump alone
        arm.kind = AgentPlayMoveArm::Kind::Dir;
        arm.dir = "jump";
      }
      if (mode == "jump" && arm.kind == AgentPlayMoveArm::Kind::Dir && arm.dir != "jump") {
        // Keep lateral dir; jump is applied once via ticks with jump intent —
        // for simplicity arm jump when mode=jump and dir is lateral: use vector + jump tick.
        // Prefer: first tick jump by setting dir=jump if no lateral; else keep dir (agent can jump separately).
      }

      if (!dryRun) {
        m_agentPlayMoveArm = arm;
        AgentUi::logInputEvent("arm",
            JsonObject{{"arm", String("move")},
                {"mode", arm.kind == AgentPlayMoveArm::Kind::Dir ? String("Dir") : String("Vector")},
                {"dir", arm.kind == AgentPlayMoveArm::Kind::Dir ? arm.dir : String("vector")},
                {"ticks", arm.ticksRemaining}, {"source", String("agent")}});
      }
      Vec2F pos = player->position();
      bool reached = false;
      if (targetPos) {
        float dx = pos[0] - (*targetPos)[0];
        float dy = pos[1] - (*targetPos)[1];
        reached = dx * dx + dy * dy < 0.75f * 0.75f;
      }
      JsonObject result{{"armedTicks", dryRun ? 0 : ticks}, {"pos", vec2fJson(pos)},
          {"dir", arm.kind == AgentPlayMoveArm::Kind::Dir ? arm.dir : String("vector")},
          {"reached", reached}, {"dryRun", dryRun},
          {"stickyHeld", m_agentPlayGotoFollow.isValid()}};
      if (m_agentPlayGotoFollow)
        result["pathIndex"] = m_agentPlayGotoFollow->pathIndex;
      if (!mode.empty())
        result["mode"] = mode;
      if (targetPos)
        result["target"] = vec2fJson(*targetPos);
      return JsonObject{{"ok", true}, {"result", result}};
    }

    if (method == "play.interact") {
      bool preferInteractive = params.getBool("preferInteractive", true);
      bool includeNearby = params.getBool("includeNearby", true);
      bool requireReachable = params.getBool("requireReachable", true);
      bool requireInteractive = params.getBool("requireInteractive", true);
      bool dryRun = params.getBool("dryRun", false);
      float radius = player->interactRadius();

      InteractiveEntityPtr target;
      bool reachable = false;
      if (params.contains("entityId") && !params.get("entityId").isNull()) {
        EntityId eid = params.getInt("entityId");
        target = as<InteractiveEntity>(world->entity(eid));
        if (!target)
          return AgentUi::errorResult(Json(), "nothing_in_range", String(strf("entityId {}", eid)));
        if (requireInteractive && !target->isInteractive())
          return AgentUi::errorResult(Json(), "nothing_in_range", String(strf("entityId {} not interactive", eid)));
        reachable = player->isAdmin() || world->canReachEntity(player->position(), radius, eid, preferInteractive);
        if (requireReachable && !reachable)
          return AgentUi::errorResult(Json(), "out_of_range", String(strf("entityId {}", eid)));
      } else {
        target = player->bestInteractionEntity(includeNearby);
        if (!target)
          return AgentUi::errorResult(Json(), "nothing_in_range");
        reachable = true;
      }

      bool queued = false;
      if (!dryRun) {
        player->interactWithEntity(target);
        queued = true;
      }

      JsonObject result{{"entityId", target->entityId()}, {"queued", queued}, {"reachable", reachable},
          {"interactive", target->isInteractive()}, {"interactRadius", radius},
          {"preferInteractive", preferInteractive}, {"includeNearby", includeNearby}, {"dryRun", dryRun}};
      try {
        String n = target->name();
        if (!n.empty())
          result["name"] = n;
      } catch (...) {
      }
      return JsonObject{{"ok", true}, {"result", result}};
    }

    if (method == "play.equip") {
      auto inv = player->inventory();
      if (!inv)
        return AgentUi::errorResult(Json(), "not_in_world", String("no inventory"));

      // G-W8b — optional hand=primary|alt (alt prefers secondary bar link).
      String hand = params.getString("hand", "primary").toLower();
      bool wantAlt = hand == "alt";
      if (hand != "primary" && hand != "alt")
        return missingParam("hand must be primary|alt");

      if (params.contains("essential") && !params.get("essential").isNull()) {
        String ess = params.getString("essential").toLower();
        if (!EssentialItemNames.hasRightValue(ess))
          return missingParam("essential must be beamaxe|wiretool|painttool|inspectiontool");
        inv->selectActionBarLocation(SelectedActionBarLocation(EssentialItemNames.getLeft(ess)));
      } else if (params.contains("slot") && !params.get("slot").isNull()) {
        int slot = (int)params.getInt("slot");
        int indexes = (int)inv->customBarIndexes();
        if (slot < 0 || slot >= indexes)
          return AgentUi::errorResult(Json(), "out_of_range", String(strf("slot {} (0..{})", slot, indexes - 1)));
        inv->selectActionBarLocation(SelectedActionBarLocation((CustomBarIndex)slot));
      } else if (params.contains("name") && !params.get("name").isNull()) {
        String wantName = params.getString("name");
        bool found = false;
        for (uint8_t j = 0; j < inv->customBarIndexes(); ++j) {
          auto link = wantAlt ? inv->customBarSecondarySlot(j) : inv->customBarPrimarySlot(j);
          if (!link && wantAlt)
            link = inv->customBarPrimarySlot(j);
          if (link) {
            if (auto item = inv->itemsAt(*link)) {
              if (item->name() == wantName || item->friendlyName() == wantName) {
                inv->selectActionBarLocation(SelectedActionBarLocation(j));
                found = true;
                break;
              }
            }
          }
        }
        if (!found) {
          Maybe<InventorySlot> match;
          inv->forEveryItem([&](InventorySlot const& slot, ItemPtr const& item) {
            if (match || !item)
              return;
            if (item->name() == wantName || item->friendlyName() == wantName)
              match = slot;
          });
          if (!match)
            return AgentUi::errorResult(Json(), "not_found", String(strf("item {}", wantName)));
          if (wantAlt)
            inv->setCustomBarSecondarySlot(0, match);
          else
            inv->setCustomBarPrimarySlot(0, match);
          inv->selectActionBarLocation(SelectedActionBarLocation((CustomBarIndex)0));
        }
      } else {
        return missingParam("slot|essential|name required");
      }

      return JsonObject{{"ok", true},
          {"result",
              JsonObject{{"selected", jsonFromSelectedActionBarLocation(inv->selectedActionBarLocation())},
                  {"hand", hand},
                  {"primary", itemJson(player->primaryHandItem())},
                  {"alt", itemJson(player->altHandItem())}}}};
    }

    if (method == "play.mount") {
      // G-WV0 — lounge into vehicle/seat.
      size_t anchor = (size_t)clamp(params.getInt("anchor", 0), (int64_t)0, (int64_t)16);
      EntityId eid = NullEntityId;
      if (params.contains("entityId") && !params.get("entityId").isNull()) {
        eid = params.getInt("entityId");
      } else {
        float radius = clamp(params.getFloat("radius", 8.f), 0.f, 32.f);
        RectF region(player->position() - Vec2F::filled(radius), player->position() + Vec2F::filled(radius));
        float bestDist = radius + 1.f;
        for (auto const& e : world->entityQuery(region)) {
          auto loungeable = as<LoungeableEntity>(e);
          if (!loungeable || loungeable->anchorCount() == 0)
            continue;
          if (e->entityType() != EntityType::Vehicle && !params.getBool("anyLoungeable", false))
            continue;
          float dist = world->geometry().diff(e->position(), player->position()).magnitude();
          if (dist < bestDist) {
            bestDist = dist;
            eid = e->entityId();
          }
        }
        if (eid == NullEntityId)
          return AgentUi::errorResult(Json(), "nothing_in_range", String("no vehicle"));
      }
      if (!player->lounge(eid, anchor))
        return AgentUi::errorResult(Json(), "denied", String(strf("cannot lounge entityId {} anchor {}", eid, anchor)));
      return JsonObject{{"ok", true},
          {"result", JsonObject{{"vehicleId", eid}, {"anchor", (int64_t)anchor}, {"seated", true}}}};
    }

    if (method == "play.dismount") {
      player->stopLounging();
      return JsonObject{{"ok", true},
          {"result", JsonObject{{"seated", (bool)player->loungingIn()}}}};
    }

    if (method == "play.place" || method == "play.mine") {
      Vec2F aim;
      if (params.contains("x") && params.contains("y")) {
        float x = params.getFloat("x");
        float y = params.getFloat("y");
        // Tile indices → tile center (world).
        aim = Vec2F(floor(x) + 0.5f, floor(y) + 0.5f);
      } else if (params.contains("dx") && params.contains("dy")) {
        aim = player->position() + Vec2F(params.getFloat("dx"), params.getFloat("dy"));
      } else {
        return missingParam("x,y tile or dx,dy required");
      }
      player->aim(aim);
      String hand = params.getString("hand", "primary").toLower();
      if (hand != "primary" && hand != "alt")
        return missingParam("hand must be primary|alt");
      int hold = (int)clamp(params.getInt("holdTicks", method == "play.mine" ? 8 : 1), (int64_t)1, (int64_t)60);
      if (hand == "alt")
        player->beginAltFire();
      else
        player->beginPrimaryFire();
      if (hold > 1) {
        m_agentPlayFireHand = hand;
        m_agentPlayFireHoldTicks = hold - 1;
      } else {
        if (hand == "alt")
          player->endAltFire();
        else
          player->endPrimaryFire();
      }
      return JsonObject{{"ok", true},
          {"result",
              JsonObject{{"action", method == "play.place" ? String("place") : String("mine")}, {"hand", hand},
                  {"aim", vec2fJson(player->aimPosition())}, {"holdTicks", hold}}}};
    }
  }

  // G-W8b — inventory.swap with swap slot (shiftSwap).
  if (method == "inventory.swap") {
    if (!inWorld)
      return notInWorld();
    if (inputBlocked())
      return AgentUi::errorResult(Json(), "input_blocked");
    auto inv = player->inventory();
    if (!inv)
      return AgentUi::errorResult(Json(), "not_in_world", String("no inventory"));

    Maybe<InventorySlot> slot;
    if (params.contains("bag") && params.contains("index")) {
      String bag = params.getString("bag");
      int index = (int)params.getInt("index");
      if (index < 0 || index > 255)
        return AgentUi::errorResult(Json(), "out_of_range", String("index"));
      // InventorySlot is Variant<…,BagSlot,…>; Maybe<> needs the Variant wrap (Win MSVC).
      slot = InventorySlot(BagSlot(bag, (uint8_t)index));
    } else if (auto held = inv->primaryHeldSlot()) {
      slot = *held;
    } else {
      return AgentUi::errorResult(Json(), "not_found", String("no held/bag slot to swap"));
    }
    inv->shiftSwap(*slot);
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"swapped", true}, {"swap", itemJson(inv->swapSlotItem())},
                {"primary", itemJson(player->primaryHandItem())},
                {"alt", itemJson(player->altHandItem())}}}};
  }

  // G-W5c — inventory.drop (player-path throw; ¬admin give).
  if (method == "inventory.drop") {
    if (!inWorld)
      return notInWorld();
    if (inputBlocked())
      return AgentUi::errorResult(Json(), "input_blocked");
    auto inv = player->inventory();
    if (!inv)
      return AgentUi::errorResult(Json(), "not_in_world", String("no inventory"));

    ItemPtr dropped;
    String how = "held";
    if (params.contains("bag") && params.contains("index")) {
      String bag = params.getString("bag");
      int index = (int)params.getInt("index");
      if (index < 0 || index > 255)
        return AgentUi::errorResult(Json(), "out_of_range", String("index"));
      InventorySlot slot = BagSlot(bag, (uint8_t)index);
      dropped = inv->takeSlot(slot);
      how = "bag";
      if (dropped) {
        Vec2F throwDirection = world->geometry().diff(player->aimPosition(), player->position());
        world->addEntity(ItemDrop::throwDrop(dropped, player->position(), player->velocity(), throwDirection));
      }
    } else if (params.contains("name") && !params.get("name").isNull()) {
      String wantName = params.getString("name");
      Maybe<InventorySlot> match;
      inv->forEveryItem([&](InventorySlot const& slot, ItemPtr const& item) {
        if (match || !item)
          return;
        if (item->name() == wantName || item->friendlyName() == wantName)
          match = slot;
      });
      if (!match)
        return AgentUi::errorResult(Json(), "not_found", String(strf("item {}", wantName)));
      dropped = inv->takeSlot(*match);
      how = "name";
      if (dropped) {
        Vec2F throwDirection = world->geometry().diff(player->aimPosition(), player->position());
        world->addEntity(ItemDrop::throwDrop(dropped, player->position(), player->velocity(), throwDirection));
      }
    } else if (params.contains("slot") && !params.get("slot").isNull()) {
      // Hotbar slot select then drop held.
      int slot = (int)params.getInt("slot");
      int indexes = (int)inv->customBarIndexes();
      if (slot < 0 || slot >= indexes)
        return AgentUi::errorResult(Json(), "out_of_range", String(strf("slot {} (0..{})", slot, indexes - 1)));
      inv->selectActionBarLocation(SelectedActionBarLocation((CustomBarIndex)slot));
      player->dropItem();
      how = "slot";
      return JsonObject{{"ok", true},
          {"result", JsonObject{{"dropped", true}, {"how", how}, {"slot", slot}}}};
    } else {
      player->dropItem();
      how = "held";
      return JsonObject{{"ok", true},
          {"result", JsonObject{{"dropped", true}, {"how", how}}}};
    }

    if (!dropped)
      return AgentUi::errorResult(Json(), "not_found", String("nothing to drop"));
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"dropped", true}, {"how", how}, {"name", dropped->name()},
                {"count", (int64_t)dropped->count()}}}};
  }

  if (method == "inventory.snapshot") {
    if (!inWorld)
      return notInWorld();
    auto inv = player->inventory();
    if (!inv)
      return AgentUi::errorResult(Json(), "not_in_world", String("no inventory"));

    JsonArray include = params.getArray("include", JsonArray{"bags", "hands", "swap"});
    HashSet<String> want;
    for (auto const& v : include)
      want.add(v.toString());
    if (want.empty()) {
      want.add("bags");
      want.add("hands");
      want.add("swap");
    }
    int limit = (int)clamp(params.getInt("limit", 128), (int64_t)1, (int64_t)512);
    Maybe<String> bagFilter = params.optString("bag");

    JsonObject result;
    if (want.contains("bags")) {
      JsonArray slots;
      bool truncated = false;
      inv->forEveryItem([&](InventorySlot const& slot, ItemPtr const& item) {
        if (!item || truncated)
          return;
        if (bagFilter) {
          if (!slot.is<BagSlot>() || slot.get<BagSlot>().first != *bagFilter)
            return;
        }
        if ((int)slots.size() >= limit) {
          truncated = true;
          return;
        }
        String bag = "unknown";
        int index = 0;
        if (auto bagSlot = slot.ptr<BagSlot>()) {
          bag = bagSlot->first;
          index = bagSlot->second;
        } else if (slot.is<EquipmentSlot>()) {
          bag = "equipment";
          index = (int)slot.get<EquipmentSlot>();
        } else if (slot.is<SwapSlot>()) {
          bag = "swap";
        } else if (slot.is<TrashSlot>()) {
          bag = "trash";
        }
        slots.append(JsonObject{{"bag", bag}, {"index", index}, {"name", item->name()},
            {"count", (int64_t)item->count()}, {"friendlyName", item->friendlyName()},
            {"descriptor", item->descriptor().toJson()}});
      });
      result["slots"] = slots;
      result["truncated"] = truncated;
    }
    if (want.contains("hands")) {
      result["hands"] = JsonObject{{"primary", itemJson(player->primaryHandItem())},
          {"alt", itemJson(player->altHandItem())}};
    }
    if (want.contains("swap"))
      result["swap"] = itemJson(inv->swapSlotItem());
    if (want.contains("currency")) {
      JsonObject currency;
      for (auto const& p : inv->availableCurrencies())
        currency[p.first] = (int64_t)p.second;
      result["currency"] = currency;
    }
    // Seed G-W5b cache when bags present.
    // `result` is JsonObject (MapMixin) — use get(key).toArray/toObject, not Json::getArray.
    if (want.contains("bags") && result.contains("slots")) {
      m_agentInvLastSlots = result.get("slots").toArray();
      String hash;
      for (auto const& s : *m_agentInvLastSlots)
        hash = strf("{}|{}:{}:{}:{}", hash, s.getString("bag"), s.getInt("index"), s.getString("name"),
            s.getInt("count"));
      m_agentInvLastHash = hash;
    }
    if (want.contains("currency") && result.contains("currency"))
      m_agentInvLastCurrency = result.get("currency").toObject();
    return JsonObject{{"ok", true}, {"result", result}};
  }

  // G-W5b — inventory.delta vs last snapshot/delta (in-process).
  if (method == "inventory.delta") {
    if (!inWorld)
      return notInWorld();
    auto inv = player->inventory();
    if (!inv)
      return AgentUi::errorResult(Json(), "not_in_world", String("no inventory"));

    JsonArray include = params.getArray("include", JsonArray{"bags", "currency"});
    HashSet<String> want;
    for (auto const& v : include)
      want.add(v.toString());
    if (want.empty()) {
      want.add("bags");
      want.add("currency");
    }
    int limit = (int)clamp(params.getInt("limit", 128), (int64_t)1, (int64_t)512);
    Maybe<String> bagFilter = params.optString("bag");

    JsonArray slots;
    bool truncated = false;
    if (want.contains("bags")) {
      inv->forEveryItem([&](InventorySlot const& slot, ItemPtr const& item) {
        if (!item || truncated)
          return;
        if (bagFilter) {
          if (!slot.is<BagSlot>() || slot.get<BagSlot>().first != *bagFilter)
            return;
        }
        if ((int)slots.size() >= limit) {
          truncated = true;
          return;
        }
        String bag = "unknown";
        int index = 0;
        if (auto bagSlot = slot.ptr<BagSlot>()) {
          bag = bagSlot->first;
          index = bagSlot->second;
        } else if (slot.is<EquipmentSlot>()) {
          bag = "equipment";
          index = (int)slot.get<EquipmentSlot>();
        } else if (slot.is<SwapSlot>()) {
          bag = "swap";
        } else if (slot.is<TrashSlot>()) {
          bag = "trash";
        }
        slots.append(JsonObject{{"bag", bag}, {"index", index}, {"name", item->name()},
            {"count", (int64_t)item->count()}, {"friendlyName", item->friendlyName()},
            {"descriptor", item->descriptor().toJson()}});
      });
    }

    auto slotKey = [](Json const& s) {
      return strf("{}:{}:{}", s.getString("bag"), s.getInt("index"), s.getString("name"));
    };
    HashMap<String, Json> prevByKey;
    if (m_agentInvLastSlots) {
      for (auto const& s : *m_agentInvLastSlots)
        prevByKey[slotKey(s)] = s;
    }
    HashMap<String, Json> curByKey;
    for (auto const& s : slots)
      curByKey[slotKey(s)] = s;

    JsonArray added;
    JsonArray removed;
    JsonArray changed;
    for (auto const& p : curByKey) {
      if (!prevByKey.contains(p.first)) {
        added.append(p.second);
      } else {
        auto const& prev = prevByKey.get(p.first);
        if (prev.getInt("count") != p.second.getInt("count")) {
          JsonObject c = p.second.toObject();
          c["prevCount"] = prev.getInt("count");
          changed.append(c);
        }
      }
    }
    for (auto const& p : prevByKey) {
      if (!curByKey.contains(p.first))
        removed.append(p.second);
    }

    JsonObject currencyDelta;
    JsonObject currencyNow;
    if (want.contains("currency")) {
      for (auto const& cp : inv->availableCurrencies())
        currencyNow[cp.first] = (int64_t)cp.second;
      if (m_agentInvLastCurrency) {
        HashSet<String> keys;
        for (auto const& c : *m_agentInvLastCurrency)
          keys.add(c.first);
        for (auto const& c : currencyNow)
          keys.add(c.first);
        for (auto const& k : keys) {
          int64_t before = m_agentInvLastCurrency->contains(k) ? (*m_agentInvLastCurrency).get(k).toInt() : 0;
          int64_t after = currencyNow.contains(k) ? currencyNow.get(k).toInt() : 0;
          if (after != before)
            currencyDelta[k] = after - before;
        }
      }
    }

    String bagHash;
    for (auto const& s : slots)
      bagHash = strf("{}|{}:{}:{}:{}", bagHash, s.getString("bag"), s.getInt("index"), s.getString("name"),
          s.getInt("count"));

    // Update cache
    if (want.contains("bags")) {
      m_agentInvLastSlots = slots;
      m_agentInvLastHash = bagHash;
    }
    if (want.contains("currency"))
      m_agentInvLastCurrency = currencyNow;

    JsonObject result{{"bagHash", bagHash}, {"added", added}, {"removed", removed}, {"changed", changed},
        {"truncated", truncated}};
    if (want.contains("currency"))
      result["currencyDelta"] = currencyDelta;
    if (params.contains("since") && !params.get("since").isNull())
      result["since"] = params.get("since");
    return JsonObject{{"ok", true}, {"result", result}};
  }

  // G-WP0 — perf.snapshot (read-only; ¬force overlay/heatmap ON).
  if (method == "perf.snapshot") {
    if (!inWorld)
      return notInWorld();
    JsonArray include = params.getArray("include", JsonArray{"client", "world", "counts"});
    HashSet<String> want;
    for (auto const& v : include)
      want.add(v.toString());
    if (want.empty()) {
      want.add("client");
      want.add("world");
      want.add("counts");
    }
    for (auto const& w : want) {
      if (w != "client" && w != "world" && w != "counts" && w != "overlay")
        return missingParam(strf("unknown include '{}'", w));
    }
    bool worldOverlay = params.getBool("worldOverlay", false) || want.contains("overlay");

    JsonObject result;
    result["capturedAt"] = Time::monotonicTime();
    if (m_universeClient)
      result["worldId"] = printWorldId(m_universeClient->playerWorld());

    if (want.contains("client")) {
      float fps = 0.f;
      float updateHz = 0.f;
      if (auto ctrl = appController()) {
        fps = ctrl->renderFps();
        updateHz = ctrl->updateRate();
      }
      float frameMs = fps > 0.f ? (1000.f / fps) : 0.f;
      result["client"] = JsonObject{{"renderFps", fps}, {"renderFrameMs", frameMs}, {"updateHz", updateHz},
          {"framesSkipped", (int64_t)framesSkipped()}};
    }
    if (want.contains("world")) {
      result["world"] = JsonObject{{"inWorld", true}, {"loadedSectors", (int64_t)world->loadedSectorCount()}};
    }
    if (want.contains("counts")) {
      result["counts"] = JsonObject{{"entities", (int64_t)world->entityCount()}};
    }

    Json overlayJson;
    if (worldOverlay) {
      // Never WorldPerformanceOverlay::setEnabled(true).
      if (WorldPerformanceOverlay::enabled() && m_universeClient) {
        String worldId = printWorldId(m_universeClient->playerWorld());
        if (auto sample = WorldPerformanceOverlay::latest(worldId)) {
          JsonObject cats;
          static char const* catNames[] = {"npc", "object", "otherEntities", "worldScripts", "generation",
              "storage", "other", "idle"};
          for (size_t i = 0; i < WorldPerformanceCategoryCount && i < sizeof(catNames) / sizeof(catNames[0]); ++i)
            cats[catNames[i]] = sample->seconds[i];
          JsonArray slowObjects;
          for (auto const& entry : sample->slowObjects) {
            if (entry.entityId == NullEntityId)
              continue;
            slowObjects.append(JsonObject{{"entityId", entry.entityId}, {"name", entry.name},
                {"maxMilliseconds", entry.maxMilliseconds}, {"totalMilliseconds", entry.totalMilliseconds},
                {"hits", (int64_t)entry.hits}});
          }
          overlayJson = JsonObject{{"windowSeconds", sample->windowSeconds}, {"busySeconds", sample->busySeconds},
              {"idleSeconds", sample->idleSeconds}, {"ticks", (int64_t)sample->ticks},
              {"overBudgetTicks", (int64_t)sample->overBudgetTicks},
              {"maximumTickMilliseconds", sample->maximumTickMilliseconds},
              {"queuedSectors", (int64_t)sample->queuedSectors},
              {"prefetchedSectors", (int64_t)sample->prefetchedSectors},
              {"overdueSectors", (int64_t)sample->overdueSectors},
              {"peakQueuedSectors", (int64_t)sample->peakQueuedSectors},
              {"lateCompletedSectors", (int64_t)sample->lateCompletedSectors}, {"categories", cats},
              {"detailed", sample->detailed},
              {"slowNpcUpdates", (int64_t)sample->slowNpcUpdates},
              {"slowObjectUpdates", (int64_t)sample->slowObjectUpdates},
              {"slowObjects", slowObjects}};
          auto const& generation = sample->generationMetrics;
          JsonArray threadQueues;
          for (auto const& row : generation.threadQueues) {
            threadQueues.append(JsonObject{{"regionX", (int64_t)row.regionX}, {"regionY", (int64_t)row.regionY},
                {"depth", (int64_t)row.depth}, {"oldestAgeMilliseconds", row.oldestAgeMilliseconds}});
          }
          overlayJson = overlayJson.set("generation", JsonObject{
              {"enabled", generation.enabled},
              {"logicalWindow", generation.logicalWindow},
              {"windowSeconds", generation.windowSeconds},
              {"sectorsAdvanced", (int64_t)generation.sectorsAdvanced},
              {"sectorsCompleted", (int64_t)generation.sectorsCompleted},
              {"completedPerSecond", generation.completedPerSecond},
              {"logicalThreads", (int64_t)generation.logicalThreads},
              {"peakGeneratingThreads", (int64_t)generation.peakGeneratingThreads},
              {"maxQueueDepth", (int64_t)generation.maxQueueDepth},
              {"oldestQueueAgeMilliseconds", generation.oldestQueueAgeMilliseconds},
              {"neighborWaitMilliseconds", generation.neighborWaitMilliseconds},
              {"neighborWaitSamples", (int64_t)generation.neighborWaitSamples},
              {"commitMilliseconds", generation.commitMilliseconds},
              {"commitSamples", (int64_t)generation.commitSamples},
              {"sectorMilliseconds", generation.sectorMilliseconds},
              {"sectorSamples", (int64_t)generation.sectorSamples},
              {"baseTilesMilliseconds", generation.stageMilliseconds[0]},
              {"microDungeonsMilliseconds", generation.stageMilliseconds[1]},
              {"caveLiquidMilliseconds", generation.stageMilliseconds[2]},
              {"finalizeMilliseconds", generation.stageMilliseconds[3]},
              {"baseTilesSamples", (int64_t)generation.stageSamples[0]},
              {"microDungeonsSamples", (int64_t)generation.stageSamples[1]},
              {"caveLiquidSamples", (int64_t)generation.stageSamples[2]},
              {"finalizeSamples", (int64_t)generation.stageSamples[3]},
              {"threadQueues", threadQueues}});
        }
      }
    }
    if (worldOverlay || want.contains("overlay"))
      result["overlay"] = overlayJson;

    return JsonObject{{"ok", true}, {"result", result}};
  }

  // G-W7a — spatial entity query (radius ≤64, limit ≤128, DenseUint32 OFF)
  if (method == "entities.query") {
    if (!inWorld)
      return notInWorld();

    Vec2F center = player->position();
    if (params.contains("x") && params.contains("y"))
      center = Vec2F(params.getFloat("x"), params.getFloat("y"));
    float radius = clamp(params.getFloat("radius", 16.f), 0.f, 64.f);
    int limit = (int)clamp(params.getInt("limit", 32), (int64_t)1, (int64_t)128);
    bool interactiveOnly = params.getBool("interactiveOnly", false);

    HashSet<EntityType> typeFilter;
    bool filterTypes = false;
    if (auto types = params.optArray("types")) {
      filterTypes = true;
      for (auto const& t : *types) {
        String s = t.toString().toLower();
        if (s == "any" || s == "*") {
          filterTypes = false;
          typeFilter.clear();
          break;
        } else if (s == "npc")
          typeFilter.add(EntityType::Npc);
        else if (s == "monster")
          typeFilter.add(EntityType::Monster);
        else if (s == "object")
          typeFilter.add(EntityType::Object);
        else if (s == "itemdrop" || s == "item_drop" || s == "item")
          typeFilter.add(EntityType::ItemDrop);
        else if (s == "player")
          typeFilter.add(EntityType::Player);
        else if (s == "projectile")
          typeFilter.add(EntityType::Projectile);
        else if (s == "vehicle")
          typeFilter.add(EntityType::Vehicle);
        else if (s == "plant")
          typeFilter.add(EntityType::Plant);
        else if (s == "plantdrop" || s == "plant_drop")
          typeFilter.add(EntityType::PlantDrop);
        else if (s == "stagehand")
          typeFilter.add(EntityType::Stagehand);
      }
    }

    auto typeKey = [](EntityType t) -> String {
      switch (t) {
        case EntityType::Plant:
          return "plant";
        case EntityType::Object:
          return "object";
        case EntityType::Vehicle:
          return "vehicle";
        case EntityType::ItemDrop:
          return "itemDrop";
        case EntityType::PlantDrop:
          return "plantDrop";
        case EntityType::Projectile:
          return "projectile";
        case EntityType::Stagehand:
          return "stagehand";
        case EntityType::Monster:
          return "monster";
        case EntityType::Npc:
          return "npc";
        case EntityType::Player:
          return "player";
      }
      return "unknown";
    };

    RectF region(center - Vec2F::filled(radius), center + Vec2F::filled(radius));
    EntityId selfId = player->entityId();
    struct Hit {
      EntityPtr entity;
      float distance;
    };
    List<Hit> hits;
    for (auto const& e : world->entityQuery(region)) {
      if (!e || e->entityId() == selfId)
        continue;
      if (filterTypes && !typeFilter.contains(e->entityType()))
        continue;
      bool interactive = (bool)as<InteractiveEntity>(e);
      if (interactiveOnly && !interactive)
        continue;
      float dist = world->geometry().diff(e->position(), center).magnitude();
      if (dist > radius)
        continue;
      hits.append(Hit{e, dist});
    }
    sort(hits, [](Hit const& a, Hit const& b) {
      if (a.distance != b.distance)
        return a.distance < b.distance;
      return a.entity->entityId() < b.entity->entityId();
    });

    // G-W7c — optional include health/team/hostile/damageTeam.
    JsonArray include = params.getArray("include", JsonArray{});
    HashSet<String> wantInclude;
    for (auto const& v : include)
      wantInclude.add(v.toString().toLower());
    bool wantHealth = wantInclude.contains("health");
    bool wantTeam = wantInclude.contains("team") || wantInclude.contains("damageteam");
    bool wantHostile = wantInclude.contains("hostile");

    JsonArray entities;
    int n = min((int)hits.size(), limit);
    auto playerTeam = player->getTeam();
    for (int i = 0; i < n; ++i) {
      auto const& h = hits[i];
      auto pos = h.entity->position();
      JsonObject row{{"id", h.entity->entityId()},
          {"type", typeKey(h.entity->entityType())},
          {"pos", vec2fJson(pos)},
          {"interactive", (bool)as<InteractiveEntity>(h.entity)},
          {"distance", h.distance}};
      String nm = h.entity->name();
      if (!nm.empty())
        row.set("name", nm);
      if (wantHealth) {
        if (auto dmg = as<DamageBarEntity>(h.entity)) {
          float maxHp = dmg->maxHealth();
          row.set("health", dmg->health());
          if (maxHp > 0.f)
            row.set("healthPct", dmg->health() / maxHp);
        }
      }
      auto team = h.entity->getTeam();
      if (wantTeam)
        row.set("damageTeam", team.toJson());
      if (wantHostile)
        row.set("hostile", playerTeam.canDamage(team, false));
      entities.append(move(row));
    }
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"entities", move(entities)},
                {"count", n},
                {"truncated", (int)hits.size() > limit},
                {"center", vec2fJson(center)},
                {"radius", radius}}}};
  }

  if (method == "chat.tail") {
    if (!m_mainInterface)
      return AgentUi::errorResult(Json(), "not_in_world", String("no main interface"));
    auto chat = m_mainInterface->paneManager()->maybeRegisteredPane<Chat>(MainInterfacePanes::Chat);
    if (!chat)
      return AgentUi::errorResult(Json(), "not_found", String("chat pane"));
    int limit = (int)clamp(params.getInt("limit", 32), (int64_t)1, (int64_t)256);
    auto messages = chat->recentTail((size_t)limit);
    return JsonObject{{"ok", true},
        {"result", JsonObject{{"messages", messages}, {"count", (int64_t)messages.size()}}}};
  }

  // G-WQ0 — quest.list read-only (accept/decline stays ui.* G3).
  if (method == "quest.list") {
    if (!inWorld)
      return notInWorld();
    auto qm = player->questManager();
    if (!qm)
      return AgentUi::errorResult(Json(), "not_in_world", String("no quest manager"));
    int limit = (int)clamp(params.getInt("limit", 32), (int64_t)1, (int64_t)128);
    JsonArray include = params.getArray("include", JsonArray{"title", "status", "tracked"});
    HashSet<String> want;
    for (auto const& v : include)
      want.add(v.toString().toLower());
    if (want.empty()) {
      want.add("title");
      want.add("status");
      want.add("tracked");
    }

    JsonArray quests;
    auto trackedId = qm->trackedQuestId();
    // Prefer active first, then completed/failed thin lists.
    List<QuestPtr> ordered;
    for (auto const& q : qm->listActiveQuests())
      ordered.append(q);
    for (auto const& q : qm->listCompletedQuests())
      ordered.append(q);
    for (auto const& q : qm->listFailedQuests())
      ordered.append(q);
    // Also surface Offer-state quests from the full map if not already listed.
    for (auto const& pair : qm->quests()) {
      if (!pair.second)
        continue;
      bool already = false;
      for (auto const& q : ordered) {
        if (q && q->questId() == pair.second->questId()) {
          already = true;
          break;
        }
      }
      if (!already)
        ordered.append(pair.second);
    }

    int n = 0;
    for (auto const& q : ordered) {
      if (!q || n >= limit)
        break;
      JsonObject row{{"id", q->questId()}};
      if (want.contains("title"))
        row["title"] = q->title();
      if (want.contains("status"))
        row["status"] = QuestStateNames.getRight(q->state());
      if (want.contains("tracked"))
        row["tracked"] = trackedId && *trackedId == q->questId();
      if (want.contains("template"))
        row["templateId"] = q->templateId();
      if (want.contains("canTurnIn"))
        row["canTurnIn"] = q->canTurnIn();
      quests.append(move(row));
      ++n;
    }
    return JsonObject{{"ok", true},
        {"result", JsonObject{{"quests", move(quests)}, {"count", n}}}};
  }

  if (method == "quest.status") {
    if (!inWorld)
      return notInWorld();
    if (!params.contains("questId") && !params.contains("id"))
      return missingParam("questId required");
    String qid = params.contains("questId") ? params.getString("questId") : params.getString("id");
    auto qm = player->questManager();
    if (!qm)
      return AgentUi::errorResult(Json(), "not_in_world", String("no quest manager"));
    // hasQuest before getQuest — Map::get throws MapException (→ host_exception),
    // which bypasses MCP skipIfAbsent → SKIP_CLEAN soft-wrap (needs not_found).
    if (!qm->hasQuest(qid))
      return AgentUi::errorResult(Json(), "not_found", String(strf("quest {}", qid)));
    auto q = qm->getQuest(qid);
    if (!q)
      return AgentUi::errorResult(Json(), "not_found", String(strf("quest {}", qid)));
    auto trackedId = qm->trackedQuestId();
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"id", q->questId()}, {"title", q->title()},
                {"status", QuestStateNames.getRight(q->state())},
                {"tracked", trackedId && *trackedId == q->questId()},
                {"templateId", q->templateId()}, {"canTurnIn", q->canTurnIn()}}}};
  }

  // G-WD0 — combat.tail from StatusController ObserverStreams.
  if (method == "combat.tail") {
    if (!inWorld)
      return notInWorld();
    auto sc = player->statusController();
    if (!sc)
      return AgentUi::errorResult(Json(), "not_in_world", String("no status controller"));
    int limit = (int)clamp(params.getInt("limit", 32), (int64_t)1, (int64_t)64);
    bool clear = params.getBool("clear", false);
    if (clear) {
      auto takenClr = sc->damageTakenSince(0);
      auto dealtClr = sc->inflictedDamageSince(0);
      m_agentCombatTakenCursor = takenClr.second;
      m_agentCombatDealtCursor = dealtClr.second;
    }
    auto taken = sc->damageTakenSince(m_agentCombatTakenCursor);
    auto dealt = sc->inflictedDamageSince(m_agentCombatDealtCursor);
    m_agentCombatTakenCursor = taken.second;
    m_agentCombatDealtCursor = dealt.second;

    JsonArray events;
    auto appendDn = [&](DamageNotification const& dn, String const& kind) {
      if ((int)events.size() >= limit)
        return;
      events.append(JsonObject{{"kind", kind}, {"amount", dn.damageDealt}, {"healthLost", dn.healthLost},
          {"sourceId", dn.sourceEntityId}, {"targetId", dn.targetEntityId},
          {"hitType", HitTypeNames.getRight(dn.hitType)},
          {"damageSourceKind", dn.damageSourceKind},
          {"pos", vec2fJson(dn.position)}});
    };
    for (auto const& dn : taken.first)
      appendDn(dn, "taken");
    for (auto const& dn : dealt.first)
      appendDn(dn, "dealt");
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"events", move(events)}, {"count", (int64_t)events.size()},
                {"takenCursor", (int64_t)m_agentCombatTakenCursor},
                {"dealtCursor", (int64_t)m_agentCombatDealtCursor}}}};
  }

  // G-WV0 — vehicle.query nearby loungeable vehicles.
  if (method == "vehicle.query") {
    if (!inWorld)
      return notInWorld();
    float radius = clamp(params.getFloat("radius", 16.f), 0.f, 64.f);
    int limit = (int)clamp(params.getInt("limit", 8), (int64_t)1, (int64_t)32);
    RectF region(player->position() - Vec2F::filled(radius), player->position() + Vec2F::filled(radius));
    JsonArray vehicles;
    for (auto const& e : world->entityQuery(region)) {
      if ((int)vehicles.size() >= limit)
        break;
      if (!e || e->entityType() != EntityType::Vehicle)
        continue;
      auto loungeable = as<LoungeableEntity>(e);
      JsonObject row{{"id", e->entityId()}, {"pos", vec2fJson(e->position())},
          {"distance", world->geometry().diff(e->position(), player->position()).magnitude()}};
      String nm = e->name();
      if (!nm.empty())
        row["name"] = nm;
      if (loungeable) {
        row["anchors"] = (int64_t)loungeable->anchorCount();
        int free = 0;
        for (size_t i = 0; i < loungeable->anchorCount(); ++i) {
          if (loungeable->entitiesLoungingIn(i).empty())
            ++free;
        }
        row["freeAnchors"] = free;
      }
      vehicles.append(move(row));
    }
    JsonObject result{{"vehicles", move(vehicles)}, {"count", (int64_t)vehicles.size()}, {"radius", radius}};
    if (auto lounging = player->loungingIn())
      result["seatedIn"] = JsonObject{{"entityId", lounging->entityId}, {"anchor", (int64_t)lounging->positionIndex}};
    return JsonObject{{"ok", true}, {"result", result}};
  }

  // G-WW0 — warp.nearby teleporters + bookmarks; beam deploy status read-only.
  if (method == "warp.nearby") {
    if (!inWorld)
      return notInWorld();
    float radius = clamp(params.getFloat("radius", 64.f), 0.f, 256.f);
    int limit = (int)clamp(params.getInt("limit", 16), (int64_t)1, (int64_t)64);
    JsonArray warps;
    RectF region(player->position() - Vec2F::filled(radius), player->position() + Vec2F::filled(radius));
    for (auto const& e : world->entityQuery(region)) {
      if ((int)warps.size() >= limit)
        break;
      auto warp = as<WarpTargetEntity>(e);
      if (!warp)
        continue;
      JsonObject row{{"id", e->entityId()}, {"pos", vec2fJson(e->position())}, {"kind", "teleporter"},
          {"distance", world->geometry().diff(e->position(), player->position()).magnitude()}};
      String nm = e->name();
      if (!nm.empty())
        row["name"] = nm;
      warps.append(move(row));
    }
    JsonArray bookmarks;
    if (auto umap = player->universeMap()) {
      for (auto const& b : umap->teleportBookmarks()) {
        bookmarks.append(b.toJson());
        if ((int)bookmarks.size() >= limit)
          break;
      }
    }
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"warps", move(warps)}, {"bookmarks", move(bookmarks)},
                {"count", (int64_t)warps.size()},
                {"beam",
                    JsonObject{{"canDeploy", player->canDeploy()}, {"deployed", player->isDeployed()}}},
                {"radius", radius}}}};
  }

  // G-WP3 — perf.mark begin/end spans (in-process).
  if (method == "perf.mark") {
    String name = params.getString("name", "");
    if (name.empty())
      return missingParam("name required");
    String phase = params.getString("phase", "begin").toLower();
    int64_t now = Time::millisecondsSinceEpoch();
    if (phase == "begin") {
      m_agentPerfMarks[name] = now;
      return JsonObject{{"ok", true},
          {"result", JsonObject{{"name", name}, {"phase", "begin"}, {"t", now}}}};
    }
    if (phase == "end") {
      Maybe<int64_t> started;
      if (m_agentPerfMarks.contains(name)) {
        started = m_agentPerfMarks[name];
        m_agentPerfMarks.remove(name);
      }
      JsonObject result{{"name", name}, {"phase", "end"}, {"t", now}};
      if (started)
        result["durationMs"] = now - *started;
      return JsonObject{{"ok", true}, {"result", result}};
    }
    return missingParam("phase must be begin|end");
  }

  // G-WQ1 — quest.objectives read-only (default tracked).
  if (method == "quest.objectives") {
    if (!inWorld)
      return notInWorld();
    auto qm = player->questManager();
    if (!qm)
      return AgentUi::errorResult(Json(), "not_in_world", String("no quest manager"));
    QuestPtr q;
    if (params.contains("questId") && !params.get("questId").isNull()) {
      String qidObj = params.getString("questId");
      // hasQuest before getQuest — absent key must be typed not_found (SKIP_CLEAN path).
      if (!qm->hasQuest(qidObj))
        return AgentUi::errorResult(Json(), "not_found", String(strf("quest {}", qidObj)));
      q = qm->getQuest(qidObj);
      if (!q)
        return AgentUi::errorResult(Json(), "not_found", String(strf("quest {}", qidObj)));
    } else if (auto tracked = qm->trackedQuest()) {
      q = *tracked;
    } else if (auto current = qm->currentQuest()) {
      q = *current;
    } else {
      return AgentUi::errorResult(Json(), "not_found", String("no tracked/current quest"));
    }
    JsonObject result{{"id", q->questId()}, {"title", q->title()},
        {"status", QuestStateNames.getRight(q->state())}};
    if (auto objs = q->objectiveList())
      result["objectives"] = *objs;
    else
      result["objectives"] = JsonArray{};
    if (auto progress = q->progress())
      result["progress"] = *progress;
    if (auto compass = q->compassDirection())
      result["compassDirection"] = *compass;
    return JsonObject{{"ok", true}, {"result", result}};
  }

  // NG-QSM — quest state-machine hooks (player-facing · ¬admin complete/fail cheats).
  // DenseUint32 OFF · FILESET quest.* only (¬tile.set · ¬pathfind).
  if (method == "quest.accept" || method == "quest.decline" || method == "quest.track"
      || method == "quest.abandon" || method == "quest.markRead" || method == "quest.dialogAck") {
    if (!inWorld)
      return notInWorld();
    auto qm = player->questManager();
    if (!qm)
      return AgentUi::errorResult(Json(), "not_in_world", String("no quest manager"));

    auto resolveQuestId = [&]() -> Maybe<String> {
      if (params.contains("questId") && !params.get("questId").isNull())
        return params.getString("questId");
      if (params.contains("id") && !params.get("id").isNull())
        return params.getString("id");
      return {};
    };

    bool dryRun = params.getBool("dryRun", false);

    if (method == "quest.track") {
      // Clear tracker when questId omitted/null.
      Maybe<String> qid = resolveQuestId();
      if (!qid) {
        if (!dryRun)
          qm->setAsTracked({});
        return JsonObject{{"ok", true},
            {"result", JsonObject{{"tracked", Json()}, {"cleared", true}, {"dryRun", dryRun}}}};
      }
      // hasQuest before getQuest — Map::get throws → host_exception; soft-wrap needs not_found.
      if (!qm->hasQuest(*qid))
        return AgentUi::errorResult(Json(), "not_found", String(strf("quest {}", *qid)));
      auto q = qm->getQuest(*qid);
      if (!q)
        return AgentUi::errorResult(Json(), "not_found", String(strf("quest {}", *qid)));
      if (!dryRun)
        qm->setAsTracked(*qid);
      return JsonObject{{"ok", true},
          {"result",
              JsonObject{{"id", q->questId()}, {"tracked", true},
                  {"status", QuestStateNames.getRight(q->state())}, {"dryRun", dryRun}}}};
    }

    Maybe<String> qid = resolveQuestId();
    if (!qid)
      return missingParam("questId required");
    // hasQuest before getQuest — absent quest → typed not_found for skipIfAbsent SKIP_CLEAN.
    if (!qm->hasQuest(*qid))
      return AgentUi::errorResult(Json(), "not_found", String(strf("quest {}", *qid)));
    auto q = qm->getQuest(*qid);
    if (!q)
      return AgentUi::errorResult(Json(), "not_found", String(strf("quest {}", *qid)));
    String fromState = QuestStateNames.getRight(q->state());

    if (method == "quest.accept") {
      if (q->state() != QuestState::Offer)
        return AgentUi::errorResult(Json(), "denied",
            String(strf("quest {} state {} (need Offer)", *qid, fromState)));
      if (!dryRun)
        q->start();
      return JsonObject{{"ok", true},
          {"result",
              JsonObject{{"id", q->questId()}, {"action", "accept"}, {"from", fromState},
                  {"to", dryRun ? String("Active") : QuestStateNames.getRight(q->state())},
                  {"dryRun", dryRun}}}};
    }

    if (method == "quest.decline") {
      if (q->state() != QuestState::Offer)
        return AgentUi::errorResult(Json(), "denied",
            String(strf("quest {} state {} (need Offer)", *qid, fromState)));
      if (!dryRun)
        q->declineOffer();
      return JsonObject{{"ok", true},
          {"result",
              JsonObject{{"id", q->questId()}, {"action", "decline"}, {"from", fromState},
                  {"to", dryRun ? String("New") : QuestStateNames.getRight(q->state())},
                  {"dryRun", dryRun}}}};
    }

    if (method == "quest.abandon") {
      if (q->state() != QuestState::Active)
        return AgentUi::errorResult(Json(), "denied",
            String(strf("quest {} state {} (need Active)", *qid, fromState)));
      if (!q->canBeAbandoned())
        return AgentUi::errorResult(Json(), "denied", String(strf("quest {} cannot be abandoned", *qid)));
      if (!dryRun)
        q->abandon();
      return JsonObject{{"ok", true},
          {"result",
              JsonObject{{"id", q->questId()}, {"action", "abandon"}, {"from", fromState},
                  {"to", dryRun ? String("Failed") : QuestStateNames.getRight(q->state())},
                  {"dryRun", dryRun}}}};
    }

    if (method == "quest.markRead") {
      if (!dryRun)
        qm->markAsRead(*qid);
      return JsonObject{{"ok", true},
          {"result",
              JsonObject{{"id", q->questId()}, {"action", "markRead"}, {"unread", dryRun ? q->unread() : false},
                  {"status", fromState}, {"dryRun", dryRun}}}};
    }

    // quest.dialogAck — dismiss Complete/Failed showDialog flag (UI dialog already shown path).
    if (q->state() != QuestState::Complete && q->state() != QuestState::Failed)
      return AgentUi::errorResult(Json(), "denied",
          String(strf("quest {} state {} (need Complete|Failed)", *qid, fromState)));
    bool showing = q->showDialog();
    if (!dryRun)
      q->setDialogShown();
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"id", q->questId()}, {"action", "dialogAck"}, {"from", fromState},
                {"showDialog", dryRun ? showing : false}, {"dryRun", dryRun}}}};
  }

  if (method == "heatmap.sample") {
    // G-W6 — Extra1 gate: OFF → typed heatmap_off, zero forced sampling.
    if (!SectorHeatMapExtra::enabled())
      return JsonObject{{"ok", true}, {"result", JsonObject{{"status", "heatmap_off"}}}};

    String viewParam = params.getString("view", "").toLower();
    if (viewParam == "cpu" || viewParam == "cputick")
      SectorHeatMapExtra::setView(SectorHeatMapView::CpuTick);
    else if (viewParam == "queue")
      SectorHeatMapExtra::setView(SectorHeatMapView::Queue);

    if (auto rawN = params.optInt("n"))
      SectorHeatMapExtra::setGridN(static_cast<size_t>(max<int64_t>(0, *rawN)));
    else if (auto rawGridN = params.optInt("gridN"))
      SectorHeatMapExtra::setGridN(static_cast<size_t>(max<int64_t>(0, *rawGridN)));

    auto snap = SectorHeatMapExtra::latest();
    if (!snap)
      return JsonObject{{"ok", true},
          {"result", JsonObject{{"status", "empty"}, {"view",
                                    SectorHeatMapExtra::view() == SectorHeatMapView::Queue ? String("queue")
                                                                                          : String("cpu")},
              {"gridN", (int64_t)SectorHeatMapExtra::gridN()},
              {"cells", JsonArray()}}}};

    JsonArray cells;
    size_t n = snap->gridN ? snap->gridN : SectorHeatMapExtra::gridN();
    size_t total = min(snap->cells.size(), n * n);
    for (size_t i = 0; i < total; ++i) {
      auto const& c = snap->cells[i];
      String state = "missing";
      if (c.state == SectorHeatMapCellState::Unloaded)
        state = "unloaded";
      else if (c.state == SectorHeatMapCellState::Loaded)
        state = "loaded";
      cells.append(JsonObject{{"sx", c.sx}, {"sy", c.sy}, {"state", state}, {"cpuTick", c.cpuTick},
          {"queueLoad", c.queueLoad}});
    }
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"status", "ok"},
                {"view", SectorHeatMapExtra::view() == SectorHeatMapView::Queue ? String("queue") : String("cpu")},
                {"worldThreadLoad", snap->worldThreadLoad}, {"updatedAt", snap->updatedAt},
                {"anchor", JsonObject{{"x", snap->anchorX}, {"y", snap->anchorY}}}, {"gridN", (int64_t)n},
                {"cells", cells}}}};
  }

  // G-M0 / G-M1 / G-M2 — thin merchant.* / container.* / craft.* (DenseUint32 OFF · zero-mouse).
  if (method.beginsWith("merchant.") || method.beginsWith("container.") || method.beginsWith("craft.")) {
    if (!inWorld)
      return notInWorld();
    if (!m_mainInterface)
      return AgentUi::errorResult(Json(), "not_in_world", String("no main interface"));
    if (inputBlocked())
      return AgentUi::errorResult(Json(), "input_blocked");

    auto interactNearest = [&](bool dryRun) -> Json {
      bool preferInteractive = params.getBool("preferInteractive", true);
      bool includeNearby = params.getBool("includeNearby", true);
      bool requireReachable = params.getBool("requireReachable", true);
      bool requireInteractive = params.getBool("requireInteractive", true);
      float radius = player->interactRadius();
      InteractiveEntityPtr target;
      bool reachable = false;
      if (params.contains("entityId") && !params.get("entityId").isNull()) {
        EntityId eid = params.getInt("entityId");
        target = as<InteractiveEntity>(world->entity(eid));
        if (!target)
          return AgentUi::errorResult(Json(), "nothing_in_range", String(strf("entityId {}", eid)));
        if (requireInteractive && !target->isInteractive())
          return AgentUi::errorResult(Json(), "nothing_in_range", String(strf("entityId {} not interactive", eid)));
        reachable = player->isAdmin() || world->canReachEntity(player->position(), radius, eid, preferInteractive);
        if (requireReachable && !reachable)
          return AgentUi::errorResult(Json(), "out_of_range", String(strf("entityId {}", eid)));
      } else {
        target = player->bestInteractionEntity(includeNearby);
        if (!target)
          return AgentUi::errorResult(Json(), "nothing_in_range");
        reachable = true;
      }
      bool queued = false;
      if (!dryRun) {
        player->interactWithEntity(target);
        queued = true;
      }
      JsonObject result{{"entityId", target->entityId()}, {"queued", queued}, {"reachable", reachable},
          {"interactive", target->isInteractive()}, {"dryRun", dryRun}};
      try {
        String n = target->name();
        if (!n.empty())
          result["name"] = n;
      } catch (...) {
      }
      return JsonObject{{"ok", true}, {"result", result}};
    };

    if (method == "merchant.open") {
      if (auto pane = m_mainInterface->activeMerchantPane()) {
        m_mainInterface->paneManager()->bringToTop(pane);
        return JsonObject{{"ok", true},
            {"result",
                JsonObject{{"id", "world.transient.MerchantPane"}, {"action", "open"},
                    {"focused", true}, {"sourceEntityId", pane->sourceEntityId()}}}};
      }
      return interactNearest(params.getBool("dryRun", false));
    }
    if (method == "merchant.close") {
      bool closed = m_mainInterface->dismissMerchantPane();
      if (!closed)
        return AgentUi::errorResult(Json(), "not_found", String("MerchantPane not displayed"));
      return JsonObject{{"ok", true},
          {"result", JsonObject{{"id", "world.transient.MerchantPane"}, {"action", "close"}}}};
    }
    if (method == "merchant.list") {
      auto pane = m_mainInterface->activeMerchantPane();
      if (!pane)
        return AgentUi::errorResult(Json(), "not_found", String("MerchantPane not displayed"));
      size_t limit = (size_t)clamp(params.getInt("limit", 32), (int64_t)1, (int64_t)128);
      return JsonObject{{"ok", true}, {"result", pane->agentListItems(limit)}};
    }
    if (method == "merchant.buy") {
      auto pane = m_mainInterface->activeMerchantPane();
      if (!pane)
        return AgentUi::errorResult(Json(), "not_found", String("MerchantPane not displayed"));
      size_t slot = 0;
      if (params.contains("slot") && !params.get("slot").isNull())
        slot = (size_t)max<int64_t>(0, params.getInt("slot"));
      int count = (int)max<int64_t>(1, params.getInt("count", 1));
      bool dryRun = params.getBool("dryRun", false);
      return pane->agentBuy(slot, count, dryRun);
    }
    if (method == "merchant.sell") {
      auto pane = m_mainInterface->activeMerchantPane();
      if (!pane)
        return AgentUi::errorResult(Json(), "not_found", String("MerchantPane not displayed"));
      int count = (int)max<int64_t>(1, params.getInt("count", 1));
      bool dryRun = params.getBool("dryRun", false);
      return pane->agentSell(count, dryRun);
    }

    if (method == "container.open") {
      if (auto pane = m_mainInterface->activeContainerPane()) {
        m_mainInterface->paneManager()->bringToTop(pane);
        auto interactor = m_mainInterface->containerInteractor();
        EntityId eid = interactor ? interactor->openContainerId() : NullEntityId;
        return JsonObject{{"ok", true},
            {"result",
                JsonObject{{"id", "world.transient.ContainerPane"}, {"action", "open"}, {"focused", true},
                    {"entityId", eid}}}};
      }
      return interactNearest(params.getBool("dryRun", false));
    }
    if (method == "container.close") {
      bool closed = m_mainInterface->dismissContainerPane();
      if (!closed)
        return AgentUi::errorResult(Json(), "not_found", String("ContainerPane not displayed"));
      return JsonObject{{"ok", true},
          {"result", JsonObject{{"id", "world.transient.ContainerPane"}, {"action", "close"}}}};
    }
    if (method == "container.take" || method == "container.put") {
      auto interactor = m_mainInterface->containerInteractor();
      if (!interactor || !interactor->containerOpen())
        return AgentUi::errorResult(Json(), "not_found", String("container not open"));
      auto container = interactor->openContainer();
      if (!container)
        return AgentUi::errorResult(Json(), "not_found", String("container not open"));
      size_t slot = (size_t)max<int64_t>(0, params.getInt("slot", 0));
      size_t count = (size_t)max<int64_t>(1, params.getInt("count", 1));
      bool dryRun = params.getBool("dryRun", false);
      if (slot >= container->containerSize())
        return AgentUi::errorResult(Json(), "out_of_range",
            String(strf("slot {} (0..{})", slot, container->containerSize() ? container->containerSize() - 1 : 0)));

      if (method == "container.take") {
        auto items = container->containerItems();
        String name;
        int64_t have = 0;
        if (slot < items.size() && items[slot]) {
          name = items[slot]->name();
          have = (int64_t)items[slot]->count();
        }
        if (dryRun) {
          return JsonObject{{"ok", true},
              {"result",
                  JsonObject{{"slot", (int64_t)slot}, {"count", (int64_t)count}, {"have", have}, {"name", name},
                      {"dryRun", true}}}};
        }
        interactor->takeFromContainerSlot(slot, count);
        return JsonObject{{"ok", true},
            {"result",
                JsonObject{{"slot", (int64_t)slot}, {"count", (int64_t)count}, {"name", name},
                    {"queued", true}}}};
      }

      // container.put — prefer swap; optional bag+index.
      auto inv = player->inventory();
      if (!inv)
        return AgentUi::errorResult(Json(), "not_in_world", String("no inventory"));
      ItemPtr src;
      String how = "swap";
      if (params.contains("bag") && params.contains("index")) {
        String bag = params.getString("bag");
        int index = (int)params.getInt("index");
        if (index < 0 || index > 255)
          return AgentUi::errorResult(Json(), "out_of_range", String("index"));
        InventorySlot invSlot = BagSlot(bag, (uint8_t)index);
        src = inv->itemsAt(invSlot);
        how = "bag";
        if (!src || src->empty())
          return AgentUi::errorResult(Json(), "not_found", String("bag slot empty"));
        if (dryRun) {
          return JsonObject{{"ok", true},
              {"result",
                  JsonObject{{"slot", (int64_t)slot}, {"count", (int64_t)min(count, (size_t)src->count())},
                      {"name", src->name()}, {"how", how}, {"dryRun", true}}}};
        }
        auto taken = src->take(min(count, (size_t)src->count()));
        if (src->empty())
          inv->setItem(invSlot, {});
        if (!taken || taken->empty())
          return AgentUi::errorResult(Json(), "not_found", String("nothing to put"));
        interactor->addToContainer(taken);
        return JsonObject{{"ok", true},
            {"result",
                JsonObject{{"slot", (int64_t)slot}, {"count", (int64_t)taken->count()}, {"name", taken->name()},
                    {"how", how}, {"queued", true}}}};
      }

      src = inv->swapSlotItem();
      if (!src || src->empty())
        return AgentUi::errorResult(Json(), "not_found", String("swap slot empty"));
      if (dryRun) {
        return JsonObject{{"ok", true},
            {"result",
                JsonObject{{"slot", (int64_t)slot}, {"count", (int64_t)min(count, (size_t)src->count())},
                    {"name", src->name()}, {"how", how}, {"dryRun", true}}}};
      }
      auto toPut = src->take(min(count, (size_t)src->count()));
      if (!src->count())
        inv->setSwapSlotItem({});
      interactor->addToContainer(toPut);
      return JsonObject{{"ok", true},
          {"result",
              JsonObject{{"slot", (int64_t)slot}, {"count", (int64_t)toPut->count()}, {"name", toPut->name()},
                  {"how", how}, {"queued", true}}}};
    }

    if (method == "craft.open") {
      if (auto pane = m_mainInterface->activeCraftingPane()) {
        m_mainInterface->paneManager()->bringToTop(pane);
        return JsonObject{{"ok", true},
            {"result",
                JsonObject{{"id", "world.transient.CraftingPane"}, {"action", "open"}, {"focused", true},
                    {"sourceEntityId", pane->sourceEntityId()}}}};
      }
      // Default plain crafting (G-M2); optional station interact via entityId.
      if (params.contains("entityId") && !params.get("entityId").isNull())
        return interactNearest(params.getBool("dryRun", false));
      if (params.getBool("dryRun", false)) {
        return JsonObject{{"ok", true},
            {"result",
                JsonObject{{"id", "world.pane.CraftingPlain"}, {"action", "open"}, {"dryRun", true}}}};
      }
      // Keep-both open helpers: prefer ensurePlain (tip#203), fall back to openPlain (INT/#202).
      if (!m_mainInterface->ensurePlainCraftingOpen())
        m_mainInterface->openPlainCraftingWindow();
      auto pane = m_mainInterface->activeCraftingPane();
      if (!pane)
        return AgentUi::errorResult(Json(), "not_found", String("CraftingPlain failed to open"));
      return JsonObject{{"ok", true},
          {"result",
              JsonObject{{"id", "world.pane.CraftingPlain"}, {"action", "open"}, {"focused", true},
                  {"sourceEntityId", pane->sourceEntityId()}}}};
    }
    if (method == "craft.close") {
      bool closed = m_mainInterface->dismissCraftingPane();
      if (!closed)
        return AgentUi::errorResult(Json(), "not_found", String("CraftingPane not displayed"));
      return JsonObject{{"ok", true},
          {"result", JsonObject{{"id", "world.transient.CraftingPane"}, {"action", "close"}}}};
    }
    if (method == "craft.list") {
      auto pane = m_mainInterface->activeCraftingPane();
      if (!pane)
        return AgentUi::errorResult(Json(), "not_found", String("CraftingPane not displayed"));
      size_t limit = (size_t)clamp(params.getInt("limit", 32), (int64_t)1, (int64_t)128);
      return JsonObject{{"ok", true}, {"result", pane->agentListRecipes(limit)}};
    }
    if (method == "craft.start") {
      auto pane = m_mainInterface->activeCraftingPane();
      if (!pane)
        return AgentUi::errorResult(Json(), "not_found", String("CraftingPane not displayed"));
      size_t recipe = 0;
      if (params.contains("recipe") && !params.get("recipe").isNull())
        recipe = (size_t)max<int64_t>(0, params.getInt("recipe"));
      else if (params.contains("slot") && !params.get("slot").isNull())
        recipe = (size_t)max<int64_t>(0, params.getInt("slot"));
      int count = (int)max<int64_t>(1, params.getInt("count", 1));
      bool dryRun = params.getBool("dryRun", false);
      // Keep-both: instant=true → agentCraft (¬timer); default → agentStartCraft (timed-aware).
      if (params.getBool("instant", false))
        return pane->agentCraft(recipe, count, dryRun);
      return pane->agentStartCraft(recipe, count, dryRun);
    }

    return AgentUi::errorResult(Json(), "unknown_method", method);
  }

  // G-MOD0 / G-MOD1 — thin mods.* discovery + ScriptPane invoke wrap (DenseUint32 OFF · zero-mouse).
  if (method.beginsWith("mods.") || method.beginsWith("scriptPane.")) {
    auto assets = Root::singleton().assets();
    if (!assets)
      return AgentUi::errorResult(Json(), "assets_unavailable", String("Root assets missing"));

    auto modRow = [&](String const& sourcePath) -> JsonObject {
      JsonObject metadata = assets->assetSourceMetadata(sourcePath);
      JsonObject row{{"path", sourcePath}, {"name", ModsMenu::bestModName(metadata, sourcePath)}};
      if (auto author = metadata.ptr("author"))
        row["author"] = *author;
      if (auto version = metadata.ptr("version"))
        row["version"] = *version;
      if (auto description = metadata.ptr("description"))
        row["description"] = *description;
      return row;
    };

    if (method == "mods.list") {
      size_t limit = (size_t)clamp(params.getInt("limit", 64), (int64_t)1, (int64_t)256);
      JsonArray rows;
      for (auto const& sourcePath : assets->assetSources()) {
        if (rows.size() >= limit)
          break;
        rows.append(modRow(sourcePath));
      }
      return JsonObject{{"ok", true},
          {"result", JsonObject{{"mods", rows}, {"count", (int64_t)rows.size()}, {"limit", (int64_t)limit}}}};
    }

    if (method == "mods.info") {
      StringList sources = assets->assetSources();
      Maybe<String> resolved;
      if (params.contains("path") && !params.get("path").isNull()) {
        String path = params.getString("path");
        for (auto const& sourcePath : sources) {
          if (sourcePath == path) {
            resolved = sourcePath;
            break;
          }
        }
      }
      if (!resolved && params.contains("name") && !params.get("name").isNull()) {
        String want = params.getString("name");
        for (auto const& sourcePath : sources) {
          JsonObject metadata = assets->assetSourceMetadata(sourcePath);
          String display = ModsMenu::bestModName(metadata, sourcePath);
          String metaName = metadata.value("name", "").toString();
          String friendly = metadata.value("friendlyName", "").toString();
          if (display.equalsIgnoreCase(want) || metaName.equalsIgnoreCase(want) || friendly.equalsIgnoreCase(want)
              || sourcePath.equalsIgnoreCase(want)) {
            resolved = sourcePath;
            break;
          }
        }
      }
      if (!resolved)
        return AgentUi::errorResult(Json(), "not_found", String("mod path∨name not found"));
      JsonObject row = modRow(*resolved);
      row["metadata"] = assets->assetSourceMetadata(*resolved);
      return JsonObject{{"ok", true}, {"result", row}};
    }

    if (method == "mods.panes") {
      if (!m_mainInterface)
        return AgentUi::errorResult(Json(), "not_in_world", String("no main interface"));
      Json listed = m_mainInterface->agentUiList(String("all"), String("ScriptPane"));
      JsonArray items = listed.getArray("items", JsonArray{});
      size_t limit = (size_t)clamp(params.getInt("limit", 64), (int64_t)1, (int64_t)256);
      JsonArray panes;
      for (auto const& item : items) {
        if (panes.size() >= limit)
          break;
        panes.append(item);
      }
      return JsonObject{{"ok", true},
          {"result",
              JsonObject{{"panes", panes}, {"count", (int64_t)panes.size()}, {"limit", (int64_t)limit}}}};
    }

    // G-MOD1 keep-both: thin typed wrap over live ui.invoke ScriptPane bus.
    if (method == "scriptPane.invoke") {
      if (!m_mainInterface)
        return AgentUi::errorResult(Json(), "not_in_world", String("no main interface"));
      if (!params.contains("entityId") || params.get("entityId").isNull())
        return AgentUi::errorResult(Json(), "bad_request", String("entityId required"));
      EntityId eid = params.getInt("entityId");
      String widget = params.getString("widget", "");
      String id = widget.empty()
          ? strf("world.transient.ScriptPane.{}", eid)
          : strf("world.transient.ScriptPane.{}.widget.{}", eid, widget);
      Maybe<String> action = params.optString("action");
      if (!action)
        action = String("click");
      Json args = params.get("args", JsonObject{});
      if (params.getBool("dryRun", false)) {
        JsonObject dryArgs = args.isType(Json::Type::Object) ? args.toObject() : JsonObject{};
        dryArgs["dryRun"] = true;
        args = dryArgs;
      }
      return m_mainInterface->agentUiInvoke(id, action, args);
    }

    return AgentUi::errorResult(Json(), "unknown_method", method);
  }

  // OT-517 — player.techs read-only (generic · TechDatabase discovery · DenseUint32 OFF · ¬Cockpit · ¬play.special)
  if (method == "player.techs") {
    if (!inWorld)
      return notInWorld();
    auto playerTechs = player->techs();
    if (!playerTechs)
      return AgentUi::errorResult(Json(), "not_in_world", String("no player techs"));

    auto techDb = m_root ? m_root->techDatabase() : TechDatabaseConstPtr();
    auto assets = m_root ? m_root->assets() : AssetsConstPtr();

    JsonArray include = params.getArray("include",
        JsonArray{"type", "shortDescription", "description", "path", "scripts", "parameters", "sourceMod", "sourcePath"});
    HashSet<String> want;
    for (auto const& v : include)
      want.add(v.toString());
    if (want.empty()) {
      want.add("type");
      want.add("shortDescription");
      want.add("description");
      want.add("path");
      want.add("scripts");
      want.add("parameters");
      want.add("sourceMod");
      want.add("sourcePath");
    }
    int limit = (int)clamp(params.getInt("limit", 128), (int64_t)1, (int64_t)512);

    StringSet idSet = playerTechs->availableTechs();
    for (auto const& id : playerTechs->enabledTechs())
      idSet.add(id);
    for (auto const& p : playerTechs->equippedTechs())
      idSet.add(p.second);

    StringList ids = idSet.values();
    ids.sort();

    auto equippedSlotOf = [&](String const& id) -> Json {
      for (auto const& p : playerTechs->equippedTechs()) {
        if (p.second == id)
          return TechTypeNames.getRight(p.first);
      }
      return Json();
    };

    JsonObject equippedSlots;
    for (auto type : {TechType::Head, TechType::Body, TechType::Legs}) {
      String slotName = TechTypeNames.getRight(type);
      if (auto p = playerTechs->equippedTechs().ptr(type))
        equippedSlots[slotName] = *p;
      else
        equippedSlots[slotName] = Json();
    }

    JsonArray rows;
    int n = 0;
    bool truncated = false;
    for (auto const& id : ids) {
      if (n >= limit) {
        truncated = true;
        break;
      }
      JsonObject row{{"id", id}, {"available", playerTechs->isAvailable(id)},
          {"enabled", playerTechs->isEnabled(id)}, {"equipped", equippedSlotOf(id)}};

      Maybe<TechConfig> cfg;
      if (techDb && techDb->contains(id)) {
        try {
          cfg = techDb->tech(id);
        } catch (...) {
        }
      }

      if (cfg) {
        if (want.contains("type"))
          row["type"] = TechTypeNames.getRight(cfg->type);
        if (want.contains("shortDescription"))
          row["shortDescription"] = cfg->shortDescription;
        if (want.contains("description"))
          row["description"] = cfg->description;
        if (want.contains("path"))
          row["path"] = cfg->path;
        if (want.contains("scripts")) {
          JsonArray scripts;
          for (auto const& scriptPath : cfg->scripts)
            scripts.append(scriptPath);
          row["scripts"] = move(scripts);
        }
        if (want.contains("parameters"))
          row["parameters"] = cfg->parameters;

        if (assets && (want.contains("sourceMod") || want.contains("sourcePath"))) {
          try {
            String sourcePath = assets->assetSource(cfg->path);
            if (want.contains("sourcePath"))
              row["sourcePath"] = sourcePath;
            if (want.contains("sourceMod")) {
              try {
                JsonObject metadata = assets->assetSourceMetadata(sourcePath);
                row["sourceMod"] = ModsMenu::bestModName(metadata, sourcePath);
              } catch (...) {
                row["sourceMod"] = Json();
              }
            }
          } catch (...) {
            if (want.contains("sourcePath"))
              row["sourcePath"] = Json();
            if (want.contains("sourceMod"))
              row["sourceMod"] = Json();
          }
        }
      } else {
        // Owned id without TechDatabase entry — still return ownership flags.
        if (want.contains("type"))
          row["type"] = Json();
        if (want.contains("shortDescription"))
          row["shortDescription"] = Json();
        if (want.contains("description"))
          row["description"] = Json();
        if (want.contains("path"))
          row["path"] = Json();
        if (want.contains("scripts"))
          row["scripts"] = JsonArray{};
        if (want.contains("parameters"))
          row["parameters"] = Json();
        if (want.contains("sourcePath"))
          row["sourcePath"] = Json();
        if (want.contains("sourceMod"))
          row["sourceMod"] = Json();
      }

      rows.append(move(row));
      ++n;
    }

    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"techs", move(rows)}, {"equipped", move(equippedSlots)}, {"count", n},
                {"truncated", truncated}, {"limit", limit}}}};
  }

  // OT-517 — assets.bytes opt-in Lua/script fetch (cap · ¬inline in player.techs · remote denied by default)
  if (method == "assets.bytes") {
    auto assets = m_root ? m_root->assets() : AssetsConstPtr();
    if (!assets)
      return AgentUi::errorResult(Json(), "assets_unavailable", String("Root assets missing"));
    if (!params.contains("path") || params.get("path").isNull())
      return missingParam("path required");
    String path = params.getString("path");
    if (path.empty())
      return missingParam("path required");
    int maxBytes = (int)clamp(params.getInt("maxBytes", 65536), (int64_t)1, (int64_t)262144);
    bool allowRemote = params.getBool("allowRemote", false);
    String encoding = params.getString("encoding", "utf8").toLower();
    if (encoding != "utf8" && encoding != "base64")
      return AgentUi::errorResult(Json(), "invalid_encoding", String("encoding must be utf8|base64"));

    try {
      auto data = assets->bytes(path, allowRemote);
      if (!data)
        return AgentUi::errorResult(Json(), "not_found", String(strf("asset '{}'", path)));
      size_t fullSize = data->size();
      size_t take = min(fullSize, (size_t)maxBytes);
      bool truncated = take < fullSize;
      ByteArray slice = data->left(take);
      Json content;
      if (encoding == "base64")
        content = base64Encode(slice);
      else
        content = String(slice.ptr(), slice.size());
      return JsonObject{{"ok", true},
          {"result",
              JsonObject{{"path", path}, {"size", (int64_t)fullSize}, {"returned", (int64_t)take},
                  {"truncated", truncated}, {"maxBytes", maxBytes}, {"encoding", encoding},
                  {"allowRemote", allowRemote}, {"content", move(content)}}}};
    } catch (std::exception const& e) {
      return AgentUi::errorResult(Json(), "not_found", String(e.what()));
    }
  }

  return AgentUi::errorResult(Json(), "unknown_method", method);
}

void ClientApplication::pollAgentUiBridge() {
  if (!m_root)
    return;

  String bridgeDir = m_root->toStoragePath(AgentUi::BridgeDirName);
  AgentUi::bindEventLogBridge(bridgeDir);
  AgentUi::bindInputEventLogBridge(bridgeDir);
  if (!m_inputOsdConfigLoaded) {
    if (auto v = m_root->configuration()->get("agentInputOsd"))
      AgentUi::setInputOsdMode(AgentUi::parseInputOsdMode(v.toString()));
    m_inputOsdConfigLoaded = true;
  }
  // F8: process one queued request per tick (inbox then legacy request.json).
  auto request = AgentUi::takeRequest(bridgeDir);
  if (!request)
    return;

  auto host = [&](String const& method, Json const& params) -> Json {
    Maybe<String> context = params.optString("context");
    Maybe<String> filter = params.optString("filter");
    String id = params.getString("id", params.getString("target", ""));
    Maybe<String> action = params.optString("action");
    Json args = params.get("args", JsonObject{});

    // Extra4 agent-play — world/play/…/merchant/container/craft/mods/scriptPane/player/assets
    if (method.beginsWith("world.") || method.beginsWith("play.") || method.beginsWith("inventory.")
        || method.beginsWith("entities.") || method.beginsWith("tile.") || method.beginsWith("perf.")
        || method.beginsWith("quest.") || method.beginsWith("combat.") || method.beginsWith("vehicle.")
        || method.beginsWith("warp.") || method.beginsWith("merchant.") || method.beginsWith("container.")
        || method.beginsWith("craft.") || method.beginsWith("mods.") || method.beginsWith("scriptPane.")
        || method.beginsWith("gamepad.") || method.beginsWith("input.") || method.beginsWith("player.")
        || method.beginsWith("assets.")
        || method == "sectors.list" || method == "chat.tail" || method == "heatmap.sample")
      return handleAgentPlayMethod(method, params);

    // Event log toggle (default OFF) — no UI host required.
    if (method == "ui.events" || method == "events")
      return AgentUi::handleEventsRequest(params);

    if (method == "ui.list" || method == "list") {
      String ctx = context.value("");
      bool wantAll = ctx.equalsIgnoreCase("all");
      bool wantCinematic = ctx.equalsIgnoreCase("cinematic");

      // G7: context=all dual/multi dump from every live host · G9 cinematic overlay
      if (wantAll || wantCinematic) {
        JsonArray items;
        JsonArray hosts;
        auto appendItems = [&](Json const& hostResult) {
          if (!hostResult.contains("items"))
            return;
          for (auto const& it : hostResult.getArray("items"))
            items.append(it);
        };
        auto addId = [&](String const& itemId, String const& type, String const& detail) {
          if (AgentUi::idMatchesFilter(itemId, filter))
            items.append(JsonObject{{"id", itemId}, {"type", type}, {"detail", detail}});
        };

        if (wantAll) {
          if (m_state == MainAppState::Error && m_errorScreen) {
            appendItems(m_errorScreen->agentUiList(String("error"), filter));
            hosts.append("error");
          }
          if (m_titleScreen) {
            appendItems(m_titleScreen->agentUiList(String("title"), filter));
            hosts.append("title");
          }
          if (m_mainInterface) {
            appendItems(m_mainInterface->agentUiList(String("world"), filter));
            hosts.append("world");
          }
        }

        if (m_cinematicOverlay && !m_cinematicOverlay->completed()) {
          addId("cinematic.overlay", "cinematic",
              m_cinematicOverlay->skippable() ? "playing · skippable" : "playing · not skippable");
          addId("action.cinematic.skip", "action", "Cinematic::agentSkip / stop");
          addId("action.cinematic.next", "action", "Cinematic::agentSkipSegment (or skip)");
          hosts.append("cinematic");
        } else if (wantCinematic) {
          addId("cinematic.overlay", "cinematic", "idle · completed/absent");
        }

        return JsonObject{{"ok", true},
            {"result",
                JsonObject{{"screen", wantAll ? "all" : "cinematic"}, {"context", wantAll ? "all" : "cinematic"},
                    {"hosts", hosts}, {"items", items}}}};
      }

      if (m_state == MainAppState::Error && m_errorScreen)
        return JsonObject{{"ok", true}, {"result", m_errorScreen->agentUiList(context.value("error"), filter)}};
      if (m_mainInterface)
        return JsonObject{{"ok", true}, {"result", m_mainInterface->agentUiList(context, filter)}};
      if (m_titleScreen)
        return JsonObject{{"ok", true}, {"result", m_titleScreen->agentUiList(context.value("title"), filter)}};
      return AgentUi::errorResult(Json(), "no_ui_host");
    }

    if (method == "ui.invoke" || method == "invoke") {
      if (id.empty())
        return AgentUi::errorResult(Json(), "missing_id");

      // G9 cinematic overlay actions (available in any app state)
      if (id == "action.cinematic.skip" || id == "cinematic.overlay" || id == "action.cinematic.next") {
        if (!m_cinematicOverlay || m_cinematicOverlay->completed())
          return JsonObject{{"ok", false}, {"error", "cinematic_idle"}};
        bool ok = false;
        String act = action.value("skip");
        if (id == "action.cinematic.next" || act.equalsIgnoreCase("next") || act.equalsIgnoreCase("segment"))
          ok = m_cinematicOverlay->agentSkipSegment();
        else
          ok = m_cinematicOverlay->agentSkip();
        if (!ok)
          return JsonObject{{"ok", false}, {"error", "cinematic_not_skippable"}};
        AgentUi::logUiEvent("click", id, JsonObject{{"cinematic", true}});
        return JsonObject{{"ok", true}, {"result", JsonObject{{"id", id}, {"action", act}, {"detail", "cinematic"}}}};
      }

      if (m_state == MainAppState::Error && m_errorScreen)
        return m_errorScreen->agentUiInvoke(id, action, args);
      if (m_mainInterface)
        return m_mainInterface->agentUiInvoke(id, action, args);
      if (m_titleScreen)
        return m_titleScreen->agentUiInvoke(id, action, args);
      return AgentUi::errorResult(Json(), "no_ui_host");
    }

    if (method == "screenshot") {
      String hintPath = params.optString("path").value(File::relativeTo(bridgeDir, "screenshot.png"));
      // F3: defer GL readback until after render(); response written in flushPendingAgentScreenshot.
      m_pendingAgentScreenshotPath = hintPath;
      return JsonObject{{"ok", true}, {"result", JsonObject{{"deferred", true}, {"path", hintPath}}}};
    }

    return AgentUi::errorResult(Json(), "unknown_method", method);
  };

  Json reqId = request->get("id", Json());
  auto response = AgentUi::handleRequest(*request, host);
  if (m_pendingAgentScreenshotPath) {
    if (reqId.isType(Json::Type::String))
      m_pendingAgentScreenshotId = reqId.toString();
    // Hold response until after render capture.
    return;
  }
  AgentUi::writeResponse(bridgeDir, response);
}

void ClientApplication::updateTitle(float dt) {
  m_cinematicOverlay->update(dt);

  pollAgentUiBridge();
  m_titleScreen->update(dt);
  m_mainMixer->update(dt);
  m_mainMixer->setSpeed(GlobalTimescale);

  // Extra 5 — title pane nav with pad when Extra active (keyboard handled in TitleScreen).
  m_controllerInput = GamepadExtra::active();
  if (m_controllerInput && !m_titleScreen->textInputActive()) {
    float vertThresh = GamepadExtra::verticalThreshold();
    float dz = GamepadExtra::deadzone();
    Vec2F left = GamepadExtra::applyDeadzone(m_controllerLeftStick, dz);

    // OT-405: Select+R3 toggles R-stick Cursor role on title too.
    if (m_input->bindHeld("gamepad", "close") && m_input->bindDown("gamepad", "cameraClick"))
      GamepadExtra::toggleRightStickRole();

    // OT-397: Circle/B (menuCancel) + Back (close) → TitleBack / Esc leave path.
    // Cross/A (jump) confirm stays below. Title is always menu chrome (¬play shift).
    // OT-405: chord Select+R3 ¬TitleBack this pump.
    bool titleSelectR3 = m_input->bindHeld("gamepad", "close")
        && (m_input->bindDown("gamepad", "cameraClick") || m_input->bindHeld("gamepad", "cameraClick"));
    if ((m_input->bindDown("gamepad", "close") && !titleSelectR3)
        || m_input->bindDown("gamepad", "menuCancel"))
      m_titleScreen->gamepadBack();

    Vec2F navDir;
    if (m_input->bindDown("gamepad", "menuUp"))
      navDir[1] += 1.0f;
    if (m_input->bindDown("gamepad", "menuDown"))
      navDir[1] -= 1.0f;
    if (m_input->bindDown("gamepad", "menuLeft"))
      navDir[0] -= 1.0f;
    if (m_input->bindDown("gamepad", "menuRight"))
      navDir[0] += 1.0f;

    Vec2F stickNav;
    if (left[1] <= -vertThresh)
      stickNav[1] += 1.0f;
    if (left[1] >= vertThresh)
      stickNav[1] -= 1.0f;
    if (left[0] <= -vertThresh)
      stickNav[0] -= 1.0f;
    if (left[0] >= vertThresh)
      stickNav[0] += 1.0f;
    bool stickActive = stickNav != Vec2F();
    if (stickActive && !m_gamepadMenuStickActive)
      navDir += stickNav;
    m_gamepadMenuStickActive = stickActive;

    if (navDir != Vec2F())
      m_titleScreen->gamepadNavigateButtons(navDir);
    // OT-405: Cursor role — R stick moves title pointer + soft.
    if (GamepadExtra::rightStickCursorActive()) {
      Vec2F stick = GamepadExtra::applyDeadzone(m_controllerRightStick, dz);
      if (stick.magnitudeSquared() > 0.0f) {
        float speed = GamepadExtra::rightStickCursorSpeed();
        Vec2F delta(stick[0] * speed * dt, -stick[1] * speed * dt);
        Vec2F pos = m_input->mousePosition() + delta;
        if (m_guiContext) {
          auto clamped = pos.piecewiseClamp(Vec2F(), Vec2F(m_guiContext->windowSize()) - Vec2F(1, 1));
          m_guiContext->applicationController()->setCursorPosition(Vec2I::round(clamped));
        }
        GamepadExtra::noteSoftPointerActivity();
      }
    }
    // OT-400+: A/Cross confirm = LMB at pointer first; focus-center fallback.
    if (m_input->bindDown("gamepad", "jump")) {
      Vec2F pos = m_input->mousePosition();
      if (!m_titleScreen->gamepadPointerLeftClick(pos))
        m_titleScreen->gamepadConfirmFocusedButton();
    }
  } else {
    m_gamepadMenuStickActive = false;
  }

  auto& app = appController();
  bool inputActive = m_titleScreen->textInputActive();
  m_input->setTextInputActive(inputActive);
  if (inputActive)
    app->setTextArea(m_titleScreen->paneManager()->keyboardCapturedWidget()->keyboardCaptureArea());
  else
    app->setTextArea();
  app->setAcceptingTextInput(inputActive);

  auto p2pNetworkingService = app->p2pNetworkingService();
  if (p2pNetworkingService) {
    auto getStateString = [](TitleState state) -> const char* {
      switch (state) {
        case TitleState::Main:
          return "In Main Menu";
        case TitleState::Options:
          return "In Options";
        case TitleState::Mods:
          return "In Mods";
        case TitleState::SinglePlayerSelectCharacter:
          return "Selecting a character for singleplayer";
        case TitleState::SinglePlayerCreateCharacter:
          return "Creating a character for singleplayer";
        case TitleState::MultiPlayerSelectCharacter:
          return "Selecting a character for multiplayer";
        case TitleState::MultiPlayerCreateCharacter:
          return "Creating a character for multiplayer";
        case TitleState::MultiPlayerConnect:
          return "Awaiting multiplayer connection info";
        case TitleState::StartSinglePlayer:
          return "Loading Singleplayer";
        case TitleState::StartMultiPlayer:
          return "Connecting to Multiplayer";
        default:
          return "";
      }
    };

    p2pNetworkingService->setActivityData("Not In Game", getStateString(m_titleScreen->currentState()), 0, {});
  }

  if (m_titleScreen->currentState() == TitleState::StartSinglePlayer) {
    changeState(MainAppState::SinglePlayer);

  } else if (m_titleScreen->currentState() == TitleState::StartMultiPlayer) {
    if (!m_pendingMultiPlayerConnection || m_pendingMultiPlayerConnection->server.is<HostAddressWithPort>()) {
      auto addressString = m_titleScreen->multiPlayerAddress().trim();
      auto portString = m_titleScreen->multiPlayerPort().trim();
      portString = portString.empty() ? toString(m_root->configuration()->get("gameServerPort").toUInt()) : portString;
      if (auto port = maybeLexicalCast<uint16_t>(portString)) {
        auto address = HostAddressWithPort::lookup(addressString, *port);
        if (address.isLeft()) {
          setError(address.left());
        } else {
          m_pendingMultiPlayerConnection = PendingMultiPlayerConnection{
            address.right(),
            m_titleScreen->multiPlayerAccount(),
            m_titleScreen->multiPlayerPassword(),
            m_titleScreen->multiPlayerForceLegacy()
          };

          auto configuration = m_root->configuration();
          configuration->setPath("title.multiPlayerAddress", m_titleScreen->multiPlayerAddress());
          configuration->setPath("title.multiPlayerPort", m_titleScreen->multiPlayerPort());
          configuration->setPath("title.multiPlayerAccount", m_titleScreen->multiPlayerAccount());
          configuration->setPath("title.multiPlayerForceLegacy", m_titleScreen->multiPlayerForceLegacy());

          changeState(MainAppState::MultiPlayer);
        }
      } else {
        setError(strf("invalid port: {}", portString));
      }
    } else {
      changeState(MainAppState::MultiPlayer);
    }

  } else if (m_titleScreen->currentState() == TitleState::Quit) {
    changeState(MainAppState::Quit);
  }
}

void ClientApplication::updateRunning(float dt) {
  try {
    auto& app = appController();
    auto worldClient = m_universeClient->worldClient();
    auto p2pNetworkingService = app->p2pNetworkingService();
    bool clientIPJoinable = m_root->configuration()->get("clientIPJoinable").toBool();
    bool clientP2PJoinable = m_root->configuration()->get("clientP2PJoinable").toBool();
    Maybe<pair<uint16_t, uint16_t>> party = make_pair(m_universeClient->players(), m_universeClient->maxPlayers());

    if (m_state == MainAppState::MultiPlayer) {
      if (p2pNetworkingService) {
        p2pNetworkingService->setAcceptingP2PConnections(false);
        if (clientP2PJoinable && m_currentRemoteJoin)
          p2pNetworkingService->setJoinRemote(*m_currentRemoteJoin);
        else
          p2pNetworkingService->setJoinUnavailable();
      }
    } else {
      m_universeServer->setListeningTcp(clientIPJoinable);
      if (p2pNetworkingService) {
        p2pNetworkingService->setAcceptingP2PConnections(clientP2PJoinable);
        if (clientP2PJoinable) {
          p2pNetworkingService->setJoinLocal(m_universeServer->maxClients());
        } else {
          p2pNetworkingService->setJoinUnavailable();
          party = {};
        }
      }
    }
    
    if (p2pNetworkingService) {
      auto getActivityDetail = [&](String const& tag) -> String {
        if (tag == "playerName")
          return Text::stripEscapeCodes(m_player->name());
        if (tag == "playerHealth")
          return toString(m_player->health());
        if (tag == "playerMaxHealth")
          return toString(m_player->maxHealth());
        if (tag == "playerEnergy")
          return toString(m_player->energy());
        if (tag == "playerMaxEnergy")
          return toString(m_player->maxEnergy());
        if (tag == "playerBreath")
          return toString(m_player->breath());
        if (tag == "playerMaxBreath")
          return toString(m_player->maxBreath());
        if (tag == "playerXPos")
          return toString(round(m_player->position().x()));
        if (tag == "playerYPos")
          return toString(round(m_player->position().y()));
        if (tag == "worldName") {
          if (m_universeClient->clientContext()->playerWorldId().is<ClientShipWorldId>())
            return "Player Ship";
          else if (WorldTemplate const* worldTemplate = worldClient ? worldClient->currentTemplate().get() : nullptr) {
            auto worldName = worldTemplate->worldName();
            if (worldName.empty())
              return "In World";
            else
              return Text::stripEscapeCodes(worldName);
          }
          else
            return "Nowhere";
        }
        return "";
      };

      String finalDetails = "";
      Json activityDetails = m_root->configuration()->getPath("discord.activityDetails");
      if (activityDetails.isType(Json::Type::Array)) {
        StringList detailsList;
        for (auto& detail : activityDetails.iterateArray())
          detailsList.append(getActivityDetail(*detail.stringPtr()));
        finalDetails = detailsList.join("\n");
      } else if (activityDetails.isType(Json::Type::String))
        finalDetails = activityDetails.toString().lookupTags(getActivityDetail);

      p2pNetworkingService->setActivityData("In Game", finalDetails.utf8Ptr(), m_timeSinceJoin, party);
    }

    // Extra5 MCP stick inject: overwrite SDL axes after processInput, before
    // HybridDeck / HUD gates so play.stickAim / input.stick drive bolinha path.
    applyAgentStickInject();

    // Extra 5 play + HUD while HybridDeck ON and (pad connected OR inject latch).
    // Preference alone (`/gamepad` / controllerInput) does not change HUD.
    bool wasControllerInput = m_controllerInput;
    m_controllerInput = GamepadExtra::active();
    if (m_controllerInput)
      GamepadExtra::tickPrimaryIdle();
    if (wasControllerInput && !m_controllerInput && m_mainInterface)
      m_mainInterface->gamepadClearHudFocus();

    // OT-382: sample after Hybrid active latch so pad edges see current m_controllerInput.
    sampleNativeInputEvents();
    updateInputOsdOverlay();

    if (!m_mainInterface->inputFocus() && !m_cinematicOverlay->suppressInput()) {
      // Extra4 agent-play: apply armed move/fire intents (bridge = 1 req/poll).
      applyAgentPlayArms();

      // When Window/Modal panes are open, Extra gamepad face/stick binds drive
      // menu nav/confirm instead of play actions.
      bool gamepadPlay = m_controllerInput && !m_mainInterface->gamepadMenusOpen();
      // B497: L-stick Y↑ jump · Y↓ crouch (SDL Y+ down; threshold = verticalThreshold).
      float stickVertThresh = GamepadExtra::verticalThreshold();
      bool stickJump = gamepadPlay
          && GamepadExtra::leftStickJumpHeld(m_controllerLeftStick, stickVertThresh);
      bool stickCrouch = gamepadPlay
          && GamepadExtra::leftStickCrouchHeld(m_controllerLeftStick, stickVertThresh);
      bool gamepadShift = gamepadPlay && (m_input->bindHeld("gamepad", "shift") || stickCrouch);
      m_player->setShifting(isActionTaken(InterfaceAction::PlayerShifting) || gamepadShift
          || (m_agentPlayMoveArm && m_agentPlayMoveArm->shift));

      // OT-383: D-pad Left (aimModeToggle) flips Mouse ↔ Bolinha while play HUD (¬menus).
      // Stick L walk untouched — toggle is a button bind, not stick tilt. ¬trackpad.
      if (gamepadPlay && m_input->bindDown("gamepad", "aimModeToggle")) {
        GamepadExtra::toggleAimControlMode();
        if (GamepadExtra::aimControlMode() != GamepadExtra::AimControlMode::Bolinha)
          m_mainInterface->setStickBolinhaScreenPos({});
      }

      // OT-405: Select(Back)+R3 toggles R-stick Aim/Cam ↔ Cursor (mouse/soft pointer).
      // Chord works play + menus; release Select ¬clears latch. ¬Glyphs/Steam.
      if (m_controllerInput && m_input->bindHeld("gamepad", "close")
          && m_input->bindDown("gamepad", "cameraClick")) {
        GamepadExtra::toggleRightStickRole();
        if (GamepadExtra::rightStickCursorActive())
          m_mainInterface->setStickBolinhaScreenPos({});
      }

      if (isActionTaken(InterfaceAction::PlayerRight))
        m_player->moveRight();
      if (isActionTaken(InterfaceAction::PlayerLeft))
        m_player->moveLeft();
      if (isActionTaken(InterfaceAction::PlayerUp))
        m_player->moveUp();
      if (isActionTaken(InterfaceAction::PlayerDown))
        m_player->moveDown();
      if (isActionTaken(InterfaceAction::PlayerJump)
          || (gamepadPlay && m_input->bindHeld("gamepad", "jump"))
          || stickJump)
        m_player->jump();

      if (isActionTaken(InterfaceAction::PlayerTechAction1) || (gamepadPlay && m_input->bindHeld("gamepad", "tech1")))
        m_player->special(1);
      if (isActionTaken(InterfaceAction::PlayerTechAction2) || (gamepadPlay && m_input->bindHeld("gamepad", "tech2")))
        m_player->special(2);
      if (isActionTaken(InterfaceAction::PlayerTechAction3))
        m_player->special(3);

      bool keyboardInteract = isActionTaken(InterfaceAction::PlayerInteract);
      bool gamepadInteract = gamepadPlay && m_input->bindHeld("gamepad", "interact");
      if (isActionTakenEdge(InterfaceAction::PlayerInteract) || (gamepadInteract && !m_gamepadInteractHeld))
        m_player->beginTrigger();
      else if (!keyboardInteract && !gamepadInteract)
        m_player->endTrigger();
      m_gamepadInteractHeld = gamepadInteract;

      if (isActionTakenEdge(InterfaceAction::PlayerDropItem))
        m_player->dropItem();

      if (isActionTakenEdge(InterfaceAction::EmoteBlabbering))
        m_player->addEmote(HumanoidEmote::Blabbering);
      if (isActionTakenEdge(InterfaceAction::EmoteShouting))
        m_player->addEmote(HumanoidEmote::Shouting);
      if (isActionTakenEdge(InterfaceAction::EmoteHappy))
        m_player->addEmote(HumanoidEmote::Happy);
      if (isActionTakenEdge(InterfaceAction::EmoteSad))
        m_player->addEmote(HumanoidEmote::Sad);
      if (isActionTakenEdge(InterfaceAction::EmoteNeutral))
        m_player->addEmote(HumanoidEmote::NEUTRAL);
      if (isActionTakenEdge(InterfaceAction::EmoteLaugh))
        m_player->addEmote(HumanoidEmote::Laugh);
      if (isActionTakenEdge(InterfaceAction::EmoteAnnoyed))
        m_player->addEmote(HumanoidEmote::Annoyed);
      if (isActionTakenEdge(InterfaceAction::EmoteOh))
        m_player->addEmote(HumanoidEmote::Oh);
      if (isActionTakenEdge(InterfaceAction::EmoteOooh))
        m_player->addEmote(HumanoidEmote::OOOH);
      if (isActionTakenEdge(InterfaceAction::EmoteBlink))
        m_player->addEmote(HumanoidEmote::Blink);
      if (isActionTakenEdge(InterfaceAction::EmoteWink))
        m_player->addEmote(HumanoidEmote::Wink);
      if (isActionTakenEdge(InterfaceAction::EmoteEat))
        m_player->addEmote(HumanoidEmote::Eat);
      if (isActionTakenEdge(InterfaceAction::EmoteSleep))
        m_player->addEmote(HumanoidEmote::Sleep);

      if (m_controllerInput) {
        bool menusOpen = m_mainInterface->gamepadMenusOpen();
        float vertThresh = GamepadExtra::verticalThreshold();
        float dz = GamepadExtra::deadzone();
        Vec2F left = GamepadExtra::applyDeadzone(m_controllerLeftStick, dz);

        // OT-397: Back always closes/Esc; Circle/B (menuCancel) only while menus open
        // so world B keeps shift/crouch (¬regress). Cross/A confirm untouched.
        // OT-405: Select+R3 chord consumes Back this pump (¬Esc while toggling stick role).
        bool selectR3Chord = m_input->bindHeld("gamepad", "close")
            && (m_input->bindDown("gamepad", "cameraClick") || m_input->bindHeld("gamepad", "cameraClick"));
        if ((m_input->bindDown("gamepad", "close") && !selectR3Chord)
            || (menusOpen && m_input->bindDown("gamepad", "menuCancel")))
          m_mainInterface->gamepadCloseOrEscape();
        if (m_input->bindDown("gamepad", "inventory"))
          m_mainInterface->paneManager()->toggleRegisteredPane(MainInterfacePanes::Inventory);
        if (m_input->bindDown("gamepad", "menu"))
          m_mainInterface->paneManager()->toggleRegisteredPane(MainInterfacePanes::EscapeDialog);
        // Chat uses DPadDown in play; menus reclaim DPadDown for nav when open.
        if (!menusOpen && m_input->bindDown("gamepad", "chat"))
          m_mainInterface->gamepadToggleChat();

        if (menusOpen) {
          Vec2F navDir;
          if (m_input->bindDown("gamepad", "menuUp"))
            navDir[1] += 1.0f;
          if (m_input->bindDown("gamepad", "menuDown"))
            navDir[1] -= 1.0f;
          if (m_input->bindDown("gamepad", "menuLeft"))
            navDir[0] -= 1.0f;
          if (m_input->bindDown("gamepad", "menuRight"))
            navDir[0] += 1.0f;

          // Left stick as directional (edge only; SDL Y+ down).
          Vec2F stickNav;
          if (left[1] <= -vertThresh)
            stickNav[1] += 1.0f;
          if (left[1] >= vertThresh)
            stickNav[1] -= 1.0f;
          if (left[0] <= -vertThresh)
            stickNav[0] -= 1.0f;
          if (left[0] >= vertThresh)
            stickNav[0] += 1.0f;
          bool stickActive = stickNav != Vec2F();
          if (stickActive && !m_gamepadMenuStickActive)
            navDir += stickNav;
          m_gamepadMenuStickActive = stickActive;

          if (navDir != Vec2F())
            m_mainInterface->gamepadNavigateButtons(navDir);

          // OT-400+: A/Cross confirm = real LMB at soft/OS pointer; else focus widget.
          if (m_input->bindDown("gamepad", "jump")) {
            Vec2F pos = m_input->mousePosition();
            if (!m_mainInterface->gamepadPointerLeftClick(pos))
              m_mainInterface->gamepadConfirmFocusedButton();
          }
        } else {
          m_gamepadMenuStickActive = false;
          // SDL Y+: down. Stick up/down also drive jump/crouch earlier (B497);
          // keep moveUp/moveDown for ladders / fly / platforms.
          if (left[1] <= -vertThresh)
            m_player->moveUp();
          if (left[1] >= vertThresh)
            m_player->moveDown();

          // Extra 5 H-SWAP: LB+RB → one ActionBar group++ (≡ KBM X). Edge pulse + lock
          // until BOTH shoulders released (¬level spam · ¬re-arm while peer held).
          // Raw ∨ bindHeld ∨ same-pump PULSE (ViGEm can Down+Up both before update).
          bool prevHeld = m_gamepadShoulderPrevHeld || m_input->bindHeld("gamepad", "hotbarPrev");
          bool nextHeld = m_gamepadShoulderNextHeld || m_input->bindHeld("gamepad", "hotbarNext");
          bool chordNow = GamepadExtra::hotbarChordActive(prevHeld, nextHeld, m_gamepadHotbarChordPulse);
          if (GamepadExtra::hotbarSwapPulse(chordNow, m_gamepadHotbarSwapLatched)) {
            m_mainInterface->gamepadSwapCustomBar();
            m_gamepadHotbarSwapLatched = true;
            m_gamepadWasHotbarChord = true;
          }
          if (GamepadExtra::hotbarSwapBothReleased(prevHeld, nextHeld))
            m_gamepadHotbarSwapLatched = false;
          if (m_gamepadHotbarChordPrev && !chordNow)
            m_gamepadHotbarExitGrace = GamepadExtra::hotbarChordExitGraceFrames();
          m_gamepadHotbarChordPrev = chordNow;
          m_gamepadHotbarChordPulse = false;

          bool suppressSolo = GamepadExtra::hotbarSoloSuppressed(
              chordNow || m_gamepadHotbarSwapLatched, m_gamepadHotbarExitGrace, m_gamepadWasHotbarChord,
              prevHeld, nextHeld);
          if (m_gamepadHotbarExitGrace > 0)
            --m_gamepadHotbarExitGrace;
          if (!prevHeld && !nextHeld && m_gamepadHotbarExitGrace == 0)
            m_gamepadWasHotbarChord = false;

          // L1 + R2: single cycle pulse (+1) while both held; latch until either released.
          bool r2Held = m_controllerTriggerRight >= GamepadExtra::triggerThreshold();
          bool l1R2 = GamepadExtra::hotbarL1R2Held(prevHeld, r2Held);
          if (!chordNow && GamepadExtra::hotbarL1R2Pulse(l1R2, m_gamepadL1R2CycleLatched)) {
            m_mainInterface->gamepadCycleActionBar(+1);
            m_gamepadL1R2CycleLatched = true;
            suppressSolo = true;
          }
          if (!l1R2)
            m_gamepadL1R2CycleLatched = false;
          else
            suppressSolo = true;

          int hotbarDelta = 0;
          if (!suppressSolo) {
            bool bindNext = (bool)m_input->bindDown("gamepad", "hotbarNext");
            bool bindPrev = (bool)m_input->bindDown("gamepad", "hotbarPrev");
            bool rawNextEdge = m_gamepadShoulderNextHeld && !m_gamepadShoulderNextWasHeld;
            bool rawPrevEdge = m_gamepadShoulderPrevHeld && !m_gamepadShoulderPrevWasHeld;
            hotbarDelta = (int)(bindNext || rawNextEdge) - (int)(bindPrev || rawPrevEdge);
          }
          m_gamepadShoulderPrevWasHeld = m_gamepadShoulderPrevHeld;
          m_gamepadShoulderNextWasHeld = m_gamepadShoulderNextHeld;
          if (hotbarDelta != 0)
            m_mainInterface->gamepadCycleActionBar(hotbarDelta);
        }
      }

      if (int newZoomDirection = (int)m_input->bindHeld("opensb", "zoomIn") - (int)m_input->bindHeld("opensb", "zoomOut"))
        m_cameraZoomDirection = newZoomDirection;
    }
    if (m_cameraZoomDirection != 0) {
      const float threshold = 0.01f;
      bool goingIn = m_cameraZoomDirection == 1;
      auto config = m_root->configuration();
      float curZoom = config->get("zoomLevel").toFloat(),
            newZoom = max(1.f, curZoom * powf(1.f + (float)m_cameraZoomDirection * 0.5f, min(1.f, dt * 5.f))),
            intZoom = max(1.f, (goingIn ? floor(curZoom) : ceil(curZoom)) + m_cameraZoomDirection);
      bool pastInt = goingIn ? newZoom + threshold > intZoom
                             : newZoom - threshold < intZoom;
      if (pastInt) {
        float intNewZoom = goingIn ? ceil(newZoom) : floor(newZoom);
        newZoom = lerp(clamp(abs(intZoom - newZoom) - 1.f, 0.f, 1.f), intZoom, intNewZoom);
        m_cameraZoomDirection = 0;
      }
      config->set("zoomLevel", min(1000000.f, newZoom));
    }

    // P4b F1 — ¬clear agent Vector arm (applyAgentPlayArms ran earlier this frame).
    bool agentVectorArm = m_agentPlayMoveArm
        && m_agentPlayMoveArm->kind == AgentPlayMoveArm::Kind::Vector;
    if (m_controllerInput && !m_mainInterface->gamepadMenusOpen()) {
      Vec2F left = GamepadExtra::applyDeadzone(m_controllerLeftStick, GamepadExtra::deadzone());
      if (left.magnitudeSquared() > 0.0f)
        m_player->setMoveVector(left);
      else if (agentVectorArm)
        m_player->setMoveVector(m_agentPlayMoveArm->vector);
      else
        m_player->setMoveVector(Vec2F());
    } else if (agentVectorArm) {
      m_player->setMoveVector(m_agentPlayMoveArm->vector);
    } else {
      m_player->setMoveVector(Vec2F());
    }

    m_voice->setInput(m_input->bindHeld("opensb", "pushToTalk"));
    DataStreamBuffer voiceData;
    voiceData.setByteOrder(ByteOrder::LittleEndian);
    //voiceData.writeBytes(VoiceBroadcastPrefix.utf8Bytes()); transmitting with SE compat for now
    bool needstoSendVoice = m_voice->send(voiceData, 5000);

    auto checkDisconnection = [this]() {
      if (!m_universeClient->isConnected()) {
        m_cinematicOverlay->stop();
        String errMessage;
        if (auto disconnectReason = m_universeClient->disconnectReason())
          errMessage = strf("You were disconnected from the server for the following reason:\n{}", *disconnectReason);
        else
          errMessage = "Client-server connection no longer valid!";
        setError(errMessage);
        changeState(MainAppState::Title);
        return true;
      }

      return false;
    };

    if (checkDisconnection())
      return;

    m_mainInterface->preUpdate(dt);

    // Extra 5 H-HIDE: historically hid OS cursor during short-leash stick aim.
    // OT-351 bolinha: stick drives visible cursor to screen edges — do not hide
    // while HybridDeck stick-aim is active. Still force-show on UI/menus/unplug.
    {
      // OT-383: Mouse mode keeps OS cursor; Bolinha keeps OT-351 force-show (no H-HIDE).
      bool forceShowCursor = !m_controllerInput || !GamepadExtra::active()
          || !m_player || m_mainInterface->inputFocus()
          || m_cinematicOverlay->suppressInput() || m_mainInterface->gamepadMenusOpen()
          || GamepadExtra::aimControlMode() == GamepadExtra::AimControlMode::Mouse
          || GamepadExtra::usesStickForUiCursor();
      if (forceShowCursor || GamepadExtra::rightStickCursorActive()) {
        if (GamepadExtra::aimCursorHidden() && m_guiContext)
          m_guiContext->applicationController()->setCursorVisible(true);
        GamepadExtra::setAimCursorHidden(false);
        // Do NOT wipe raw shoulder held/pulse here — UI focus flicker destroyed H-SWAP @8378d53d.
        m_gamepadHotbarChordPrev = false;
        m_gamepadWasHotbarChord = false;
        m_gamepadHotbarExitGrace = 0;
        m_gamepadRightStickWasOut = false;
        m_gamepadHideCursorMousePosValid = false;
      } else {
        float dzHide = GamepadExtra::deadzone();
        bool rOutHide = GamepadExtra::applyDeadzone(m_controllerRightStick, dzHide).magnitudeSquared() > 0.0f;
        // Rising edge only — mouse peek while R still out stays visible (stick-wins aim).
        if (rOutHide && !m_gamepadRightStickWasOut) {
          GamepadExtra::setAimCursorHidden(true);
          if (m_guiContext)
            m_guiContext->applicationController()->setCursorVisible(false);
          // Anchor mouse pos so absolute-only moves still resume.
          m_gamepadHideCursorMousePos = m_input->mousePosition();
          m_gamepadHideCursorMousePosValid = true;
        }
        m_gamepadRightStickWasOut = rOutHide;
      }
    }

    // OT-405: R-stick Cursor role → relative mouse / soft pointer (#262 latch).
    if (m_controllerInput && GamepadExtra::rightStickCursorActive() && m_mainInterface) {
      float dzCur = GamepadExtra::deadzone();
      Vec2F stick = GamepadExtra::applyDeadzone(m_controllerRightStick, dzCur);
      if (stick.magnitudeSquared() > 0.0f) {
        float speed = GamepadExtra::rightStickCursorSpeed();
        Vec2F delta(stick[0] * speed * dt, -stick[1] * speed * dt);
        m_mainInterface->setCursorScreenPosition(m_mainInterface->cursorScreenPosition() + delta, true);
        GamepadExtra::noteSoftPointerActivity();
      }
    }

    // Extra 5 G-T0…G-T6 HybridDeck B1: R3 = Ctrl (cam while aiming). Stick aim
    // pipeline + optional G-T6 AimUse / MoveStickAim (defaults OFF).
    // G-T4 PreferSolid: precompute useHeld before smart (¬reuse stickAiming set inside apply).
    if (m_controllerInput && m_player && !m_mainInterface->inputFocus()
        && !m_cinematicOverlay->suppressInput() && !m_mainInterface->gamepadMenusOpen()) {
      bool stickAiming = false;
      float trig = GamepadExtra::triggerThreshold();
      float dz = GamepadExtra::deadzone();
      bool rOutDz = GamepadExtra::applyDeadzone(m_controllerRightStick, dz).magnitudeSquared() > 0.0f;
      bool lOutDz = GamepadExtra::applyDeadzone(m_controllerLeftStick, dz).magnitudeSquared() > 0.0f;
      bool aimStickOut = rOutDz || (GamepadExtra::moveStickAim() && lOutDz);
      // PreferSolid gate = primary path only (RT / primaryFire / AimUse·rOutDz). LT/alt never.
      bool useHeld = m_input->bindHeld("gamepad", "primaryFire")
          || m_controllerTriggerRight >= trig
          || (GamepadExtra::aimUseWhileAiming() && aimStickOut);
      // OT-383: screen-edge bolinha only in Bolinha mode; Mouse leaves aim to cursor path.
      if (GamepadExtra::stickBolinhaAimActive()) {
        auto applyWorldAim = [&](Vec2F worldAim) {
          worldAim = GamepadExtra::maybeSnapAim(worldAim);
          if (GamepadExtra::aimSmartMode() != GamepadExtra::AimSmartMode::Off) {
            if (auto* world = m_player->world()) {
              HashSet<Vec2I> occupied;
              auto path = GamepadExtra::tilesAlongAim(
                  Vec2I::floor(m_player->position()), Vec2I::floor(worldAim), GamepadExtra::aimSmartMaxSteps());
              static Vec2I const neighbors[4] = {Vec2I(1, 0), Vec2I(-1, 0), Vec2I(0, 1), Vec2I(0, -1)};
              for (auto const& tile : path) {
                if (world->tileIsOccupied(tile, TileLayer::Foreground))
                  occupied.add(tile);
                for (auto const& d : neighbors) {
                  Vec2I n = tile + d;
                  if (world->tileIsOccupied(n, TileLayer::Foreground))
                    occupied.add(n);
                }
              }
              worldAim = GamepadExtra::maybeSmartAim(m_player->position(), worldAim, occupied, useHeld);
            }
          }
          m_player->aim(worldAim);
          stickAiming = true;
        };

        // OT-351: absolute stick → screen edge along ray → screenToWorld → aim.
        // Visible bolinha = explicit drawable at screen pos (OS cursor alone is insufficient).
        auto applyScreenEdgeStick = [&](Vec2F stick) -> bool {
          if (!m_guiContext || !m_worldPainter)
            return false;
          auto screenPos = GamepadExtra::screenEdgeAimScreenPos(stick, m_guiContext->windowSize());
          if (!screenPos)
            return false;
          m_mainInterface->setCursorScreenPosition(*screenPos, false);
          m_mainInterface->setStickBolinhaScreenPos(*screenPos);
          applyWorldAim(m_worldPainter->camera().screenToWorld(*screenPos));
          return true;
        };

        if (applyScreenEdgeStick(m_controllerRightStick)) {
          GamepadExtra::resetAimAssistState();
        } else if (GamepadExtra::moveStickAim() && applyScreenEdgeStick(m_controllerLeftStick)) {
          GamepadExtra::resetAimAssistState();
        } else {
          m_mainInterface->setStickBolinhaScreenPos({});
          GamepadExtra::resetAimAssistState();
        }
      } else {
        m_mainInterface->setStickBolinhaScreenPos({});
        GamepadExtra::resetAimAssistState();
      }

      bool wantPrimary = m_input->bindHeld("gamepad", "primaryFire")
          || m_controllerTriggerRight >= trig
          || (GamepadExtra::aimUseWhileAiming() && stickAiming);
      bool wantAlt = m_input->bindHeld("gamepad", "altFire")
          || m_controllerTriggerLeft >= trig;
      // OT-402: dedicated Vehicle Horn bind (default DPadRight) → AltFire while lounging
      // (vanilla hoverbike horn). LT/altFire still horns; this makes the control discoverable.
      if (m_player->loungingIn() && m_input->bindHeld("gamepad", "vehicleHorn"))
        wantAlt = true;
      if (wantPrimary && !m_gamepadPrimaryFireHeld)
        m_player->beginPrimaryFire();
      else if (!wantPrimary && m_gamepadPrimaryFireHeld)
        m_player->endPrimaryFire();
      if (wantAlt && !m_gamepadAltFireHeld)
        m_player->beginAltFire();
      else if (!wantAlt && m_gamepadAltFireHeld)
        m_player->endAltFire();
      m_gamepadPrimaryFireHeld = wantPrimary;
      m_gamepadAltFireHeld = wantAlt;

      // Extra 5 G-T7: opt-in auto-select BeamAxe while stick-aiming occupied FG.
      if (GamepadExtra::stickBolinhaAimActive() && GamepadExtra::autoSelectBeam()) {
        bool wantBeam = stickAiming;
        if (wantBeam) {
          if (auto* world = m_player->world())
            wantBeam = world->tileIsOccupied(Vec2I::floor(m_player->aimPosition()), TileLayer::Foreground);
          else
            wantBeam = false;
        }
        auto inventory = m_player->inventory();
        if (wantBeam && inventory->essentialItem(EssentialItem::BeamAxe)) {
          if (!m_gamepadAutoBeamLatched) {
            m_gamepadAutoBeamRestore = inventory->selectedActionBarLocation();
            inventory->selectActionBarLocation(EssentialItem::BeamAxe);
            m_gamepadAutoBeamLatched = true;
          }
        } else if (m_gamepadAutoBeamLatched) {
          if (m_gamepadAutoBeamRestore)
            inventory->selectActionBarLocation(*m_gamepadAutoBeamRestore);
          m_gamepadAutoBeamRestore = {};
          m_gamepadAutoBeamLatched = false;
        }
      } else if (m_gamepadAutoBeamLatched) {
        auto inventory = m_player->inventory();
        if (m_gamepadAutoBeamRestore)
          inventory->selectActionBarLocation(*m_gamepadAutoBeamRestore);
        m_gamepadAutoBeamRestore = {};
        m_gamepadAutoBeamLatched = false;
      }

      // Extra 5 G-T7: essentialCycle bind (default unbound) cycles essentials with items.
      if (m_input->bindDown("gamepad", "essentialCycle")) {
        auto inventory = m_player->inventory();
        unsigned hasMask = 0;
        for (unsigned i = 0; i < EssentialItemCount; ++i) {
          if (inventory->essentialItem((EssentialItem)i))
            hasMask |= (1u << i);
        }
        Maybe<unsigned> cur;
        auto abl = inventory->selectedActionBarLocation();
        if (abl.is<EssentialItem>())
          cur = (unsigned)abl.get<EssentialItem>();
        if (auto next = GamepadExtra::nextEssentialIndex(cur, hasMask))
          inventory->selectActionBarLocation((EssentialItem)*next);
      }
    } else {
      if (m_mainInterface)
        m_mainInterface->setStickBolinhaScreenPos({});
      if (!m_controllerInput) {
        if (m_gamepadPrimaryFireHeld) {
          m_player->endPrimaryFire();
          m_gamepadPrimaryFireHeld = false;
        }
        if (m_gamepadAltFireHeld) {
          m_player->endAltFire();
          m_gamepadAltFireHeld = false;
        }
        m_gamepadInteractHeld = false;
        m_gamepadAutoBeamLatched = false;
        m_gamepadAutoBeamRestore = {};
      }
    }

    m_universeClient->update(dt);

    if (checkDisconnection())
      return;

    if (worldClient) {
      m_worldPainter->update(dt);
      auto& broadcastCallback = worldClient->broadcastCallback();
      if (!broadcastCallback) {
        broadcastCallback = [&](PlayerPtr player, StringView broadcast) -> bool {
          auto& view = broadcast.utf8();
          if (view.rfind(VoiceBroadcastPrefix.utf8(), 0) != NPos) {
            auto entityId = player->entityId();
            auto speaker = m_voice->speaker(connectionForEntity(entityId));
            speaker->entityId = entityId;
            speaker->name = player->name();
            speaker->position = player->mouthPosition();
            m_voice->receive(speaker, view.substr(VoiceBroadcastPrefix.utf8Size()));
          }
          return true;
        };
      }

      if (worldClient->inWorld()) {
        if (needstoSendVoice) {
          auto signature = Curve25519::sign(voiceData.ptr(), voiceData.size());
          std::string_view signatureView((char*)signature.data(), signature.size());
          std::string_view audioDataView(voiceData.ptr(), voiceData.size());
          auto broadcast = strf("data\0voice\0{}{}"s, signatureView, audioDataView);
          worldClient->sendSecretBroadcast(broadcast, true, false); // Already compressed by Opus.
        }
        if (auto mainPlayer = m_universeClient->mainPlayer()) {
          auto localSpeaker = m_voice->localSpeaker();
          localSpeaker->position = mainPlayer->position();
          localSpeaker->entityId = mainPlayer->entityId();
          localSpeaker->name = mainPlayer->name();
        }
        m_voice->setLocalSpeaker(worldClient->connection());
      }
      worldClient->setInteractiveHighlightMode(isActionTaken(InterfaceAction::ShowLabels));
    }
    updateCamera(dt);

    m_cinematicOverlay->update(dt);
    pollAgentUiBridge();
    m_mainInterface->update(dt);
    m_mainMixer->update(dt, m_cinematicOverlay->muteSfx(), m_cinematicOverlay->muteMusic());
    m_mainMixer->setSpeed(GlobalTimescale);

    bool inputActive = m_mainInterface->textInputActive();
    m_input->setTextInputActive(inputActive);
    if (inputActive)
      app->setTextArea(m_mainInterface->paneManager()->keyboardCapturedWidget()->keyboardCaptureArea());
    else
      app->setTextArea();
    app->setAcceptingTextInput(inputActive);

    for (auto const& interactAction : m_player->pullInteractActions())
      m_mainInterface->handleInteractAction(interactAction);

    if (m_universeServer) {
      if (auto p2pNetworkingService = app->p2pNetworkingService()) {
        for (auto& p2pClient : p2pNetworkingService->acceptP2PConnections())
          m_universeServer->addClient(UniverseConnection(P2PPacketSocket::open(std::move(p2pClient))));
      }

      m_universeServer->setPause(m_mainInterface->escapeDialogOpen());
    }

    Vec2F aimPosition = m_player->aimPosition();
    float fps = app->renderFps();
    LogMap::set("client_render_rate", strf("{:4.2f} FPS ({:4.2f}ms)", fps, (1.0f / app->renderFps()) * 1000.0f));
    LogMap::set("client_update_rate", strf("{:4.2f}Hz", app->updateRate()));
    LogMap::set("player_pos", strf("[ ^#f45;{:4.2f}^reset;, ^#49f;{:4.2f}^reset; ]", m_player->position()[0], m_player->position()[1]));
    LogMap::set("player_vel", strf("[ ^#f45;{:4.2f}^reset;, ^#49f;{:4.2f}^reset; ]", m_player->velocity()[0], m_player->velocity()[1]));
    LogMap::set("player_aim", strf("[ ^#f45;{:4.2f}^reset;, ^#49f;{:4.2f}^reset; ]", aimPosition[0], aimPosition[1]));
    if (auto world = m_universeClient->worldClient()) {
      auto aim = Vec2I::floor(aimPosition);
      LogMap::set("tile_liquid_level", toString(world->liquidLevel(aim).level));
      LogMap::set("tile_dungeon_id", world->isTileProtected(aim) ? strf("^red;{}", world->dungeonId(aim)) : toString(world->dungeonId(aim)));
    }

    if (m_mainInterface->currentState() == MainInterface::ReturnToTitle)
      changeState(MainAppState::Title);

  } catch (std::exception& e) {
    setError("Exception caught in client main-loop", e);
  }
}

bool ClientApplication::isActionTaken(InterfaceAction action) const {
  for (auto keyEvent : m_heldKeyEvents) {
    if (m_guiContext->actions(keyEvent).contains(action))
      return true;
  }

  return false;
}

bool ClientApplication::isActionTakenEdge(InterfaceAction action) const {
  for (auto keyEvent : m_edgeKeyEvents) {
    if (m_guiContext->actions(keyEvent).contains(action))
      return true;
  }

  return false;
}

void ClientApplication::updateCamera(float dt) {
  if (!m_universeClient->worldClient())
    return;

  WorldCamera& camera = m_worldPainter->camera();
  camera.update(dt);

  if (m_mainInterface->fixedCamera())
    return;

  auto assets = m_root->assets();

  const float triggerRadius = 100.0f;
  const float deadzone = 0.1f;
  const float panFactor = 1.5f;
  float cameraSpeedFactor = 30.0f / m_root->configuration()->get("cameraSpeedFactor").toFloat();
  cameraSpeedFactor /= (dt * 60.f);

  auto playerCameraPosition = m_player->cameraPosition();

  // Extra 5 G-T0 B1 + OT-377 Fix A/B:
  // - Stick pan still gated by R3/`cameraClick` (tilt alone ¬pan).
  // - Fix A: allow KBM CameraShift (Ctrl) while Hybrid+pad active, but suppress
  //   when L1/`hotbarPrev` is held so L1→Ctrl OS leaks cannot pan (L1 stays hotbar).
  // - Fix B: stick pan magnitude uses cameraPanSensitivity (>1 saturates mid-tilt).
  // Aim continues while R3 held. DenseUint32 OFF.
  bool gamepadCamera = m_controllerInput && m_input
      && GamepadExtra::usesStickAim()
      && !GamepadExtra::rightStickCursorActive()
      && m_input->bindHeld("gamepad", "cameraClick");
  bool l1Held = m_controllerInput && (m_gamepadShoulderPrevHeld
      || (m_input && m_input->bindHeld("gamepad", "hotbarPrev")));
  bool kbmCamera = isActionTaken(InterfaceAction::CameraShift) && !l1Held;
  Maybe<Vec2F> gamepadPan = gamepadCamera
      ? GamepadExtra::cameraPanDirection(m_controllerRightStick, GamepadExtra::deadzone())
      : Maybe<Vec2F>();

  // B496 / OT-406+: R3 pan mirrors native Ctrl+CameraShift — world delta toward the
  // bolinha (screenEdgeAim) with distance-proportional magnitude (triggerRadius),
  // not stick-tilt unit pan. Previously only H-HIDE used edge-ball; visible bolinha
  // fell through to stick-dir and felt weak vs Ctrl→mouse distance pull.
  Maybe<Vec2F> camRefScreen;
  bool cursorStylePadCam = false;
  if (gamepadCamera && GamepadExtra::stickBolinhaAimActive() && m_guiContext) {
    camRefScreen = GamepadExtra::screenEdgeAimScreenPos(
        m_controllerRightStick, m_guiContext->windowSize());
    if (camRefScreen) {
      GamepadExtra::setCameraEdgeBallScreenPos(camRefScreen);
      cursorStylePadCam = true;
    } else if (auto latched = GamepadExtra::cameraEdgeBallScreenPosLatch()) {
      // Stick in DZ while R3 held: keep last bolinha ref (Ctrl keeps mouse pos).
      camRefScreen = latched;
      cursorStylePadCam = true;
    }
  } else if (!gamepadCamera) {
    GamepadExtra::setCameraEdgeBallScreenPos({});
  }

  if (gamepadCamera || kbmCamera) {
    m_snapBackCameraOffset = false;
    m_cameraOffsetDownTime += dt;
    Vec2F aim;
    float effectivePanFactor = panFactor;
    bool useCursorStyleMagnitude = false;
    if (cursorStylePadCam && camRefScreen) {
      aim = m_universeClient->worldClient()->geometry().diff(
          camera.screenToWorld(*camRefScreen), playerCameraPosition);
      // DualSense R3 travel compensation still applies; magnitude model = Ctrl.
      effectivePanFactor = panFactor * GamepadExtra::cameraPanFactor();
      useCursorStyleMagnitude = true;
    } else if (gamepadPan) {
      // Mouse mode / Cursor-role: stick-dir fallback (no bolinha screen ref).
      aim = *gamepadPan;
      effectivePanFactor = panFactor * GamepadExtra::cameraPanFactor();
      float stickMag = aim.magnitude();
      if (stickMag > 0.0f) {
        float curved = GamepadExtra::applyAimSensitivity(stickMag, GamepadExtra::cameraPanSensitivity());
        aim *= curved / stickMag;
      }
    } else if (kbmCamera) {
      // Native: aim = world(player → mouse); magnitude ∝ pixel distance / triggerRadius.
      aim = m_universeClient->worldClient()->geometry().diff(
          m_mainInterface->cursorWorldPosition(), playerCameraPosition);
      useCursorStyleMagnitude = true;
    }

    float magnitude = (gamepadPan && !useCursorStyleMagnitude)
        ? aim.magnitude()
        : aim.magnitude() / (triggerRadius / camera.pixelRatio());
    if (magnitude > deadzone) {
      float cameraXOffset = aim.x() / magnitude;
      float cameraYOffset = aim.y() / magnitude;
      magnitude = (magnitude - deadzone) / (1.0 - deadzone);
      if (magnitude > 1)
        magnitude = 1;
      cameraXOffset *= magnitude * 0.5f * camera.pixelRatio() * effectivePanFactor;
      cameraYOffset *= magnitude * 0.5f * camera.pixelRatio() * effectivePanFactor;
      m_cameraXOffset = (m_cameraXOffset * (cameraSpeedFactor - 1.0) + cameraXOffset) / cameraSpeedFactor;
      m_cameraYOffset = (m_cameraYOffset * (cameraSpeedFactor - 1.0) + cameraYOffset) / cameraSpeedFactor;
    }
  } else {
    if (m_cameraOffsetDownTime > 0.0f && m_cameraOffsetDownTime < 0.333333f)
      m_snapBackCameraOffset = true;
    if (m_snapBackCameraOffset) {
      m_cameraXOffset = (m_cameraXOffset * (cameraSpeedFactor - 1.0)) / cameraSpeedFactor;
      m_cameraYOffset = (m_cameraYOffset * (cameraSpeedFactor - 1.0)) / cameraSpeedFactor;
    }
    m_cameraOffsetDownTime = 0.f;
  }
  Vec2F newCameraPosition;

  newCameraPosition.setX(playerCameraPosition.x());
  newCameraPosition.setY(playerCameraPosition.y());

  auto baseCamera = newCameraPosition;

  const float cameraSmoothRadius = assets->json("/interface.config:cameraSmoothRadius").toFloat();
  const float cameraSmoothFactor = assets->json("/interface.config:cameraSmoothFactor").toFloat();

  auto cameraSmoothDistance = m_universeClient->worldClient()->geometry().diff(m_cameraPositionSmoother, newCameraPosition).magnitude();
  if (cameraSmoothDistance > cameraSmoothRadius) {
    auto cameraDelta = m_universeClient->worldClient()->geometry().diff(m_cameraPositionSmoother, newCameraPosition);
    m_cameraPositionSmoother = newCameraPosition + cameraDelta.normalized() * cameraSmoothRadius;
    m_cameraSmoothDelta = {};
  }

  auto cameraDelta = m_universeClient->worldClient()->geometry().diff(m_cameraPositionSmoother, newCameraPosition);
  if (cameraDelta.magnitude() > assets->json("/interface.config:cameraSmoothDeadzone").toFloat())
    newCameraPosition = newCameraPosition + cameraDelta * (cameraSmoothFactor - 1.0) / cameraSmoothFactor;
  m_cameraPositionSmoother = newCameraPosition;

  newCameraPosition.setX(newCameraPosition.x() + m_cameraXOffset / camera.pixelRatio());
  newCameraPosition.setY(newCameraPosition.y() + m_cameraYOffset / camera.pixelRatio());

  auto smoothDelta = newCameraPosition - baseCamera;

  m_worldPainter->setCameraPosition(m_universeClient->worldClient()->geometry(), baseCamera + (smoothDelta + m_cameraSmoothDelta) * 0.5f);
  m_cameraSmoothDelta = smoothDelta;

  m_universeClient->worldClient()->setClientWindow(camera.worldTileRect());
}

void ClientApplication::sampleNativeInputEvents() {
  if (!AgentUi::inputEventLogEnabled() || !m_input)
    return;

  auto edge = [&](bool now, bool& prev, String const& kind, JsonObject fields) {
    if (now == prev)
      return;
    fields["down"] = now;
    fields["source"] = String("native");
    AgentUi::logInputEvent(kind, fields);
    prev = now;
  };

  edge(isActionTaken(InterfaceAction::CameraShift), m_inputLogPrevCameraShift, "key",
      JsonObject{{"action", String("CameraShift")}});
  edge(isActionTaken(InterfaceAction::PlayerLeft), m_inputLogPrevMoveLeft, "key",
      JsonObject{{"action", String("PlayerLeft")}});
  edge(isActionTaken(InterfaceAction::PlayerRight), m_inputLogPrevMoveRight, "key",
      JsonObject{{"action", String("PlayerRight")}});
  edge(isActionTaken(InterfaceAction::PlayerUp), m_inputLogPrevMoveUp, "key",
      JsonObject{{"action", String("PlayerUp")}});
  edge(isActionTaken(InterfaceAction::PlayerDown), m_inputLogPrevMoveDown, "key",
      JsonObject{{"action", String("PlayerDown")}});
  edge(isActionTaken(InterfaceAction::PlayerJump), m_inputLogPrevJump, "key",
      JsonObject{{"action", String("PlayerJump")}});

  bool cameraClick = m_controllerInput && m_input->bindHeld("gamepad", "cameraClick");
  edge(cameraClick, m_inputLogPrevCameraClick, "pad", JsonObject{{"button", String("cameraClick")}});
  bool primaryFire = m_controllerInput && (m_input->bindHeld("gamepad", "primaryFire")
      || m_controllerTriggerRight >= GamepadExtra::triggerThreshold());
  edge(primaryFire, m_inputLogPrevPrimaryFire, "pad", JsonObject{{"button", String("primaryFire")}});

  float dz = GamepadExtra::deadzone();
  bool stickOut = GamepadExtra::applyDeadzone(m_controllerRightStick, dz).magnitudeSquared() > 0.0f;
  if (stickOut != m_inputLogPrevStickOut) {
    AgentUi::logInputEvent("stick",
        JsonObject{{"stick", String("R")}, {"x", m_controllerRightStick[0]}, {"y", m_controllerRightStick[1]},
            {"outDz", stickOut}, {"source", m_agentStickInject ? String("inject") : String("native")}});
    m_inputLogPrevStickOut = stickOut;
  }
}

void ClientApplication::updateInputOsdOverlay() {
  if (!m_mainInterface)
    return;
  auto mode = AgentUi::inputOsdMode();
  if (mode == AgentUi::InputOsdMode::Off) {
    m_mainInterface->setInputOsdLines({});
    return;
  }

  StringList lines;
  String hybrid = GamepadExtra::mode() == GamepadExtraMode::HybridDeck ? "Hybrid" : "Off";
  bool r3 = m_controllerInput && m_input && m_input->bindHeld("gamepad", "cameraClick");
  bool ctrl = isActionTaken(InterfaceAction::CameraShift);
  String arm = "arms:idle";
  if (m_agentPlayMoveArm) {
    arm = strf("arm:{} t={}",
        m_agentPlayMoveArm->kind == AgentPlayMoveArm::Kind::Dir ? m_agentPlayMoveArm->dir : String("vector"),
        m_agentPlayMoveArm->ticksRemaining);
  } else if (m_agentPlayGotoFollow && m_agentPlayGotoFollow->active) {
    arm = strf("goto:follow i={}", m_agentPlayGotoFollow->pathIndex);
  }
  String inj = m_agentStickInject ? strf("inj:{}", m_agentStickInject->ticksRemaining) : "inj:off";
  lines.append(strf("IN {} R3:{} Ctrl:{} {}", hybrid, r3 ? "1" : "0", ctrl ? "1" : "0", arm));
  lines.append(inj);
  if (mode == AgentUi::InputOsdMode::Debug) {
    float dz = GamepadExtra::deadzone();
    float rMag = GamepadExtra::applyDeadzone(m_controllerRightStick, dz).magnitude();
    float lMag = GamepadExtra::applyDeadzone(m_controllerLeftStick, dz).magnitude();
    int steps = 0;
    bool following = m_agentPlayGotoFollow && m_agentPlayGotoFollow->active;
    if (m_agentPlayMoveArm)
      steps = m_agentPlayMoveArm->ticksRemaining;
    lines.append(strf("R:{:.2f} L:{:.2f} follow:{} steps:{}", rMag, lMag, following ? "1" : "0", steps));
  }
  m_mainInterface->setInputOsdLines(std::move(lines));
}

}

STAR_MAIN_APPLICATION(Star::ClientApplication);
