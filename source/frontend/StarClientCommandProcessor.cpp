#include "StarClientCommandProcessor.hpp"
#include "StarItem.hpp"
#include "StarAssets.hpp"
#include "StarItemDatabase.hpp"
#include "StarPlayer.hpp"
#include "StarPlayerTech.hpp"
#include "StarPlayerInventory.hpp"
#include "StarPlayerLog.hpp"
#include "StarWorldClient.hpp"
#include "StarAiInterface.hpp"
#include "StarQuestInterface.hpp"
#include "StarStatistics.hpp"
#include "StarInterfaceLuaBindings.hpp"
#include "StarInput.hpp"
#include "StarWorldPerformance.hpp"
#include "StarWorkerPool.hpp"
#include "StarGlShareDonor.hpp"
#include "StarWorldGenerationComputeGl.hpp"
#include "StarWorldGenerationComputeRuntime.hpp"
#include "StarSectorHeatMapExtra.hpp"
#include "StarGamepadExtra.hpp"
#include "StarChatCommandAutocomplete.hpp"
#include "StarAgentUi.hpp"
#include "StarRoot.hpp"
#include "StarNoclip.hpp"

namespace Star {

ClientCommandProcessor::ClientCommandProcessor(UniverseClientPtr universeClient, CinematicPtr cinematicOverlay,
  MainInterfacePaneManager* paneManager, StringMap<StringList> macroCommands)
  : m_universeClient(std::move(universeClient)), m_cinematicOverlay(std::move(cinematicOverlay)),
  m_paneManager(paneManager), m_macroCommands(std::move(macroCommands)) {
  m_builtinCommands = {
    {"reload", bind(&ClientCommandProcessor::reload, this)},
    {"hotReload", bind(&ClientCommandProcessor::hotReload, this)},
    {"whoami", bind(&ClientCommandProcessor::whoami, this)},
    {"gravity", bind(&ClientCommandProcessor::gravity, this)},
    {"debug", bind(&ClientCommandProcessor::debug, this, _1)},
    {"boxes", bind(&ClientCommandProcessor::boxes, this)},
    {"sectors", bind(&ClientCommandProcessor::sectors, this)},
    {"gamepad", bind(&ClientCommandProcessor::gamepad, this)},
    {"gamepadsmart", bind(&ClientCommandProcessor::gamepadsmart, this)},
    {"gamepadaim", bind(&ClientCommandProcessor::gamepadaim, this, _1)},
    {"ui", bind(&ClientCommandProcessor::ui, this, _1)},
    {"input", bind(&ClientCommandProcessor::input, this, _1)},
    {"fullbright", bind(&ClientCommandProcessor::fullbright, this)},
    {"asyncLighting", bind(&ClientCommandProcessor::asyncLighting, this)},
    {"setGravity", bind(&ClientCommandProcessor::setGravity, this, _1)},
    {"resetGravity", bind(&ClientCommandProcessor::resetGravity, this)},
    {"noclip", bind(&ClientCommandProcessor::noclip, this, _1)},
    {"fixedCamera", bind(&ClientCommandProcessor::fixedCamera, this)},
    {"monochromeLighting", bind(&ClientCommandProcessor::monochromeLighting, this)},
    {"radioMessage", bind(&ClientCommandProcessor::radioMessage, this, _1)},
    {"clearRadioMessages", bind(&ClientCommandProcessor::clearRadioMessages, this)},
    {"clearCinematics", bind(&ClientCommandProcessor::clearCinematics, this)},
    {"startQuest", bind(&ClientCommandProcessor::startQuest, this, _1)},
    {"completeQuest", bind(&ClientCommandProcessor::completeQuest, this, _1)},
    {"failQuest", bind(&ClientCommandProcessor::failQuest, this, _1)},
    {"previewNewQuest", bind(&ClientCommandProcessor::previewNewQuest, this, _1)},
    {"previewQuestComplete", bind(&ClientCommandProcessor::previewQuestComplete, this, _1)},
    {"previewQuestFailed", bind(&ClientCommandProcessor::previewQuestFailed, this, _1)},
    {"clearScannedObjects", bind(&ClientCommandProcessor::clearScannedObjects, this)},
    {"played", bind(&ClientCommandProcessor::playTime, this)},
    {"deaths", bind(&ClientCommandProcessor::deathCount, this)},
    {"cinema", bind(&ClientCommandProcessor::cinema, this, _1)},
    {"suicide", bind(&ClientCommandProcessor::suicide, this)},
    {"naked", bind(&ClientCommandProcessor::naked, this)},
    {"resetAchievements", bind(&ClientCommandProcessor::resetAchievements, this)},
    {"statistic", bind(&ClientCommandProcessor::statistic, this, _1)},
    {"giveessentialitem", bind(&ClientCommandProcessor::giveEssentialItem, this, _1)},
    {"maketechavailable", bind(&ClientCommandProcessor::makeTechAvailable, this, _1)},
    {"enabletech", bind(&ClientCommandProcessor::enableTech, this, _1)},
    {"upgradeship", bind(&ClientCommandProcessor::upgradeShip, this, _1)},
    {"swap", bind(&ClientCommandProcessor::swap, this, _1)},
    {"respawnInWorld", bind(&ClientCommandProcessor::respawnInWorld, this, _1)},
    {"render", bind(&ClientCommandProcessor::render, this, _1)},
    {"worldgenShareSync", bind(&ClientCommandProcessor::worldgenShareSync, this)}
  };
}

ClientCommandProcessor::~ClientCommandProcessor() {
  WorldPerformanceOverlay::setEnabled(false);
  WorldPerformanceOverlay::setDetailed(false);
  WorkerPool::setMonitoringEnabled(false);
  SectorHeatMapExtra::setEnabled(false);
  m_sectorHeatMapEnabled = false;
}

bool ClientCommandProcessor::adminCommandAllowed() const {
  return Root::singleton().configuration()->get("allowAdminCommandsFromAnyone").toBool() ||
    m_universeClient->mainPlayer()->isAdmin();
}

String ClientCommandProcessor::previewQuestPane(StringList const& arguments, function<PanePtr(QuestPtr)> createPane) {
  Maybe<String> templateId = {};
  templateId = arguments[0];
  if (auto quest = createPreviewQuest(*templateId, arguments.at(1), arguments.at(2), m_universeClient->mainPlayer().get())) {
    auto pane = createPane(quest);
    m_paneManager->displayPane(PaneLayer::ModalWindow, pane);
    return "Previewed quest";
  }
  return "No such quest";
}

StringList ClientCommandProcessor::handleCommand(String const& commandLine, bool userInput) {
  Maybe<Input::ClipboardUnlock> unlock;
  if (userInput) // allow clipboard usage during this code
    unlock = Input::singleton().unlockClipboard();
  try {
    if (!commandLine.beginsWith("/"))
      throw StarException("ClientCommandProcessor expected command, does not start with '/'");

    String allArguments = commandLine.substr(1);
    String command = allArguments.extract();

    StringList result;
    if (auto builtinCommand = m_builtinCommands.maybe(command)) {
      result.append((*builtinCommand)(allArguments));
    } else if (auto macroCommand = m_macroCommands.maybe(command)) {
      for (auto const& c : *macroCommand) {
        if (c.beginsWith("/"))
          result.appendAll(handleCommand(c));
        else
          result.append(c);
      }
    } else {
      auto player = m_universeClient->mainPlayer();
      if (auto messageResult = player->receiveMessage(connectionForEntity(player->entityId()), "/" + command, {allArguments})) {
        if (messageResult->is<Json>()) {
          auto res = messageResult->ptr<Json>();
          if (res->isType(Json::Type::String))
            result.append(*res->stringPtr());
          else if (!res->isNull())
            result.append(res->repr(1, true));
        } else {
          Uuid uuid;
          m_commandPromises[uuid] = messageResult->get<RpcPromise<Json>>();
        }
      } else {
        m_universeClient->sendChat(commandLine, ChatSendMode::Broadcast);
      }
    }
    return result;
  } catch (ShellParsingException const& e) {
    Logger::error("Shell parsing exception: {}", outputException(e, false));
    return {"Shell parsing exception"};
  } catch (std::exception const& e) {
    Logger::error("Exception caught handling client command {}: {}", commandLine, outputException(e, true));
    return {strf("Exception caught handling client command {}", commandLine)};
  }
}

StringList ClientCommandProcessor::updatePromises() {
  StringList result;
  for (auto const& uuid : m_commandPromises.keys()) {
    if (m_commandPromises[uuid].finished()) {
      if (m_commandPromises[uuid].succeeded()) {
        auto res = m_commandPromises[uuid].result();
        if (res->isType(Json::Type::String))
          result.append(*res->stringPtr());
        else if (!res->isNull())
          result.append(res->repr(1, true));
      } else {
        result.append(strf("Error: {}", *m_commandPromises[uuid].error()));
      }
      m_commandPromises.remove(uuid);
    }
  }
  return result;
}

bool ClientCommandProcessor::debugDisplayEnabled() const {
  return m_debugDisplayEnabled;
}

bool ClientCommandProcessor::debugHudEnabled() const {
  return m_debugHudEnabled;
}

bool ClientCommandProcessor::threadPanelEnabled() const {
  return m_debugThreadsEnabled;
}

unsigned ClientCommandProcessor::threadPanelPage() const {
  return m_threadPanelPage;
}

bool ClientCommandProcessor::sectorHeatMapEnabled() const {
  return m_sectorHeatMapEnabled;
}

StringList ClientCommandProcessor::allowedAutocompleteCommands() const {
  bool isAdmin = adminCommandAllowed();
  // E3-R6: public extras align with openSbCommands / always-safe identity cmds.
  // Power-user + debug (`debug`, lighting, reload, …) arrive only via admin
  // builtins or help admin/debug tiers — not forced onto non-admin AC.
  static StringList const publicBuiltins = {
    "whoami", "played", "deaths", "sectors", "gamepad", "gamepadsmart", "gamepadaim", "ui", "input"
  };
  StringList extras = publicBuiltins;
  if (isAdmin) {
    for (auto const& pair : m_builtinCommands) {
      if (!extras.contains(pair.first.toLower()))
        extras.append(pair.first.toLower());
    }
    // E3-R5 Sketch A: macros are admin-only in Tab AC (drop non-admin else-append).
    for (auto const& pair : m_macroCommands)
      extras.append(pair.first.toLower());
  }

  Json help = JsonObject{};
  try {
    help = Root::singleton().assets()->json("/help.config");
  } catch (...) {
    // Assets may be unavailable in some harnesses; help tiers empty then.
  }
  return ChatCommandAutocomplete::allowedCommands(help, isAdmin, extras);
}

Maybe<String> ClientCommandProcessor::autocompleteCommand(String const& chatText, size_t& cycleIndex,
    StringList* matchedOut, size_t* selectedOut, bool reverse) const {
  return ChatCommandAutocomplete::complete(
      chatText, allowedAutocompleteCommands(), cycleIndex, matchedOut, selectedOut, reverse);
}

void ClientCommandProcessor::setHudVisible(bool visible) {
  m_hudVisible = visible;
  updatePerformanceOverlay();
}

void ClientCommandProcessor::updatePerformanceOverlay() {
  WorldPerformanceOverlay::setEnabled(m_hudVisible &&
      ((m_debugDisplayEnabled && m_debugHudEnabled) || m_debugThreadsEnabled));
  WorkerPool::setMonitoringEnabled(m_hudVisible && m_debugThreadsEnabled);
}

bool ClientCommandProcessor::fixedCameraEnabled() const {
  return m_fixedCameraEnabled;
}

String ClientCommandProcessor::reload() {
  Root::singleton().reload();
  return "Client Star::Root reloaded";
}

String ClientCommandProcessor::hotReload() {
  Root::singleton().hotReload();
  return "Hot-reloaded assets";
}

String ClientCommandProcessor::whoami() {
  return strf("Client: You are {}. You are {}an Admin.",
              m_universeClient->mainPlayer()->name(), m_universeClient->mainPlayer()->isAdmin() ? "" : "not ");
}

String ClientCommandProcessor::gravity() {
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  return toString(m_universeClient->worldClient()->gravity(m_universeClient->mainPlayer()->position()));
}

String ClientCommandProcessor::debug(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (!arguments.empty() && arguments.at(0).equalsIgnoreCase("threads")) {
    if (arguments.size() > 1 && arguments.at(1).equalsIgnoreCase("next")) {
      ++m_threadPanelPage;
      return "Thread panel: next page";
    }
    if (arguments.size() > 1 && arguments.at(1).equalsIgnoreCase("previous")) {
      if (m_threadPanelPage) --m_threadPanelPage;
      return "Thread panel: previous page";
    }
    m_debugThreadsEnabled = !m_debugThreadsEnabled;
    m_threadPanelPage = 0;
    updatePerformanceOverlay();
    return strf("Thread panel {}", m_debugThreadsEnabled ? "enabled" : "disabled");
  }
  if (!arguments.empty() && (arguments.at(0).equalsIgnoreCase("heatmap")
          || arguments.at(0).equalsIgnoreCase("sectorheatmap"))) {
    // Extra 1: Sector heat map — ON opens panel; OFF closes + clears Extra state.
    // Subcommands: cpu | queue|fila | n|grid <N> (viewport side; default StubGridN).
    if (arguments.size() > 1) {
      if (arguments.at(1).equalsIgnoreCase("n") || arguments.at(1).equalsIgnoreCase("grid")
          || arguments.at(1).equalsIgnoreCase("gridn")) {
        if (arguments.size() < 3)
          return strf("Usage: /debug heatmap n <{}-{}> (current {})",
              SectorHeatMapExtra::MinGridN, SectorHeatMapExtra::MaxGridN, SectorHeatMapExtra::gridN());
        try {
          int raw = lexicalCast<int>(arguments.at(2));
          if (raw < 0)
            return "Sector heat map gridN must be non-negative";
          SectorHeatMapExtra::setGridN(static_cast<size_t>(raw));
          return strf("Sector heat map gridN: {}", SectorHeatMapExtra::gridN());
        } catch (...) {
          return strf("Usage: /debug heatmap n <{}-{}>",
              SectorHeatMapExtra::MinGridN, SectorHeatMapExtra::MaxGridN);
        }
      }
      if (!m_sectorHeatMapEnabled) {
        m_sectorHeatMapEnabled = true;
        SectorHeatMapExtra::setEnabled(true);
      }
      if (arguments.at(1).equalsIgnoreCase("cpu")) {
        SectorHeatMapExtra::setView(SectorHeatMapView::CpuTick);
        return "Sector heat map view: CPU tick";
      }
      if (arguments.at(1).equalsIgnoreCase("queue") || arguments.at(1).equalsIgnoreCase("fila")) {
        SectorHeatMapExtra::setView(SectorHeatMapView::Queue);
        return "Sector heat map view: Fila";
      }
      return "Usage: /debug heatmap [cpu|queue|n <N>]";
    }
    m_sectorHeatMapEnabled = !m_sectorHeatMapEnabled;
    SectorHeatMapExtra::setEnabled(m_sectorHeatMapEnabled);
    return strf("Sector heat map {}", m_sectorHeatMapEnabled ? "enabled" : "disabled");
  }
  if (!arguments.empty() && arguments.at(0).equalsIgnoreCase("perf")) {
    m_debugPerformanceDetailed = !m_debugPerformanceDetailed;
    WorldPerformanceOverlay::setDetailed(m_debugPerformanceDetailed);
    return strf("Detailed performance profiling {}", m_debugPerformanceDetailed ? "enabled" : "disabled");
  }
  if (!arguments.empty() && arguments.at(0).equalsIgnoreCase("hud")) {
    m_debugHudEnabled = !m_debugHudEnabled;
    updatePerformanceOverlay();
    return strf("Debug HUD {}", m_debugHudEnabled ? "enabled" : "disabled");
  }
  else {
    m_debugDisplayEnabled = !m_debugDisplayEnabled;
    updatePerformanceOverlay();
    return strf("Debug display {}", m_debugDisplayEnabled ? "enabled" : "disabled");
  }
}

String ClientCommandProcessor::boxes() {
  auto worldClient = m_universeClient->worldClient();
  bool state = !worldClient->collisionDebug();
  worldClient->setCollisionDebug(state);
  return strf("Geometry debug display {}", state ? "enabled" : "disabled");
}

String ClientCommandProcessor::sectors() {
  auto worldClient = m_universeClient->worldClient();
  bool state = !worldClient->sectorGridDebug();
  worldClient->setSectorGridDebug(state);
  return strf("Sector boundary grid {}", state ? "enabled" : "disabled");
}

String ClientCommandProcessor::gamepad() {
  // Extra 5: chat alias for Options→Extras Gamepad Extra (default ON). Off ↔ HybridDeck.
  bool state = !GamepadExtra::enabled();
  GamepadExtra::setEnabled(state);
  if (!state)
    return "Gamepad Extra OFF (mode Off — HUD normal; Options→Extras or /gamepad)";
  if (GamepadExtra::deviceConnected())
    return "Gamepad Extra HybridDeck ON (pad connected — stick aim ≠ UI trackpad; R3=camera)";
  return "Gamepad Extra HybridDeck ON (no pad — HUD stays normal until connect)";
}

String ClientCommandProcessor::gamepadsmart() {
  // Extra 5 G-T4 UX C: /gamepadsmart toggles Assist (PlaceSurface) only.
  // PreferSolid is config key controllerAimSmartPreferSolid (explicit; never implied by Assist).
  bool state = !GamepadExtra::aimSmartAssist();
  GamepadExtra::setAimSmartAssist(state);
  if (GamepadExtra::aimSmartPreferSolid())
    return state
        ? "Gamepad Smart-ish Assist ON (PreferSolid still wins while controllerAimSmartPreferSolid=true)"
        : "Gamepad Smart-ish Assist OFF (PreferSolid still active via controllerAimSmartPreferSolid)";
  return state
      ? "Gamepad Smart-ish PlaceSurface ON (HybridDeck stick → surface empty tile)"
      : "Gamepad Smart-ish PlaceSurface OFF";
}

String ClientCommandProcessor::gamepadaim(String const& argumentsString) {
  // OT-383: /gamepadaim [mouse|bolinha|toggle|status] — Mouse ↔ Bolinha (¬trackpad).
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (arguments.empty() || arguments.at(0).equalsIgnoreCase("status") || arguments.at(0).equalsIgnoreCase("help")) {
    return strf("Aim control mode: {} (Hybrid stick bolinha {}; /gamepadaim mouse|bolinha|toggle; bind aimModeToggle=DPadLeft)",
        GamepadExtra::aimControlModeLabel(GamepadExtra::aimControlMode()),
        GamepadExtra::stickBolinhaAimActive() ? "active" : "gated");
  }
  String a = arguments.at(0).toLower();
  if (a == "toggle" || a == "swap") {
    GamepadExtra::toggleAimControlMode();
  } else if (a == "mouse" || a == "kbm" || a == "cursor") {
    GamepadExtra::setAimControlMode(GamepadExtra::AimControlMode::Mouse);
  } else if (a == "bolinha" || a == "joystick" || a == "stick" || a == "pad") {
    GamepadExtra::setAimControlMode(GamepadExtra::AimControlMode::Bolinha);
  } else {
    return "Usage: /gamepadaim mouse|bolinha|toggle|status";
  }
  return strf("Aim control mode → {} (stick bolinha {})",
      GamepadExtra::aimControlModeLabel(GamepadExtra::aimControlMode()),
      GamepadExtra::stickBolinhaAimActive() ? "active" : "gated");
}

String ClientCommandProcessor::input(String const& argumentsString) {
  // OT-382: /input events|osd — mirror MCP input.events / input.osd (Game Bar sync).
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (arguments.empty() || arguments.at(0).equalsIgnoreCase("help")) {
    return "Usage: /input events <enable|disable|status|clear|tail> [limit] | /input osd <off|compact|debug>";
  }
  if (arguments.at(0).equalsIgnoreCase("events")) {
    AgentUi::bindInputEventLogBridge(Root::singleton().toStoragePath(AgentUi::BridgeDirName));
    JsonObject params{{"action", "status"}};
    if (arguments.size() > 1) {
      String a = arguments.at(1);
      if (a.equalsIgnoreCase("on"))
        a = "enable";
      else if (a.equalsIgnoreCase("off"))
        a = "disable";
      else if (a.equalsIgnoreCase("read"))
        a = "tail";
      params["action"] = a;
    }
    if (arguments.size() > 2) {
      try {
        params["limit"] = lexicalCast<int>(arguments.at(2));
      } catch (...) {
      }
    }
    auto res = AgentUi::handleInputEventsRequest(params);
    if (!res.getBool("ok", false))
      return strf("input.events error: {}", res.getString("error", "unknown"));
    auto r = res.get("result");
    // JsonObject has no getString — wrap as Json (Sector FAIL @b0a1a8de L400).
    String action = Json(params).getString("action", "status");
    if (action == "tail")
      return strf("input.events tail enabled={} count={}", r.getBool("enabled"), r.getArray("events").size());
    return strf("input.events enabled={} path={} default=off", r.getBool("enabled"), r.getString("path", ""));
  }
  if (arguments.at(0).equalsIgnoreCase("osd")) {
    if (arguments.size() > 1) {
      auto osd = AgentUi::parseInputOsdMode(arguments.at(1));
      AgentUi::setInputOsdMode(osd);
      // Persist outside StarAgentUi (agent_ui_tests protocol-only ¬Root).
      Root::singleton().configuration()->set("agentInputOsd", String(AgentUi::inputOsdModeLabel(osd)));
    }
    return strf("input OSD → {} (config agentInputOsd)", AgentUi::inputOsdModeLabel(AgentUi::inputOsdMode()));
  }
  return "Usage: /input events <enable|disable|status|clear|tail> [limit] | /input osd <off|compact|debug>";
}

void ClientCommandProcessor::setAgentUiHandlers(
    function<Json(Maybe<String>, Maybe<String>)> listHandler,
    function<Json(String const&, Maybe<String>, Json const&)> invokeHandler) {
  m_agentUiList = std::move(listHandler);
  m_agentUiInvoke = std::move(invokeHandler);
}

Json ClientCommandProcessor::agentUiList(Maybe<String> context, Maybe<String> filter) const {
  if (!m_agentUiList)
    return JsonObject{{"ok", false}, {"error", "agent_ui_unavailable"}};
  return m_agentUiList(context, filter);
}

Json ClientCommandProcessor::agentUiInvoke(String const& id, Maybe<String> action, Json const& args) const {
  if (!m_agentUiInvoke)
    return JsonObject{{"ok", false}, {"error", "agent_ui_unavailable"}};
  return m_agentUiInvoke(id, action, args);
}

String ClientCommandProcessor::ui(String const& argumentsString) {
  // Extra 4 — /ui list|invoke|events without mouse coords. Privilege: public (openSbCommands).
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (arguments.empty() || arguments.at(0).equalsIgnoreCase("help")) {
    return "Usage: /ui list [context|filter] [filter] | /ui invoke <id> [action] [args...] | /ui events <enable|disable|status|clear|tail> [limit] | /ui sectors <grid|heatmap|open|close|dock left|dock right|cpu|queue>";
  }

  if (arguments.at(0).equalsIgnoreCase("events")) {
    // G4: mirror bridge ui.events (focus/click/value log · default OFF)
    AgentUi::bindEventLogBridge(Root::singleton().toStoragePath(AgentUi::BridgeDirName));
    JsonObject params{{"action", "status"}};
    if (arguments.size() > 1) {
      String a = arguments.at(1);
      if (a.equalsIgnoreCase("on"))
        a = "enable";
      else if (a.equalsIgnoreCase("off"))
        a = "disable";
      else if (a.equalsIgnoreCase("read"))
        a = "tail";
      params["action"] = a;
    }
    if (arguments.size() > 2) {
      try {
        params["limit"] = lexicalCast<int>(arguments.at(2));
      } catch (...) {
      }
    }
    return AgentUi::handleEventsRequest(params).printJson(0, true);
  }

  if (arguments.at(0).equalsIgnoreCase("list")) {
    // F9: /ui list [context] [filter] — context=title|world|options|widgets|error|all
    Maybe<String> context = String("world");
    Maybe<String> filter;
    if (arguments.size() > 1) {
      String a1 = arguments.at(1);
      if (a1.equalsIgnoreCase("title") || a1.equalsIgnoreCase("world") || a1.equalsIgnoreCase("options")
          || a1.equalsIgnoreCase("widgets") || a1.equalsIgnoreCase("error") || a1.equalsIgnoreCase("all")
          || a1.equalsIgnoreCase("cinematic")) {
        context = a1;
        if (arguments.size() > 2)
          filter = arguments.at(2);
      } else {
        filter = a1;
      }
    }
    auto result = agentUiList(context, filter);
    return result.printJson(0, true);
  }

  if (arguments.at(0).equalsIgnoreCase("sectors")) {
    if (arguments.size() < 2)
      return "Usage: /ui sectors <grid|heatmap|open|close|dock left|dock right|cpu|queue|n <N>>";
    String sub = arguments.at(1).toLower();
    if (sub == "grid")
      return agentUiInvoke("action.sectors.grid", {}, {}).printJson(0, true);
    if (sub == "heatmap")
      return agentUiInvoke("action.sectors.heatmap", {}, {}).printJson(0, true);
    if (sub == "open")
      return agentUiInvoke("action.sectors.heatmap.open", {}, {}).printJson(0, true);
    if (sub == "close")
      return agentUiInvoke("action.sectors.heatmap.close", {}, {}).printJson(0, true);
    if (sub == "cpu")
      return agentUiInvoke("action.sectors.view.cpu", {}, {}).printJson(0, true);
    if (sub == "queue" || sub == "fila")
      return agentUiInvoke("action.sectors.view.queue", {}, {}).printJson(0, true);
    if (sub == "dock") {
      String side = arguments.size() > 2 ? arguments.at(2).toLower() : "right";
      return agentUiInvoke(side == "left" ? "action.sectors.dock.left" : "action.sectors.dock.right", {}, {})
          .printJson(0, true);
    }
    if (sub == "n" || sub == "gridn") {
      if (arguments.size() < 3)
        return strf("Usage: /ui sectors n <{}-{}> (current {})",
            SectorHeatMapExtra::MinGridN, SectorHeatMapExtra::MaxGridN, SectorHeatMapExtra::gridN());
      try {
        int raw = lexicalCast<int>(arguments.at(2));
        return agentUiInvoke("action.sectors.heatmap.gridn", {}, JsonObject{{"n", raw}}).printJson(0, true);
      } catch (...) {
        return strf("Usage: /ui sectors n <{}-{}>", SectorHeatMapExtra::MinGridN, SectorHeatMapExtra::MaxGridN);
      }
    }
    return "Usage: /ui sectors <grid|heatmap|open|close|dock left|dock right|cpu|queue|n <N>>";
  }

  if (arguments.at(0).equalsIgnoreCase("invoke") || arguments.at(0).equalsIgnoreCase("click")) {
    if (arguments.size() < 2)
      return "Usage: /ui invoke <id> [action] [key=value...]";
    String id = arguments.at(1);
    Maybe<String> action;
    JsonObject args;
    size_t i = 2;
    if (arguments.size() > 2 && !arguments.at(2).contains("=")) {
      action = arguments.at(2);
      i = 3;
    }
    for (; i < arguments.size(); ++i) {
      auto kv = arguments.at(i).split("=", 1);
      if (kv.size() == 2)
        args[kv.get(0)] = kv.get(1);
    }
    return agentUiInvoke(id, action, args).printJson(0, true);
  }

  return "Usage: /ui list [context|filter] [filter] | /ui invoke <id> [action] | /ui events <enable|disable|status|clear|tail> [limit] | /ui sectors ...";
}

String ClientCommandProcessor::fullbright() {
  auto worldClient = m_universeClient->worldClient();
  bool state = !worldClient->fullBright();
  worldClient->setFullBright(state);
  return strf("Fullbright render lighting {}", state ? "enabled" : "disabled");
}

String ClientCommandProcessor::asyncLighting() {
  auto worldClient = m_universeClient->worldClient();
  bool state = !worldClient->asyncLighting();
  worldClient->setAsyncLighting(state);
  return strf("Asynchronous render lighting {}", state ? "enabled" : "disabled");
}

String ClientCommandProcessor::setGravity(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  m_universeClient->worldClient()->overrideGravity(lexicalCast<float>(arguments.at(0)));
  return strf("Gravity set to {} (This is client-side!)", arguments.at(0));
}

String ClientCommandProcessor::resetGravity() {
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  m_universeClient->worldClient()->resetGravity();
  return "Gravity reset";
}

String ClientCommandProcessor::noclip(String const& argumentsString) {
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (arguments.size() > 1)
    return "Usage: /noclip [speed]";

  float speed = NoclipDefaultSpeedMultiplier;
  if (!arguments.empty()) {
    auto parsed = noclipSpeedMultiplierFromArgument(arguments[0]);
    if (!parsed)
      return "Usage: /noclip [speed] (speed must be greater than 0, cap 16)";
    speed = *parsed;
  }

  auto player = m_universeClient->mainPlayer();
  if (!player || !player->inWorld() || player->isDead())
    return "Noclip requires a living player in a world.";

  bool enabled = player->toggleNoclip(speed);
  if (!enabled)
    return "Noclip disabled";
  return strf("Noclip enabled (speed x{})", player->noclipSpeedMultiplier());
}

String ClientCommandProcessor::fixedCamera() {
  m_fixedCameraEnabled = !m_fixedCameraEnabled;
  return strf("Fixed camera {}", m_fixedCameraEnabled ? "enabled" : "disabled");
}

String ClientCommandProcessor::monochromeLighting() {
  bool monochrome = !Root::singleton().configuration()->get("monochromeLighting").toBool();
  Root::singleton().configuration()->set("monochromeLighting", monochrome);
  return strf("Monochrome lighting {}", monochrome ? "enabled" : "disabled");
}

String ClientCommandProcessor::radioMessage(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  if (arguments.size() != 1)
    return "Must provide one argument";

  m_universeClient->mainPlayer()->queueRadioMessage(arguments.at(0));
  return "Queued radio message";
}

String ClientCommandProcessor::clearRadioMessages() {
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  m_universeClient->mainPlayer()->log()->clearRadioMessages();
  return "Player radio message records cleared!";
}

String ClientCommandProcessor::clearCinematics() {
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  m_universeClient->mainPlayer()->log()->clearCinematics();
  return "Player cinematic records cleared!";
}

String ClientCommandProcessor::startQuest(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  auto questArc = QuestArcDescriptor::fromJson(Json::parseSequence(arguments.at(0)).get(0));
  m_universeClient->questManager()->offer(make_shared<Quest>(questArc, 0, m_universeClient->mainPlayer().get()));
  return "Quest started";
}

String ClientCommandProcessor::completeQuest(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  m_universeClient->questManager()->getQuest(arguments.at(0))->complete();
  return strf("Quest {} complete", arguments.at(0));
}

String ClientCommandProcessor::failQuest(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  m_universeClient->questManager()->getQuest(arguments.at(0))->fail();
  return strf("Quest {} failed", arguments.at(0));
}

String ClientCommandProcessor::previewNewQuest(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  return previewQuestPane(arguments, [this](QuestPtr const& quest) {
    return make_shared<NewQuestInterface>(m_universeClient->questManager(), quest, m_universeClient->mainPlayer());
  });
}

String ClientCommandProcessor::previewQuestComplete(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  return previewQuestPane(arguments, [this](QuestPtr const& quest) {
    return make_shared<QuestCompleteInterface>(quest, m_universeClient->mainPlayer(), CinematicPtr{});
  });
}

String ClientCommandProcessor::previewQuestFailed(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  return previewQuestPane(arguments, [this](QuestPtr const& quest) {
    return make_shared<QuestFailedInterface>(quest, m_universeClient->mainPlayer());
  });
}

String ClientCommandProcessor::clearScannedObjects() {
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  m_universeClient->mainPlayer()->log()->clearScannedObjects();
  return "Player scanned objects cleared!";
}

String ClientCommandProcessor::playTime() {
  return strf("Total play time: {}", Time::printDuration(m_universeClient->mainPlayer()->log()->playTime()));
}

String ClientCommandProcessor::deathCount() {
  auto deaths = m_universeClient->mainPlayer()->log()->deathCount();
  return deaths ? strf("Total deaths: {}", deaths) : "Total deaths: 0. Well done!";
}

String ClientCommandProcessor::cinema(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  m_cinematicOverlay->load(Root::singleton().assets()->json(arguments.at(0)));
  if (arguments.size() > 1)
    m_cinematicOverlay->setTime(lexicalCast<float>(arguments.at(1)));
  return strf("Started cinematic {} at {}", arguments.at(0), arguments.size() > 1 ? arguments.at(1) : "beginning");
}

String ClientCommandProcessor::suicide() {
  m_universeClient->mainPlayer()->kill();
  return "You are now dead";
}

String ClientCommandProcessor::naked() {
  auto playerInventory = m_universeClient->mainPlayer()->inventory();
  for (auto slot : EquipmentSlotNames.leftValues())
    playerInventory->addItems(playerInventory->addToBags(playerInventory->takeSlot(slot)));
  return "You are now naked";
}

String ClientCommandProcessor::resetAchievements() {
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  if (m_universeClient->statistics()->reset()) {
    return "Achievements reset";
  }
  return "Unable to reset achievements";
}

String ClientCommandProcessor::statistic(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  StringList values;
  for (String const& statName : arguments) {
    values.append(strf("{} = {}", statName, m_universeClient->statistics()->stat(statName)));
  }
  return values.join("\n");
}

String ClientCommandProcessor::giveEssentialItem(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  if (arguments.size() < 2)
    return "Not enough arguments to /giveessentialitem";

  try {
    auto item = Root::singleton().itemDatabase()->item(ItemDescriptor(arguments.at(0)));
    auto slot = EssentialItemNames.getLeft(arguments.at(1));
    m_universeClient->mainPlayer()->inventory()->setEssentialItem(slot, item);
    return strf("Put {} in player slot {}", item->name(), arguments.at(1));
  } catch (MapException const& e) {
    return strf("Invalid essential item slot {}.", arguments.at(1));
  }
}

String ClientCommandProcessor::makeTechAvailable(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  if (arguments.size() == 0)
    return "Not enough arguments to /maketechavailable";

  m_universeClient->mainPlayer()->techs()->makeAvailable(arguments.at(0));
  return strf("Added {} to player's visible techs", arguments.at(0));
}

String ClientCommandProcessor::enableTech(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  if (arguments.size() == 0)
    return "Not enough arguments to /enabletech";

  m_universeClient->mainPlayer()->techs()->makeAvailable(arguments.at(0));
  m_universeClient->mainPlayer()->techs()->enable(arguments.at(0));
  return strf("Player tech {} enabled", arguments.at(0));
}

String ClientCommandProcessor::upgradeShip(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  if (!adminCommandAllowed())
    return "You must be an admin to use this command.";

  if (arguments.size() == 0)
    return "Not enough arguments to /upgradeship";

  auto shipUpgrades = Json::parseJson(arguments.at(0));
  m_universeClient->rpcInterface()->invokeRemote("ship.applyShipUpgrades", shipUpgrades);
  return strf("Upgraded ship");
}

String ClientCommandProcessor::swap(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);

