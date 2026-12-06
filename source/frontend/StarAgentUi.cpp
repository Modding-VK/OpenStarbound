#include "StarAgentUi.hpp"
#include "StarConfiguration.hpp"
#include "StarFile.hpp"
#include "StarLogging.hpp"
#include "StarRoot.hpp"
#include "StarTime.hpp"

namespace Star {
namespace AgentUi {

namespace {

bool g_eventLogEnabled = false; // default OFF
String g_eventLogBridge;
void (*g_nativeHookRegistrar)(bool) = nullptr;

bool g_inputEventLogEnabled = false; // OT-382 default OFF
String g_inputEventLogBridge;
InputOsdMode g_inputOsdMode = InputOsdMode::Off;

String eventsPath() {
  if (g_eventLogBridge.empty())
    return {};
  return File::relativeTo(g_eventLogBridge, EventsFileName);
}

String inputEventsPath() {
  if (g_inputEventLogBridge.empty())
    return {};
  return File::relativeTo(g_inputEventLogBridge, InputEventsFileName);
}

} // namespace

String paneId(String const& context, String const& paneName) {
  return strf("{}.pane.{}", context, paneName);
}

String widgetId(String const& context, String const& paneName, String const& widgetPath) {
  if (widgetPath.empty())
    return paneId(context, paneName);
  return strf("{}.pane.{}.widget.{}", context, paneName, widgetPath);
}

bool idMatchesFilter(String const& id, Maybe<String> const& filter) {
  if (!filter || filter->empty())
    return true;
  return id.toLower().contains(filter->toLower());
}

void appendWidgetTypeCatalog(JsonArray& items, Maybe<String> const& filter) {
  // H4 §5 / §6 — stable type ids for discovery (list leaf types AgentUi recognizes).
  static StringList const kTypes = {
      "ButtonWidget",
      "LabelWidget",
      "TextBoxWidget",
      "ListWidget",
      "SliderBarWidget",
      "ScrollArea",
      "ImageWidget",
      "ImageStretchWidget",
      "CanvasWidget",
      "Pane",
      "LargeCharPlateWidget",
      "ItemSlotWidget",
      "ItemGridWidget",
      "TabSetWidget",
      "StackWidget",
      "ProgressWidget",
      "PortraitWidget",
      "FuelWidget",
      "FlowLayout",
      "VerticalLayout",
      "Layout",
  };
  static StringList const kDetails = {
      "click/activate · checkable setChecked",
      "label text",
      "setText/focus",
      "setSelected index",
      "setVal",
      "container",
      "image",
      "image stretch",
      "canvas",
      "pane root",
      "char plate · ButtonWidget activate",
      "G1 firePrimary/Right/Middle · shift",
      "G1 fire*At(index) · shift",
      "tabs",
      "stack pages",
      "progress bar",
      "portrait",
      "fuel gauge",
      "flow layout",
      "vertical layout",
      "layout base",
  };
  for (size_t i = 0; i < kTypes.size(); ++i) {
    String id = strf("widget.type.{}", kTypes[i]);
    if (!idMatchesFilter(id, filter))
      continue;
    items.append(JsonObject{{"id", id}, {"type", "widgetType"}, {"detail", kDetails[i]}});
  }
}

Maybe<ParsedId> parseId(String const& id) {
  String t = id.trim();
  if (t.empty())
    return {};

  if (t.beginsWith("action.")) {
    ParsedId p;
    p.context = "action";
    p.kind = "action";
    p.name = t.substr(String("action.").size());
    return p;
  }

  auto parts = t.split(".");
  if (parts.size() < 2)
    return {};

  ParsedId p;
  p.context = parts.get(0);
  p.kind = parts.get(1);

  if (p.kind == "state" || p.kind == "transient" || p.kind == "child" || p.kind == "type") {
    if (parts.size() < 3)
      return {};
    // Support options.child.Name.widget.path and world.transient.Name.widget.path
    // (and ScriptPane.entityId forms: world.transient.ScriptPane.123.widget.x)
    Maybe<size_t> widgetIdx;
    for (size_t i = 2; i < parts.size(); ++i) {
      if (parts.get(i) == "widget") {
        widgetIdx = i;
        break;
      }
    }
    if (widgetIdx && *widgetIdx + 1 < parts.size()) {
      StringList nameParts;
      for (size_t i = 2; i < *widgetIdx; ++i)
        nameParts.append(parts.get(i));
      p.name = nameParts.join(".");
      p.widgetPath = parts.slice(*widgetIdx + 1).join(".");
    } else {
      p.name = parts.slice(2).join(".");
    }
    return p;
  }

  if (p.kind == "pane") {
    if (parts.size() < 3)
      return {};
    if (parts.size() >= 4 && parts.get(3) == "widget") {
      p.name = parts.get(2);
      p.widgetPath = parts.slice(4).join(".");
    } else {
      p.name = parts.get(2);
    }
    return p;
  }

  return {};
}

String bridgeDirectory(String const& storageDirectory) {
  return File::relativeTo(storageDirectory, BridgeDirName);
}

Maybe<Json> takeRequest(String const& bridgeDir) {
  // F8: drain oldest inbox/*.json first (stable multi-request queue).
  String inbox = File::relativeTo(bridgeDir, InboxDirName);
  if (File::isDirectory(inbox)) {
    List<String> files;
    for (auto const& entry : File::dirList(inbox)) {
      if (!entry.second && entry.first.endsWith(".json"))
        files.append(entry.first);
    }
    files.sort();
    for (auto const& name : files) {
      String path = File::relativeTo(inbox, name);
      try {
        Json request = Json::parseJson(File::readFileString(path));
        File::remove(path);
        return request;
      } catch (std::exception const& e) {
        Logger::warn("AgentUi: failed to read inbox {}: {}", path, e.what());
        try {
          File::remove(path);
        } catch (...) {
        }
      }
    }
  }

  String path = File::relativeTo(bridgeDir, RequestFileName);
  if (!File::isFile(path))
    return {};
  try {
    Json request = Json::parseJson(File::readFileString(path));
    File::remove(path);
    return request;
  } catch (std::exception const& e) {
    Logger::warn("AgentUi: failed to read request {}: {}", path, e.what());
    try {
      File::remove(path);
    } catch (...) {
    }
    return {};
  }
}

void writeResponse(String const& bridgeDir, Json const& response) {
  try {
    if (!File::isDirectory(bridgeDir))
      File::makeDirectoryRecursive(bridgeDir);
    String path = File::relativeTo(bridgeDir, ResponseFileName);
    File::writeFile(response.printJson(2, true), path);

    // F8: also write outbox/<id>.json when id is a non-empty string
    String idStr;
    if (response.contains("id") && response.get("id").isType(Json::Type::String))
      idStr = response.getString("id");
    if (!idStr.empty()) {
      String outbox = File::relativeTo(bridgeDir, OutboxDirName);
      if (!File::isDirectory(outbox))
        File::makeDirectoryRecursive(outbox);
      // Sanitize path segment
      String safe;
      for (char c : idStr.utf8()) {
        char buf[2] = {(c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-'
                || c == '_' || c == '.'
            ? c
            : '_',
            0};
        safe.append(buf);
      }
      if (!safe.empty())
        File::writeFile(response.printJson(2, true), File::relativeTo(outbox, safe + ".json"));
    }
  } catch (std::exception const& e) {
    Logger::warn("AgentUi: failed to write response: {}", e.what());
  }
}

Json okResult(Json id, Json result) {
  return JsonObject{{"id", id}, {"ok", true}, {"result", std::move(result)}};
}

Json errorResult(Json id, String const& error, Maybe<String> hint) {
  JsonObject obj{{"id", id}, {"ok", false}, {"error", error}};
  if (hint)
    obj["hint"] = *hint;
  return obj;
}

Json handleRequest(Json const& request, function<Json(String const& method, Json const& params)> const& hostHandle) {
  Json id = request.get("id", Json());
  String method = request.getString("method", "");
  Json params = request.get("params", JsonObject{});
  if (method.empty())
    return errorResult(id, "missing_method");
  try {
    Json body = hostHandle(method, params);
    if (body.type() == Json::Type::Object && body.contains("ok")) {
      JsonObject out = body.toObject();
      out["id"] = id;
      return out;
    }
    return okResult(id, body);
  } catch (std::exception const& e) {
    return errorResult(id, "host_exception", String(e.what()));
  }
}

bool eventLogEnabled() {
  return g_eventLogEnabled;
}

void setEventLogNativeHookRegistrar(void (*registrar)(bool enabled)) {
  g_nativeHookRegistrar = registrar;
  if (g_nativeHookRegistrar)
    g_nativeHookRegistrar(g_eventLogEnabled);
}

void setEventLogEnabled(bool enabled) {
  g_eventLogEnabled = enabled;
  if (g_nativeHookRegistrar)
    g_nativeHookRegistrar(enabled);
}

void bindEventLogBridge(String const& bridgeDir) {
  g_eventLogBridge = bridgeDir;
}

String eventLogPath() {
  return eventsPath();
}

void clearEventLog() {
  String path = eventsPath();
  if (path.empty())
    return;
  try {
    if (File::isFile(path))
      File::remove(path);
  } catch (std::exception const& e) {
    Logger::warn("AgentUi: failed to clear event log: {}", e.what());
  }
}

void logUiEvent(String const& kind, String const& id, Json const& fields) {
  if (!g_eventLogEnabled || kind.empty() || id.empty())
    return;
  String path = eventsPath();
  if (path.empty())
    return;
  try {
    if (!File::isDirectory(g_eventLogBridge))
      File::makeDirectoryRecursive(g_eventLogBridge);
    JsonObject row{{"t", Time::millisecondsSinceEpoch()}, {"kind", kind}, {"id", id}};
    if (fields.type() == Json::Type::Object) {
      for (auto const& p : fields.toObject())
        row[p.first] = p.second;
    }
    String line = Json(row).printJson(0, true) + "\n";
    auto file = File::open(path, IOMode::Write | IOMode::Append);
    file->writeFull(line.utf8Ptr(), line.utf8Size());
    file->close();
  } catch (std::exception const& e) {
    Logger::warn("AgentUi: failed to append event log: {}", e.what());
  }
}

Json handleEventsRequest(Json const& params) {
  String action = params.getString("action", params.getString("op", "status"));
  if (action.equalsIgnoreCase("enable") || action.equalsIgnoreCase("on")) {
    setEventLogEnabled(true);
    return JsonObject{{"ok", true},
        {"result", JsonObject{{"enabled", true}, {"path", eventLogPath()}, {"default", false}}}};
  }
  if (action.equalsIgnoreCase("disable") || action.equalsIgnoreCase("off")) {
    setEventLogEnabled(false);
    return JsonObject{{"ok", true}, {"result", JsonObject{{"enabled", false}, {"path", eventLogPath()}}}};
  }
  if (action.equalsIgnoreCase("clear")) {
    clearEventLog();
    return JsonObject{{"ok", true},
        {"result", JsonObject{{"enabled", g_eventLogEnabled}, {"cleared", true}, {"path", eventLogPath()}}}};
  }
  if (action.equalsIgnoreCase("tail") || action.equalsIgnoreCase("read")) {
    size_t limit = (size_t)params.getUInt("limit", 50);
    if (limit == 0)
      limit = 50;
    if (limit > 500)
      limit = 500;
    JsonArray events;
    String path = eventsPath();
    if (!path.empty() && File::isFile(path)) {
      try {
        String raw = File::readFileString(path);
        auto lines = raw.split("\n");
        List<String> nonempty;
        for (auto const& line : lines) {
          if (!line.trim().empty())
            nonempty.append(line);
        }
        size_t start = nonempty.size() > limit ? nonempty.size() - limit : 0;
        for (size_t i = start; i < nonempty.size(); ++i) {
          try {
            events.append(Json::parseJson(nonempty[i]));
          } catch (...) {
          }
        }
      } catch (std::exception const& e) {
        return errorResult(Json(), "events_read_failed", String(e.what()));
      }
    }
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"enabled", g_eventLogEnabled}, {"path", eventLogPath()}, {"events", std::move(events)}}}};
  }
  // status (default)
  size_t count = 0;
  String path = eventsPath();
  if (!path.empty() && File::isFile(path)) {
    try {
      String raw = File::readFileString(path);
      for (auto const& line : raw.split("\n")) {
        if (!line.trim().empty())
          ++count;
      }
    } catch (...) {
    }
  }
  return JsonObject{{"ok", true},
      {"result",
          JsonObject{{"enabled", g_eventLogEnabled}, {"path", eventLogPath()}, {"count", count}, {"default", false}}}};
}

