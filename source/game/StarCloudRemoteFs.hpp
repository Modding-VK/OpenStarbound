#pragma once

#include "StarCloudDriveApi.hpp"
#include "StarCloudOAuthTokens.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"

namespace Star {

// Extra 8 P0-2c — active-vendor façade (mutex). Peer vendor stays idle (UX-AC-MX / TR-7).
// H0: API links/writes against the remounted OS sync pasta contract — ¬mid-world remount.
class CloudRemoteFs {
public:
  // True while Sync Cloud is ON and an API session may call vendors.
  static bool apiEnabled();
  static void setApiEnabled(bool enabled);

  // Park API session for a vendor (switch / OFF). Does not clear sidecar by itself.
  static void park(CloudOAuthProvider provider);
  static void parkAll();

  // Active vendor only. Uses silentRefresh → Bearer; never logs the token.
  // On scope failure returns an error that callers should treat as TR-8 re-auth.
  static Maybe<String> ensureLinkedFolder(String const& searchDirectory,
      CloudOAuthProvider provider, String const& folderName, CloudRemoteFolderMeta& outMeta);

  static Maybe<String> writeProbe(String const& searchDirectory, CloudOAuthProvider provider,
      String const& folderId, String const& fileName, String const& contents);

  // E8-SCI — download save markers (player/*.player · universe/universe.dat) into tempDir.
  // Creates player/ and universe/ under tempDir. Returns error on API/IO failure.
  static Maybe<String> downloadSaveMarkersToTemp(String const& searchDirectory,
      CloudOAuthProvider provider, String const& remoteFolderId, String const& tempDir);

  // E8-SCI — upload local save markers to remote folder (Local wins).
  static Maybe<String> uploadSaveMarkersFromLocal(String const& searchDirectory,
      CloudOAuthProvider provider, String const& remoteFolderId, String const& localStoragePath);
};

}