  if (arguments.size() == 0) {
    m_paneManager->displayRegisteredPane(MainInterfacePanes::CharacterSwap);
    return "";
  }

  if (m_universeClient->switchPlayer(arguments[0]))
    return "Successfully swapped player";
  else
    return "Failed to swap player";
}

String ClientCommandProcessor::respawnInWorld(String const& argumentsString) {
  auto arguments = m_parser.tokenizeToStringList(argumentsString);
  auto worldClient = m_universeClient->worldClient();
  
  if (arguments.size() == 0)
    return strf("Respawn in this world is currently {}", worldClient->respawnInWorld() ? "true" : "false");

  bool respawnInWorld = Json::parse(arguments.at(0)).toBool();
  worldClient->setRespawnInWorld(respawnInWorld);
  return strf("Respawn in this world set to {} (This is client-side!)", respawnInWorld ? "true" : "false");
}

// Hardcoded render command, future version will write to the clipboard and possibly be implemented in Lua
String ClientCommandProcessor::render(String const& path) {
  if (path.empty()) {
    return "Specify a path to render an image, or for worn armor: "
           "^cyan;hat^reset;/^cyan;chest^reset;/^cyan;legs^reset;/^cyan;back^reset; "
           "or for body parts: "
           "^cyan;head^reset;/^cyan;body^reset;/^cyan;hair^reset;/^cyan;facialhair^reset;/"
           "^cyan;facialmask^reset;/^cyan;frontarm^reset;/^cyan;backarm^reset;/^cyan;emote^reset;";
  }
  AssetPath assetPath;
  bool outputSheet = false;
  String outputName = "render";
  auto player = m_universeClient->mainPlayer();
  if (player && path.utf8Size() < 100) {
    auto args = m_parser.tokenizeToStringList(path);
    auto first = args.maybeFirst().value().toLower();
    auto humanoid = player->humanoid();
    auto& identity = humanoid->identity();
    auto species = identity.imagePath.value(identity.species);
    outputSheet = true;
    outputName = first;
    if (first.equals("hat")) {
      assetPath.basePath = humanoid->headArmorFrameset();
      assetPath.directives += humanoid->headArmorDirectives();
    } else if (first.equals("chest")) {
      if (args.size() <= 1) {
        return "Chest armors have multiple spritesheets. Do: "
               "^white;/render chest ^cyan;front^reset;/^cyan;torso^reset;/^cyan;back^reset;. "
               "To repair old generated clothes, then also specify ^cyan;old^reset;.";
      }
      String sheet = args[1].toLower();
      outputName += " " + sheet;
      if (sheet == "torso") {
        assetPath.basePath = humanoid->chestArmorFrameset();
        assetPath.directives += humanoid->chestArmorDirectives();
      } else if (sheet == "front") {
        assetPath.basePath = humanoid->frontSleeveFrameset();
        assetPath.directives += humanoid->chestArmorDirectives();
      } else if (sheet == "back") {
        assetPath.basePath = humanoid->backSleeveFrameset();
        assetPath.directives += humanoid->chestArmorDirectives();
      } else {
        return strf("^red;Invalid chest sheet type '{}'^reset;", sheet);
      }
      // recovery for custom chests made by a very old generator
      if (args.size() > 2 && args[2].toLower() == "old" && assetPath.basePath.beginsWith("/items/armors/avian/avian-tier6separator/"))
          assetPath.basePath = "/items/armors/avian/avian-tier6separator/old/" + assetPath.basePath.substr(41);
    } else if (first.equals("legs")) {
      assetPath.basePath = humanoid->legsArmorFrameset();
      assetPath.directives += humanoid->legsArmorDirectives();
    } else if (first.equals("back")) {
      assetPath.basePath = humanoid->backArmorFrameset();
      assetPath.directives += humanoid->backArmorDirectives();
    } else if (first.equals("body")) {
      assetPath.basePath = humanoid->getBodyFromIdentity();
      assetPath.directives += identity.bodyDirectives;
    } else if (first.equals("head")) {
      outputSheet = false;
      assetPath.basePath = humanoid->getHeadFromIdentity();
      assetPath.subPath = String("normal");
      assetPath.directives += identity.bodyDirectives;
    } else if (first.equals("hair")) {
      outputSheet = false;
      assetPath.basePath = humanoid->getHairFromIdentity();
      assetPath.subPath = String("normal");
      assetPath.directives += identity.hairDirectives;
    } else if (first.equals("facialhair")) {
      outputSheet = false;
      assetPath.basePath = humanoid->getFacialHairFromIdentity();
      assetPath.subPath = String("normal");
      assetPath.directives += identity.facialHairDirectives;
    } else if (first.equals("facialmask")) {
      outputSheet = false;
      assetPath.basePath = humanoid->getFacialMaskFromIdentity();
      assetPath.subPath = String("normal");
      assetPath.directives += identity.facialMaskDirectives;
    } else if (first.equals("frontarm")) {
      assetPath.basePath = humanoid->getFrontArmFromIdentity();
      assetPath.directives += identity.bodyDirectives;
    } else if (first.equals("backarm")) {
      assetPath.basePath = humanoid->getBackArmFromIdentity();
      assetPath.directives += identity.bodyDirectives;
    } else if (first.equals("emote")) {
      assetPath.basePath = humanoid->getFacialEmotesFromIdentity();
      assetPath.directives += identity.emoteDirectives;
    } else {
      outputSheet = false;
      outputName = "render";
    }
  }
  if (assetPath == AssetPath()) {
    assetPath = AssetPath::split(path);
    if (!assetPath.basePath.beginsWith("/"))
      assetPath.basePath = "/assetmissing.png" + assetPath.basePath;
  }
  auto assets = Root::singleton().assets();
  ImageConstPtr image;
  if (outputSheet) {
    auto sheet = make_shared<Image>(*assets->image(assetPath.basePath));
    sheet->convert(PixelFormat::RGBA32);
    AssetPath framePath = assetPath;

    StringMap<pair<RectU, ImageConstPtr>> frames;
    if (auto imageFrames = assets->imageFrames(assetPath.basePath))
      for (auto& pair : imageFrames->frames)
        frames[pair.first] = make_pair(pair.second, ImageConstPtr());

    if (frames.empty())
      return "^red;Failed to save image^reset;";

    for (auto& entry : frames) {
      framePath.subPath = entry.first;
      entry.second.second = assets->image(framePath);
    }

    Vec2U frameSize = frames.begin()->second.first.size();
    Vec2U imageSize = frames.begin()->second.second->size().piecewiseMin(Vec2U{256, 256});
    if (imageSize.min() == 0)
      return "^red;Resulting image is empty^reset;";

    for (auto& frame : frames) {
      RectU& box = frame.second.first;
      box.setXMin((box.xMin() / frameSize[0]) * imageSize[0]);
      box.setYMin(((sheet->height() - box.yMin() - box.height()) / frameSize[1]) * imageSize[1]);
      box.setXMax(box.xMin() + imageSize[0]);
      box.setYMax(box.yMin() + imageSize[1]);
    }

    if (frameSize != imageSize) {
      unsigned sheetWidth  = (sheet->width()  / frameSize[0]) * imageSize[0];
      unsigned sheetHeight = (sheet->height() / frameSize[0]) * imageSize[0];
      sheet->reset(sheetWidth, sheetHeight, PixelFormat::RGBA32);
    }

    for (auto& entry : frames)
      sheet->copyInto(entry.second.first.min(), *entry.second.second);

    image = std::move(sheet);
  } else {
    image = assets->image(assetPath);
  }
  if (image->size().min() == 0)
    return "^red;Resulting image is empty^reset;";
  auto outputDirectory = Root::singleton().toStoragePath("output");
  auto outputPath = File::relativeTo(outputDirectory, strf("{}.png", outputName));
  if (!File::isDirectory(outputDirectory))
    File::makeDirectory(outputDirectory);

  auto buffer = make_shared<Buffer>();
  image->writePng(buffer);
  auto file = File::open(outputPath, IOMode::Write | IOMode::Truncate);
  file->writeFull(buffer->ptr(), buffer->size());
  file->close();
  auto fullPath = File::fullPath(outputPath);
  GuiContext::singleton().setClipboardImage(*image, &buffer->data(), &fullPath);
  return strf("Saved '{}.png' ({}x{}) and copied to clipboard", outputName, image->width(), image->height());
}

String ClientCommandProcessor::worldgenShareSync() {
  // Observation only — never activates rendererShareSupported / product share.
  return strf(
      "worldgenShareSync: share_sync={}; rendererShareSupported={}; "
      "admission='{}'; donor='{}'; dual='{}'",
      GlShareDonorRegistry::shareSyncClaimState(),
      WorldGenerationComputeGlDevice::rendererShareSupported() ? 1 : 0,
      WorldGenerationComputeRuntime::rendererShareAdmissionStatus(),
      GlShareDonorRegistry::status(),
      WorldGenerationComputeGlDevice::dualContextPrepStatus());
}

}