bool inputEventLogEnabled() {
  return g_inputEventLogEnabled;
}

void setInputEventLogEnabled(bool enabled) {
  g_inputEventLogEnabled = enabled;
}

void bindInputEventLogBridge(String const& bridgeDir) {
  g_inputEventLogBridge = bridgeDir;
}

String inputEventLogPath() {
  return inputEventsPath();
}

void clearInputEventLog() {
  String path = inputEventsPath();
  if (path.empty())
    return;
  try {
    if (File::isFile(path))
      File::remove(path);
  } catch (std::exception const& e) {
    Logger::warn("AgentUi: failed to clear input event log: {}", e.what());
  }
}

void logInputEvent(String const& kind, Json const& fields) {
  if (!g_inputEventLogEnabled || kind.empty())
    return;
  String path = inputEventsPath();
  if (path.empty())
    return;
  try {
    if (!File::isDirectory(g_inputEventLogBridge))
      File::makeDirectoryRecursive(g_inputEventLogBridge);
    JsonObject row{{"t", Time::millisecondsSinceEpoch()}, {"kind", kind}};
    if (fields.type() == Json::Type::Object) {
      for (auto const& p : fields.toObject())
        row[p.first] = p.second;
    }
    String line = Json(row).printJson(0, true) + "\n";
    auto file = File::open(path, IOMode::Write | IOMode::Append);
    file->writeFull(line.utf8Ptr(), line.utf8Size());
    file->close();
  } catch (std::exception const& e) {
    Logger::warn("AgentUi: failed to append input event log: {}", e.what());
  }
}

