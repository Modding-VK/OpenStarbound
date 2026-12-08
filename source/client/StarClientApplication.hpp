#pragma once

#include "StarUniverseServer.hpp"
#include "StarUniverseClient.hpp"
#include "StarWorldPainter.hpp"
#include "StarGameTypes.hpp"
#include "StarMainInterface.hpp"
#include "StarMainMixer.hpp"
#include "StarTitleScreen.hpp"
#include "StarErrorScreen.hpp"
#include "StarCinematic.hpp"
#include "StarKeyBindings.hpp"
#include "StarMainApplication.hpp"
#include "StarInventoryTypes.hpp"

namespace Star {

STAR_CLASS(Input);
STAR_CLASS(Voice);

class ClientApplication : public Application {
public:
  void setPostProcessLayerPasses(String const& layer, unsigned const& passes);
  void setPostProcessGroupEnabled(String const& group, bool const& enabled, Maybe<bool> const& save);
  bool postProcessGroupEnabled(String const& group);
  Json postProcessGroups();
  virtual unsigned framesSkipped() const override;

protected:
  virtual void startup(StringList const& cmdLineArgs) override;
  virtual void shutdown() override;

  virtual void applicationInit(ApplicationControllerPtr appController) override;
  virtual void renderInit(RendererPtr renderer) override;

  virtual void windowChanged(WindowMode windowMode, Vec2U screenSize) override;

  virtual void processInput(InputEvent const& event) override;

  virtual void update() override;
  virtual void render() override;

  virtual void getAudioData(int16_t* stream, size_t len) override;

private:
  enum class MainAppState {
    Quit,
    Startup,
    SteamFlatpakWarning,
    Mods,
    ModsWarning,
    Splash,
    Error,
    Title,
    SinglePlayer,
    MultiPlayer
  };

  struct PendingMultiPlayerConnection {
    Variant<P2PNetworkingPeerId, HostAddressWithPort> server;
    String account;
    String password;
    bool forceLegacy;
  };
  
  struct PostProcessGroup {
    bool enabled;
  };
  
  struct PostProcessLayer {
    List<String> effects;
    unsigned passes;
    PostProcessGroup* group;
  };

  void renderReload();

  void changeState(MainAppState newState);
  void setError(String const& error);
  void setError(String const& error, std::exception const& e);

  void loadMods();
  void updateSteamFlatpakWarning(float dt);
  void updateMods(float dt);
  void updateModsWarning(float dt);
  void updateSplash(float dt);
  void updateError(float dt);
  void updateTitle(float dt);
  void updateRunning(float dt);
  // Extra 4 — poll <storage>/agent-ui/request.json for Desktop MCP bridge.
  void pollAgentUiBridge();
  // F3: flush deferred GL screenshot after render.
  void flushPendingAgentScreenshot();
  // Extra4 agent-play — apply armed move/fire intents each tick.
  void applyAgentPlayArms();
  Json handleAgentPlayMethod(String const& method, Json const& params);

  bool isActionTaken(InterfaceAction action) const;
  bool isActionTakenEdge(InterfaceAction action) const;

  void updateCamera(float dt);

  RootUPtr m_root;
  ThreadFunction<void> m_rootLoader;
  CallbackListenerPtr m_reloadListener;

  MainAppState m_state = MainAppState::Startup;

  // Valid after applicationInit is called
  MainMixerPtr m_mainMixer;
  GuiContextPtr m_guiContext;
  InputPtr m_input;
  VoicePtr m_voice;

  // Valid after renderInit is called the first time
  CinematicPtr m_cinematicOverlay;
  ErrorScreenPtr m_errorScreen;

  // Valid if main app state >= Title
  PlayerStoragePtr m_playerStorage;
  StatisticsPtr m_statistics;
  UniverseClientPtr m_universeClient;
  TitleScreenPtr m_titleScreen;

  // Valid if main app state > Title
  PlayerPtr m_player;
  WorldPainterPtr m_worldPainter;
  WorldRenderData m_renderData;
  MainInterfacePtr m_mainInterface;
  
  StringMap<PostProcessGroup> m_postProcessGroups;
  List<PostProcessLayer> m_postProcessLayers;
  StringMap<size_t> m_labelledPostProcessLayers;

  // Valid if main app state == SinglePlayer
  UniverseServerPtr m_universeServer;

  float m_cameraXOffset = 0.0f;
  float m_cameraYOffset = 0.0f;
  bool m_snapBackCameraOffset = false;
  float m_cameraOffsetDownTime = 0.f;
  Vec2F m_cameraPositionSmoother;
  Vec2F m_cameraSmoothDelta;
  int m_cameraZoomDirection = 0;

  unsigned m_framesSkipped = 0;
  float m_minInterfaceScale = 2;
  float m_maxInterfaceScale = 3;
  Vec2F m_crossoverRes;

