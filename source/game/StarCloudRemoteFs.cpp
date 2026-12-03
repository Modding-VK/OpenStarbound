#include "StarCloudRemoteFs.hpp"

#include "StarByteArray.hpp"
#include "StarCloudGraphApi.hpp"
#include "StarCloudOAuthFlow.hpp"
#include "StarFile.hpp"
#include "StarLogging.hpp"

namespace Star {

namespace {
  bool& apiGate() {
    static bool enabled = true;
    return enabled;
  }
}

bool CloudRemoteFs::apiEnabled() {
  return apiGate();
}

void CloudRemoteFs::setApiEnabled(bool enabled) {
  apiGate() = enabled;
  if (!enabled)
    Logger::info("OpenStarbound Sync Cloud RemoteFs: API disabled (Sync OFF / park)");
}

void CloudRemoteFs::park(CloudOAuthProvider provider) {
  if (provider == CloudOAuthProvider::None)
    return;
  Logger::info("OpenStarbound Sync Cloud RemoteFs: parked {}",
      cloudOAuthProviderId(provider));
}

void CloudRemoteFs::parkAll() {
  setApiEnabled(false);
  park(CloudOAuthProvider::GoogleDrive);
  park(CloudOAuthProvider::OneDrive);
}

Maybe<String> CloudRemoteFs::ensureLinkedFolder(String const& searchDirectory,
    CloudOAuthProvider provider, String const& folderName, CloudRemoteFolderMeta& outMeta) {
  outMeta = {};
  if (!apiEnabled())
    return String("Sync Cloud API stopped");
  if (provider == CloudOAuthProvider::None)
    return String("No active cloud vendor");

  String access;
  Maybe<String> accessErr = CloudOAuthFlow::accessToken(searchDirectory, provider, access);
  if (accessErr)
    return accessErr;

  Maybe<String> err;
  if (provider == CloudOAuthProvider::GoogleDrive)
    err = CloudDriveApi::ensureFolder(access, folderName, outMeta);
  else if (provider == CloudOAuthProvider::OneDrive)
    err = CloudGraphApi::ensureFolder(access, folderName, outMeta);
  else
    return String("Unsupported cloud vendor");

  // Never leave access string in logs; clear local copy.
  access = "";
  return err;
}

Maybe<String> CloudRemoteFs::writeProbe(String const& searchDirectory, CloudOAuthProvider provider,
      String const& folderId, String const& fileName, String const& contents) {
  if (!apiEnabled())
    return String("Sync Cloud API stopped");
  if (provider == CloudOAuthProvider::None)
    return String("No active cloud vendor");

  String access;
  Maybe<String> accessErr = CloudOAuthFlow::accessToken(searchDirectory, provider, access);
  if (accessErr)
    return accessErr;

  Maybe<String> err;
  if (provider == CloudOAuthProvider::GoogleDrive)
    err = CloudDriveApi::uploadProbe(access, folderId, fileName, contents);
  else if (provider == CloudOAuthProvider::OneDrive)
    err = CloudGraphApi::uploadProbe(access, folderId, fileName, contents);
  else
    err = String("Unsupported cloud vendor");

  access = "";
  return err;
}

namespace {

Maybe<String> downloadMarkersWithAccess(CloudOAuthProvider provider, String const& access,
    String const& remoteFolderId, String const& tempDir) {
  List<CloudRemoteChild> rootChildren;
  Maybe<String> listErr;
  if (provider == CloudOAuthProvider::GoogleDrive)
    listErr = CloudDriveApi::listChildren(access, remoteFolderId, rootChildren);
  else
    listErr = CloudGraphApi::listChildren(access, remoteFolderId, rootChildren);
  if (listErr)
    return listErr;

  String playerFolderId;
  String universeFolderId;
  for (auto const& c : rootChildren) {
    if (c.isFolder && c.name == "player")
      playerFolderId = c.id;
    else if (c.isFolder && c.name == "universe")
      universeFolderId = c.id;
  }

  File::makeDirectoryRecursive(File::relativeTo(tempDir, "player"));
  File::makeDirectoryRecursive(File::relativeTo(tempDir, "universe"));

  bool anyMarker = false;

  if (!playerFolderId.empty()) {
    List<CloudRemoteChild> playerChildren;
    if (provider == CloudOAuthProvider::GoogleDrive)
      listErr = CloudDriveApi::listChildren(access, playerFolderId, playerChildren);
    else
      listErr = CloudGraphApi::listChildren(access, playerFolderId, playerChildren);
    if (listErr)
      return listErr;
    for (auto const& c : playerChildren) {
      if (c.isFolder || !c.name.endsWith(".player"))
        continue;
      String body;
      if (provider == CloudOAuthProvider::GoogleDrive)
        listErr = CloudDriveApi::downloadFile(access, c.id, body);
      else
        listErr = CloudGraphApi::downloadFile(access, c.id, body);
      if (listErr)
        return listErr;
      if (body.empty())
        return String("Cloud save integrity: empty player file");
      File::writeFile(body, File::relativeTo(File::relativeTo(tempDir, "player"), c.name));
      anyMarker = true;
    }
  }

  if (!universeFolderId.empty()) {
    List<CloudRemoteChild> universeChildren;
    if (provider == CloudOAuthProvider::GoogleDrive)
      listErr = CloudDriveApi::listChildren(access, universeFolderId, universeChildren);
    else
      listErr = CloudGraphApi::listChildren(access, universeFolderId, universeChildren);
    if (listErr)
      return listErr;
    for (auto const& c : universeChildren) {
      if (c.isFolder || c.name != "universe.dat")
        continue;
      String body;
      if (provider == CloudOAuthProvider::GoogleDrive)
        listErr = CloudDriveApi::downloadFile(access, c.id, body);
      else
        listErr = CloudGraphApi::downloadFile(access, c.id, body);
      if (listErr)
        return listErr;
      if (body.empty())
        return String("Cloud save integrity: empty universe.dat");
      File::writeFile(body, File::relativeTo(File::relativeTo(tempDir, "universe"), "universe.dat"));
      anyMarker = true;
    }
  }

  // Empty remote markers is a valid integrity pass (new/empty cloud) — caller compares.
  if (!anyMarker)
    Logger::info("OpenStarbound Sync Cloud SCI: remote has no player/universe markers");
  return {};
}

Maybe<String> uploadMarkersWithAccess(CloudOAuthProvider provider, String const& access,
    String const& remoteFolderId, String const& localStoragePath) {
  String playerDir = File::relativeTo(localStoragePath, "player");
  String universeDir = File::relativeTo(localStoragePath, "universe");

  String remotePlayerId;
  String remoteUniverseId;
  Maybe<String> err;
  if (provider == CloudOAuthProvider::GoogleDrive) {
    err = CloudDriveApi::ensureChildFolder(access, remoteFolderId, "player", remotePlayerId);
    if (err)
      return err;
    err = CloudDriveApi::ensureChildFolder(access, remoteFolderId, "universe", remoteUniverseId);
    if (err)
      return err;
  } else {
    err = CloudGraphApi::ensureChildFolder(access, remoteFolderId, "player", remotePlayerId);
    if (err)
      return err;
    err = CloudGraphApi::ensureChildFolder(access, remoteFolderId, "universe", remoteUniverseId);
    if (err)
      return err;
  }

  if (File::isDirectory(playerDir)) {
    for (auto const& entry : File::dirList(playerDir)) {
      if (entry.second || !entry.first.endsWith(".player"))
        continue;
      ByteArray bytes = File::readFile(File::relativeTo(playerDir, entry.first));
      if (provider == CloudOAuthProvider::GoogleDrive)
        err = CloudDriveApi::uploadFile(access, remotePlayerId, entry.first, bytes);
      else
        err = CloudGraphApi::uploadFile(access, remotePlayerId, entry.first, bytes);
      if (err)
        return err;
    }
  }

  String universeDat = File::relativeTo(universeDir, "universe.dat");
  if (File::isFile(universeDat)) {
    ByteArray bytes = File::readFile(universeDat);
    if (provider == CloudOAuthProvider::GoogleDrive)
      err = CloudDriveApi::uploadFile(access, remoteUniverseId, "universe.dat", bytes);
    else
      err = CloudGraphApi::uploadFile(access, remoteUniverseId, "universe.dat", bytes);
    if (err)
      return err;
  }
  return {};
}

}

Maybe<String> CloudRemoteFs::downloadSaveMarkersToTemp(String const& searchDirectory,
    CloudOAuthProvider provider, String const& remoteFolderId, String const& tempDir) {
  if (!apiEnabled())
    return String("Sync Cloud API stopped");
  if (provider == CloudOAuthProvider::None)
    return String("No active cloud vendor");
  if (remoteFolderId.empty() || tempDir.empty())
    return String("SCI download bad args");

  String access;
  Maybe<String> accessErr = CloudOAuthFlow::accessToken(searchDirectory, provider, access);
  if (accessErr)
    return accessErr;

  Maybe<String> err = downloadMarkersWithAccess(provider, access, remoteFolderId, tempDir);
  access = "";
  return err;
}

Maybe<String> CloudRemoteFs::uploadSaveMarkersFromLocal(String const& searchDirectory,
    CloudOAuthProvider provider, String const& remoteFolderId, String const& localStoragePath) {
  if (!apiEnabled())
    return String("Sync Cloud API stopped");
  if (provider == CloudOAuthProvider::None)
    return String("No active cloud vendor");
  if (remoteFolderId.empty() || localStoragePath.empty())
    return String("SCI upload bad args");

  String access;
  Maybe<String> accessErr = CloudOAuthFlow::accessToken(searchDirectory, provider, access);
  if (accessErr)
    return accessErr;

  Maybe<String> err = uploadMarkersWithAccess(provider, access, remoteFolderId, localStoragePath);
  access = "";
  return err;
}

}
