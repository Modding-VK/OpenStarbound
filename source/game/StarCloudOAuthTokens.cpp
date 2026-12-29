#include "StarCloudOAuthTokens.hpp"

#include "StarException.hpp"
#include "StarFile.hpp"
#include "StarJson.hpp"
#include "StarLogging.hpp"

namespace Star {

namespace {
  String slotKey(CloudOAuthProvider provider) {
    switch (provider) {
      case CloudOAuthProvider::GoogleDrive:
        return "googleDrive";
      case CloudOAuthProvider::OneDrive:
        return "oneDrive";
      case CloudOAuthProvider::None:
        return "";
    }
    return "";
  }

  JsonObject loadSlotsObject(String const& path) {
    if (!File::isFile(path))
      return JsonObject{};
    try {
      Json json = Json::parseJson(File::readFileString(path));
      if (json.isType(Json::Type::Object))
        return json.toObject();
    } catch (std::exception const& e) {
      // Never include file contents — path + exception only.
      Logger::warn("OpenStarbound Sync Cloud OAuth: failed to read token slots at {}: {}",
          path, outputException(e, false));
    }
    return JsonObject{};
  }

  void writeSlotsObject(String const& path, JsonObject const& obj) {
    try {
      File::overwriteFileWithRename(Json(obj).printJson(2), path);
    } catch (IOException const& e) {
      Logger::error("OpenStarbound Sync Cloud OAuth: could not update token slots file {}: {}", path, outputException(e, false));
      return;
    }
    Logger::info("OpenStarbound Sync Cloud OAuth: updated token slots file {}", path);
  }
}

String cloudOAuthProviderId(CloudOAuthProvider provider) {
  return slotKey(provider);
}

Maybe<CloudOAuthProvider> cloudOAuthProviderFromId(String const& id) {
  if (id == "googleDrive")
    return CloudOAuthProvider::GoogleDrive;
  if (id == "oneDrive")
    return CloudOAuthProvider::OneDrive;
  if (id.empty() || id == "none")
    return CloudOAuthProvider::None;
  return {};
}

String cloudOAuthProviderLabel(CloudOAuthProvider provider) {
  switch (provider) {
    case CloudOAuthProvider::GoogleDrive:
      return "Google Drive";
    case CloudOAuthProvider::OneDrive:
      return "OneDrive";
    case CloudOAuthProvider::None:
      return "";
  }
  return "";
}

String CloudOAuthTokens::slotsFileName() {
  // Distinct from opensb-cloud-storage.json (sidecar) and from storageDirectory.
  return "opensb-oauth-slots.json";
}

String CloudOAuthTokens::slotsPath(String const& searchDirectory) {
  return File::relativeTo(searchDirectory, slotsFileName());
}

bool CloudOAuthTokens::hasRefresh(String const& searchDirectory, CloudOAuthProvider provider) {
  return (bool)tryGetRefresh(searchDirectory, provider);
}

Maybe<String> CloudOAuthTokens::tryGetRefresh(String const& searchDirectory, CloudOAuthProvider provider) {
  String key = slotKey(provider);
  if (key.empty())
    return {};
  JsonObject obj = loadSlotsObject(slotsPath(searchDirectory));
  auto it = obj.find(key);
  if (it == obj.end() || !it->second.isType(Json::Type::String))
    return {};
  String refresh = it->second.toString();
  if (refresh.empty())
    return {};
  return refresh;
}

void CloudOAuthTokens::setRefresh(String const& searchDirectory, CloudOAuthProvider provider, String const& refresh) {
  String key = slotKey(provider);
  if (key.empty())
    return;
  String path = slotsPath(searchDirectory);
  JsonObject obj = loadSlotsObject(path);
  if (refresh.empty())
    obj.erase(key);
  else
    obj[key] = refresh;
  writeSlotsObject(path, obj);
}

void CloudOAuthTokens::clearSlot(String const& searchDirectory, CloudOAuthProvider provider) {
  setRefresh(searchDirectory, provider, "");
}

void CloudOAuthTokens::clearActive(String const& searchDirectory, CloudOAuthProvider active) {
  if (active == CloudOAuthProvider::None)
    return;
  clearSlot(searchDirectory, active);
}

void CloudOAuthTokens::clearAll(String const& searchDirectory) {
  String path = slotsPath(searchDirectory);
  if (File::isFile(path)) {
    try {
      File::remove(path);
      Logger::info("OpenStarbound Sync Cloud OAuth: removed token slots file {}", path);
    } catch (std::exception const& e) {
      Logger::warn("OpenStarbound Sync Cloud OAuth: failed to remove {}: {}",
          path, outputException(e, false));
      writeSlotsObject(path, JsonObject{});
    }
  }
}

}