  bool m_controllerInput;
  Vec2F m_controllerLeftStick;
  Vec2F m_controllerRightStick;
  float m_controllerTriggerLeft = 0.0f;
  float m_controllerTriggerRight = 0.0f;
  bool m_gamepadPrimaryFireHeld = false;
  bool m_gamepadAltFireHeld = false;
  bool m_gamepadInteractHeld = false;
  bool m_gamepadMenuStickActive = false;
  // Extra 5 H-SWAP: LB+RB single-fire latch (Prev∧Next → customBarGroup++).
  // Fires once on chord edge; lock until BOTH shoulders released (¬mid-hold spam).
  bool m_gamepadHotbarSwapLatched = false;
  bool m_gamepadHotbarChordPrev = false;
  bool m_gamepadWasHotbarChord = false;
  unsigned m_gamepadHotbarExitGrace = 0;
  // Raw shoulders (SDL ControllerButton) — ViGEm/XInput path may miss bindHeld latch.
  bool m_gamepadShoulderPrevHeld = false;
  bool m_gamepadShoulderNextHeld = false;
  bool m_gamepadShoulderPrevWasHeld = false;
  bool m_gamepadShoulderNextWasHeld = false;
  // One-shot: both shoulders seen down in this event pump (survives same-pump Up).
  bool m_gamepadHotbarChordPulse = false;
  // L1 + R2: one cycle pulse while both held; clear when either released.
  bool m_gamepadL1R2CycleLatched = false;
  // Extra 5 H-HIDE: rising R-out-DZ edge hides cursor (mouse peek stays until next edge).
  bool m_gamepadRightStickWasOut = false;
  Vec2F m_gamepadHideCursorMousePos;
  bool m_gamepadHideCursorMousePosValid = false;
  // Extra 5 G-T7: restore action bar after auto-select BeamAxe.
  bool m_gamepadAutoBeamLatched = false;
  Maybe<SelectedActionBarLocation> m_gamepadAutoBeamRestore;
  List<KeyDownEvent> m_heldKeyEvents;
  List<KeyDownEvent> m_edgeKeyEvents;

  Maybe<PendingMultiPlayerConnection> m_pendingMultiPlayerConnection;
  Maybe<HostAddressWithPort> m_currentRemoteJoin;
  int64_t m_timeSinceJoin = 0;

  ByteArray m_immediateFont;

  bool m_loggedUGCCheck;

  // Extra 4 F3 — path for deferred screenshot after render()
  Maybe<String> m_pendingAgentScreenshotPath;
  Maybe<String> m_pendingAgentScreenshotId;

  // Extra4 agent-play P0 — arm move / hold fire across ticks (1 req/poll).
  struct AgentPlayMoveArm {
    enum class Kind { Dir, Vector } kind = Kind::Dir;
    String dir;
    Vec2F vector;
    bool shift = false;
    int ticksRemaining = 0;
  };
  Maybe<AgentPlayMoveArm> m_agentPlayMoveArm;
  Maybe<String> m_agentPlayFireHand; // "primary" | "alt"
  int m_agentPlayFireHoldTicks = 0;

// Extra5 MCP stick inject — overrides SDL axes for N ticks (input.stick / play.stickAim).
  struct AgentStickInject {
    Vec2F left;
    Vec2F right;
    bool writeLeft = false;
    bool writeRight = false;
    int ticksRemaining = 0;
  };
  Maybe<AgentStickInject> m_agentStickInject;
  void applyAgentStickInject();

  // G-W4d / NG-PATH — sticky play.goto follow session (in-process, ¬disk).
  struct AgentPlayGotoFollow {
    Vec2F dest;
    String mode = "run";
    bool shift = true;
    int budget = 40;
    int stepTicks = 4;
    float tolerance = 1.5f;
    int pathIndex = 0;
    bool active = false;
    String planner = "thin"; // thin|deep
    List<Vec2F> waypoints; // agent-side / deep path remainder
  };
  Maybe<AgentPlayGotoFollow> m_agentPlayGotoFollow;

  // G-W5b inventory.delta — last bag/currency snapshot (in-process, ¬disk).
  Maybe<JsonArray> m_agentInvLastSlots;
  Maybe<JsonObject> m_agentInvLastCurrency;
  Maybe<String> m_agentInvLastHash;

  // G-WD0 combat.tail — ObserverStream cursors (in-process).
  uint64_t m_agentCombatTakenCursor = 0;
  uint64_t m_agentCombatDealtCursor = 0;

  // G-WP3 perf.mark — open begin marks (name → epoch ms).
  StringMap<int64_t> m_agentPerfMarks;

  // OT-382: native input.events edge sample + OSD lines.
  bool m_inputOsdConfigLoaded = false;
  bool m_inputLogPrevCameraShift = false;
  bool m_inputLogPrevCameraClick = false;
  bool m_inputLogPrevPrimaryFire = false;
  bool m_inputLogPrevMoveLeft = false;
  bool m_inputLogPrevMoveRight = false;
  bool m_inputLogPrevMoveUp = false;
  bool m_inputLogPrevMoveDown = false;
  bool m_inputLogPrevJump = false;
  bool m_inputLogPrevStickOut = false;
  void sampleNativeInputEvents();
  void updateInputOsdOverlay();
};

}
