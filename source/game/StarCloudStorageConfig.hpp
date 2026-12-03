#pragma once

#include "StarCloudOAuthTokens.hpp"
#include "StarJson.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"

namespace Star {

// Extra 8 Model E — sidecar next to sbinit (opensb-cloud-storage.json).
// RootLoader may retarget storageDirectory when enabled+path is set.
// P0-2 Q2b=C: non-secret provider + account label live in the sidecar;
// refresh tokens use CloudOAuthTokens (separate file / dual slots).
// P0-2c: non-secret remote folder metadata only (¬tokens).
struct CloudStorageConfig {
  bool enabled = false;
  String path;
  CloudOAuthProvider provider = CloudOAuthProvider::None;
  String accountLabel; // non-secret email/name for the active provider only

  // E8-P0-2c — remote folder link (non-secret). H0 aligns with remounted OS path.
  String remoteFolderId;   // Drive file id or Graph driveItem id
  String remoteFolderUrl;  // webViewLink / webUrl
  String remoteFolderName; // display name under user-visible tree
  // E8-P0-6′ — path that remoteFolder* was linked against (non-secret). Stale when path changes.
  String remoteFolderLinkedPath;

  void clearRemoteFolderLink();

  static String sidecarFileName();
  static Maybe<CloudStorageConfig> tryLoad(String const& searchDirectory);
  static void save(String const& searchDirectory, CloudStorageConfig const& config);

  // True if path looks like an existing OSB storage tree.
  static bool detectExistingSave(String const& storagePath);

  // Extra 8 P0-3 — probe create/write/delete under path. Returns none on success,
  // or a short player-facing error string. Does not create the storage tree itself.
  static Maybe<String> probeWritableDirectory(String const& storagePath);
};

}
