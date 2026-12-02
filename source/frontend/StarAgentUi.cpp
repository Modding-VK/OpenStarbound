#include "StarAgentUi.hpp"
#include "StarFile.hpp"
#include "StarLogging.hpp"

namespace Star {
namespace AgentUi {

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

} // namespace AgentUi
}
