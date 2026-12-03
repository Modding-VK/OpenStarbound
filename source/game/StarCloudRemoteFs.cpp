#include "StarCloudRemoteFs.hpp"

#include "StarCloudGraphApi.hpp"
#include "StarCloudOAuthFlow.hpp"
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

}
