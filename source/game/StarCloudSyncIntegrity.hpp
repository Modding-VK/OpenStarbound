#pragma once

#include "StarMaybe.hpp"
#include "StarString.hpp"

namespace Star {

// Extra 8 E8-SCI — Sync Cloud conflict + integrity (download→temp→compare→ask).
// Temp lives outside live storageDirectory. Ignore deletes temp · local unchanged.
enum class CloudSyncIntegrityResult {
  Skipped,
  InSync,
  Conflict,
  IntegrityFail,
  DownloadFail
};

struct CloudSyncIntegritySession {
  String tempDirectory; // empty if none
  CloudSyncIntegrityResult result = CloudSyncIntegrityResult::Skipped;
  String status; // non-secret UI status
};

class CloudSyncIntegrity {
public:
  // Download linked remote save markers into a new temp dir, compare vs localStoragePath.
  // Requires Sync ON + provider + remoteFolderId + API enabled. Never logs tokens.
  static CloudSyncIntegritySession check(String const& searchDirectory,
      String const& localStoragePath);

  // Resolve choices. Each cleans temp on success (and on Ignore always).
  static Maybe<String> chooseLocal(String const& searchDirectory, String const& localStoragePath,
      CloudSyncIntegritySession& session);
  static Maybe<String> chooseCloud(String const& localStoragePath, CloudSyncIntegritySession& session);
  static void chooseIgnore(CloudSyncIntegritySession& session);

  static void cleanupTemp(CloudSyncIntegritySession& session);
};

}