Json handleInputEventsRequest(Json const& params) {
  String action = params.getString("action", params.getString("op", "status"));
  if (action.equalsIgnoreCase("enable") || action.equalsIgnoreCase("on")) {
    setInputEventLogEnabled(true);
    return JsonObject{{"ok", true},
        {"result", JsonObject{{"enabled", true}, {"path", inputEventLogPath()}, {"default", false}}}};
  }
  if (action.equalsIgnoreCase("disable") || action.equalsIgnoreCase("off")) {
    setInputEventLogEnabled(false);
    return JsonObject{{"ok", true}, {"result", JsonObject{{"enabled", false}, {"path", inputEventLogPath()}}}};
  }
  if (action.equalsIgnoreCase("clear")) {
    clearInputEventLog();
    return JsonObject{{"ok", true},
        {"result", JsonObject{{"enabled", g_inputEventLogEnabled}, {"cleared", true}, {"path", inputEventLogPath()}}}};
  }
  if (action.equalsIgnoreCase("tail") || action.equalsIgnoreCase("read")) {
    size_t limit = (size_t)params.getUInt("limit", 50);
    if (limit == 0)
      limit = 50;
    if (limit > 500)
      limit = 500;
    JsonArray events;
    String path = inputEventsPath();
    if (!path.empty() && File::isFile(path)) {
      try {
        String raw = File::readFileString(path);
        auto lines = raw.split("\n");
        List<String> nonempty;
        for (auto const& line : lines) {
          if (!line.trim().empty())
            nonempty.append(line);
        }
        size_t start = nonempty.size() > limit ? nonempty.size() - limit : 0;
        for (size_t i = start; i < nonempty.size(); ++i) {
          try {
            events.append(Json::parseJson(nonempty[i]));
          } catch (...) {
          }
        }
      } catch (std::exception const& e) {
        return errorResult(Json(), "input_events_read_failed", String(e.what()));
      }
    }
    return JsonObject{{"ok", true},
        {"result",
            JsonObject{{"enabled", g_inputEventLogEnabled}, {"path", inputEventLogPath()}, {"events", std::move(events)}}}};
  }
  size_t count = 0;
  String path = inputEventsPath();
  if (!path.empty() && File::isFile(path)) {
    try {
      String raw = File::readFileString(path);
      for (auto const& line : raw.split("\n")) {
        if (!line.trim().empty())
          ++count;
      }
    } catch (...) {
    }
  }
  return JsonObject{{"ok", true},
      {"result",
          JsonObject{{"enabled", g_inputEventLogEnabled}, {"path", inputEventLogPath()}, {"count", count},
              {"default", false}, {"osd", String(inputOsdModeLabel(g_inputOsdMode))}}}};
}

char const* inputOsdModeLabel(InputOsdMode mode) {
  switch (mode) {
    case InputOsdMode::Off:
      return "off";
    case InputOsdMode::Compact:
      return "compact";
    case InputOsdMode::Debug:
      return "debug";
  }
  return "off";
}

InputOsdMode parseInputOsdMode(String const& s) {
  String v = s.toLower();
  if (v == "compact" || v == "on" || v == "1" || v == "true")
    return InputOsdMode::Compact;
  if (v == "debug" || v == "full" || v == "2")
    return InputOsdMode::Debug;
  return InputOsdMode::Off;
}

InputOsdMode inputOsdMode() {
  return g_inputOsdMode;
}

void setInputOsdMode(InputOsdMode mode) {
  g_inputOsdMode = mode;
  if (auto root = Root::singletonPtr()) {
    if (auto configuration = root->configuration())
      configuration->set("agentInputOsd", String(inputOsdModeLabel(mode)));
  }
}

} // namespace AgentUi
}
