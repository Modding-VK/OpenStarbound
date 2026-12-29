#include "StarCloudStorageConfig.hpp"
#include "StarException.hpp"
#include "StarFile.hpp"
#include "StarLogging.hpp"

namespace Star {

String CloudStorageConfig::sidecarFileName() {
  return "opensb-cloud-storage.json";
}

Maybe<CloudStorageConfig> CloudStorageConfig::tryLoad(String const& searchDirectory) {
  String file = File::relativeTo(searchDirectory, sidecarFileName());
  if (!File::isFile(file))
    return {};

  try {
    Json json = Json::parseJson(File::readFileString(file));
    CloudStorageConfig config;
    config.enabled = json.getBool("enabled", false);
    config.path = json.getString("path", "");
    String providerId = json.getString("provider", "");
    if (auto parsed = cloudOAuthProviderFromId(providerId))
      config.provider = *parsed;
    else
      config.provider = CloudOAuthProvider::None;
    config.accountLabel = json.getString("accountLabel", "");
    config.remoteFolderId = json.getString("remoteFolderId", "");
    config.remoteFolderUrl = json.getString("remoteFolderUrl", "");
    config.remoteFolderName = json.getString("remoteFolderName", "");
    config.remoteFolderLinkedPath = json.getString("remoteFolderLinkedPath", "");
    return config;
  } catch (std::exception const& e) {
    Logger::warn("OpenStarbound Sync Cloud: failed to read {}: {}", file, outputException(e, false));
    return {};
  }
}

void CloudStorageConfig::clearRemoteFolderLink() {
  remoteFolderId = "";
  remoteFolderUrl = "";
  remoteFolderName = "";
  remoteFolderLinkedPath = "";
}

bool CloudStorageConfig::save(String const& searchDirectory, CloudStorageConfig const& config) {
  JsonObject obj{
    {"enabled", config.enabled},
    {"path", config.path},
    {"provider", cloudOAuthProviderId(config.provider)},
    {"accountLabel", config.accountLabel},
    {"remoteFolderId", config.remoteFolderId},
    {"remoteFolderUrl", config.remoteFolderUrl},
    {"remoteFolderName", config.remoteFolderName},
    {"remoteFolderLinkedPath", config.remoteFolderLinkedPath},
    {"note", "Extra 8 Sync Cloud — relaunch required after changing path; provider is mutex (Drive|OneDrive); remoteFolder* are non-secret API link fields (H0); clear remoteFolder* when path changes (P0-6′)"}
  };
  String file = File::relativeTo(searchDirectory, sidecarFileName());
  try {
    File::overwriteFileWithRename(Json(obj).printJson(2), file);
  } catch (IOException const& e) {
    Logger::error("OpenStarbound Sync Cloud: could not write {}: {}", file, outputException(e, false));
    return false;
  }
  Logger::info("OpenStarbound Sync Cloud: wrote {}", file);
  return true;
}

bool CloudStorageConfig::detectExistingSave(String const& storagePath) {
  if (storagePath.empty() || !File::isDirectory(storagePath))
    return false;
  String playerDir = File::relativeTo(storagePath, "player");
  String universeDir = File::relativeTo(storagePath, "universe");
  if (File::isDirectory(playerDir)) {
    for (auto const& entry : File::dirList(playerDir)) {
      if (!entry.second && entry.first.endsWith(".player"))
        return true;
    }
  }
  if (File::isFile(File::relativeTo(universeDir, "universe.dat")))
    return true;
  return false;
}

Maybe<String> CloudStorageConfig::probeWritableDirectory(String const& storagePath) {
  if (storagePath.empty())
    return String("Sync Cloud ON needs a folder path");
  if (!File::isDirectory(storagePath))
    return String("Folder missing or not a directory");
  try {
    String probe = File::relativeTo(storagePath, ".opensb-sync-cloud-write-test");
    File::writeFile(String("ok"), probe);
    File::remove(probe);
    return {};
  } catch (std::exception const& e) {
    Logger::warn("OpenStarbound Sync Cloud: writability probe failed for {}: {}",
        storagePath, outputException(e, false));
    return String("Folder not writable");
  }
}

}
