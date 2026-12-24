#pragma once

#include <functional>

#include "StarShellParser.hpp"
#include "StarLuaComponents.hpp"
#include "StarLuaRoot.hpp"
#include "StarUniverseClient.hpp"
#include "StarQuestManager.hpp"
#include "StarCinematic.hpp"
#include "StarMainInterfaceTypes.hpp"

namespace Star {

class ClientCommandProcessor {
public:
  ClientCommandProcessor(UniverseClientPtr universeClient, CinematicPtr cinematicOverlay,
      MainInterfacePaneManager* paneManager, StringMap<StringList> macroCommands);
  ~ClientCommandProcessor();

  StringList handleCommand(String const& commandLine, bool userInput = false);
  StringList updatePromises();

  bool debugDisplayEnabled() const;
  bool debugHudEnabled() const;
  bool threadPanelEnabled() const;
  unsigned threadPanelPage() const;
  bool sectorHeatMapEnabled() const;
  void setHudVisible(bool visible);
  bool fixedCameraEnabled() const;

  // Extra 3: command names the local player may autocomplete (privilege-filtered).
  StringList allowedAutocompleteCommands() const;
  // matchedOut / selectedOut optional for E3-R1 chat preview; reverse = Shift+Tab (E3-R2).
  Maybe<String> autocompleteCommand(String const& chatText, size_t& cycleIndex,
      StringList* matchedOut = nullptr, size_t* selectedOut = nullptr, bool reverse = false) const;

  // Extra 4 — wire MainInterface agent UI handlers for /ui chat + MCP bridge.
  void setAgentUiHandlers(
      function<Json(Maybe<String>, Maybe<String>)> listHandler,
      function<Json(String const&, Maybe<String>, Json const&)> invokeHandler);
  Json agentUiList(Maybe<String> context = {}, Maybe<String> filter = {}) const;
  Json agentUiInvoke(String const& id, Maybe<String> action = {}, Json const& args = JsonObject{}) const;

private:
  void updatePerformanceOverlay();
  bool adminCommandAllowed() const;
  String previewQuestPane(StringList const& arguments, function<PanePtr(QuestPtr)> createPane);

  String reload();
  String hotReload();
  String whoami();
  String gravity();
  String debug(String const& argumentsString);
  String boxes();
  String sectors();
  String gamepad();
  String gamepadsmart();
  String gamepadaim(String const& argumentsString);
  String ui(String const& argumentsString);
  String input(String const& argumentsString);
  String fullbright();
  String asyncLighting();
  String setGravity(String const& argumentsString);
  String resetGravity();
  String noclip(String const& argumentsString);
  String fixedCamera();
  String monochromeLighting();
  String radioMessage(String const& argumentsString);
  String clearRadioMessages();
  String clearCinematics();
  String startQuest(String const& argumentsString);
  String completeQuest(String const& argumentsString);
  String failQuest(String const& argumentsString);
  String previewNewQuest(String const& argumentsString);
  String previewQuestComplete(String const& argumentsString);
  String previewQuestFailed(String const& argumentsString);
  String clearScannedObjects();
  String playTime();
  String deathCount();
  String cinema(String const& argumentsString);
  String suicide();
  String naked();
  String resetAchievements();
  String statistic(String const& argumentsString);
  String giveEssentialItem(String const& argumentsString);
  String makeTechAvailable(String const& argumentsString);
  String enableTech(String const& argumentsString);
  String upgradeShip(String const& argumentsString);
  String swap(String const& argumentsString);
  String respawnInWorld(String const& argumentsString);
  String render(String const& imagePath);
  // Read-only GL share handoff status (no activation; agent/log inject without mouse).
  String worldgenShareSync();

  UniverseClientPtr m_universeClient;
  CinematicPtr m_cinematicOverlay;
  MainInterfacePaneManager* m_paneManager;
  CaseInsensitiveStringMap<function<String(String const&)>> m_builtinCommands;
  StringMap<StringList> m_macroCommands;
  HashMap<Uuid,RpcPromise<Json>> m_commandPromises;
  ShellParser m_parser;
  bool m_debugDisplayEnabled = false;
  bool m_debugHudEnabled = true;
  bool m_hudVisible = true;
  bool m_debugPerformanceDetailed = false;
  bool m_debugThreadsEnabled = false;
  unsigned m_threadPanelPage = 0;
  bool m_sectorHeatMapEnabled = false;
  bool m_fixedCameraEnabled = false;
  function<Json(Maybe<String>, Maybe<String>)> m_agentUiList;
  function<Json(String const&, Maybe<String>, Json const&)> m_agentUiInvoke;
};

}
