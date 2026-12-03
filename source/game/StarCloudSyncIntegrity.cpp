#include "StarCloudSyncIntegrity.hpp"

#include "StarCloudOAuthTokens.hpp"
#include "StarCloudRemoteFs.hpp"
#include "StarCloudStorageConfig.hpp"
#include "StarConfiguration.hpp"
#include "StarEncode.hpp"
#include "StarException.hpp"
#include "StarFile.hpp"
#include "StarLogging.hpp"
#include "StarRoot.hpp"
#include "StarSha256.hpp"

namespace Star {

namespace {

String fingerprintTree(String const& root) {
  // Stable marker fingerprint: relative path + sha256 hex of player/*.player and universe/universe.dat.
  StringList lines;
  String playerDir = File::relativeTo(root, "player");
  if (File::isDirectory(playerDir)) {
    StringList names;
    for (auto const& entry : File::dirList(playerDir)) {
      if (!entry.second && entry.first.endsWith(".player"))
        names.append(entry.first);
    }
    names.sort();
    for (auto const& name : names) {
      ByteArray bytes = File::readFile(File::relativeTo(playerDir, name));
      lines.append(String("player/") + name + ":" + hexEncode(sha256(bytes)));
    }
  }
  String universeDat = File::relativeTo(File::relativeTo(root, "universe"), "universe.dat");
  if (File::isFile(universeDat)) {
    ByteArray bytes = File::readFile(universeDat);
    lines.append(String("universe/universe.dat:") + hexEncode(sha256(bytes)));
  }
  String out;
  for (size_t i = 0; i < lines.size(); ++i) {
    if (i)
      out += "\n";
    out += lines[i];
  }
  return out;
}

void copyMarkers(String const& fromRoot, String const& toRoot) {
  String fromPlayer = File::relativeTo(fromRoot, "player");
  String toPlayer = File::relativeTo(toRoot, "player");
  File::makeDirectoryRecursive(toPlayer);
  if (File::isDirectory(fromPlayer)) {
    for (auto const& entry : File::dirList(fromPlayer)) {
      if (entry.second || !entry.first.endsWith(".player"))
        continue;
      File::copy(File::relativeTo(fromPlayer, entry.first), File::relativeTo(toPlayer, entry.first));
    }
  }
  String fromUniverse = File::relativeTo(File::relativeTo(fromRoot, "universe"), "universe.dat");
  String toUniverseDir = File::relativeTo(toRoot, "universe");
  File::makeDirectoryRecursive(toUniverseDir);
  if (File::isFile(fromUniverse))
    File::copy(fromUniverse, File::relativeTo(toUniverseDir, "universe.dat"));
}

}

void CloudSyncIntegrity::cleanupTemp(CloudSyncIntegritySession& session) {
  if (!session.tempDirectory.empty() && File::isDirectory(session.tempDirectory)) {
    try {
      File::removeDirectoryRecursive(session.tempDirectory);
    } catch (std::exception const& e) {
      Logger::warn("OpenStarbound Sync Cloud SCI: temp cleanup failed: {}",
          outputException(e, false));
    }
  }
  session.tempDirectory = "";
}

CloudSyncIntegritySession CloudSyncIntegrity::check(String const& searchDirectory,
    String const& localStoragePath) {
  CloudSyncIntegritySession session;
  auto configuration = Root::singleton().configuration();
  bool syncOn = configuration->get("opensbSyncCloud").optBool().value(false);
  if (!syncOn) {
    session.result = CloudSyncIntegrityResult::Skipped;
    session.status = "";
    return session;
  }
  if (localStoragePath.empty() || !File::isDirectory(localStoragePath)) {
    session.result = CloudSyncIntegrityResult::DownloadFail;
    session.status = "Sync Cloud: pasta local inválida — local e nuvem inalterados";
    return session;
  }

  String providerId = configuration->get("opensbSyncCloudProvider").optString().value("");
  CloudOAuthProvider provider = CloudOAuthProvider::None;
  if (auto parsed = cloudOAuthProviderFromId(providerId))
    provider = *parsed;
  String remoteFolderId = configuration->get("opensbSyncCloudRemoteFolderId").optString().value("");
  if (provider == CloudOAuthProvider::None || remoteFolderId.empty()) {
    session.result = CloudSyncIntegrityResult::Skipped;
    session.status = "Sync Cloud: Link pasta remota antes da checagem";
    return session;
  }

  CloudRemoteFs::setApiEnabled(true);
  try {
    session.tempDirectory = File::temporaryDirectory();
  } catch (std::exception const& e) {
    Logger::warn("OpenStarbound Sync Cloud SCI: temp create failed: {}",
        outputException(e, false));
    session.result = CloudSyncIntegrityResult::DownloadFail;
    session.status = "Sync Cloud: falha ao criar temp — local e nuvem inalterados";
    return session;
  }

  Maybe<String> dlErr = CloudRemoteFs::downloadSaveMarkersToTemp(searchDirectory, provider,
      remoteFolderId, session.tempDirectory);
  if (dlErr) {
    Logger::info("OpenStarbound Sync Cloud SCI: download failed (no secrets logged)");
    cleanupTemp(session);
    session.result = CloudSyncIntegrityResult::DownloadFail;
    // Keep message non-secret; prefer generic fail (O-API-7).
    if (dlErr->contains("integrity") || dlErr->contains("empty")) {
      session.result = CloudSyncIntegrityResult::IntegrityFail;
      session.status = "Integridade do save na nuvem — local inalterado";
    } else {
      session.status = "Sync Cloud: falha ao baixar save da nuvem — local e nuvem inalterados";
    }
    return session;
  }

  String localFp;
  String cloudFp;
  try {
    localFp = fingerprintTree(localStoragePath);
    cloudFp = fingerprintTree(session.tempDirectory);
  } catch (std::exception const& e) {
    Logger::warn("OpenStarbound Sync Cloud SCI: fingerprint failed: {}",
        outputException(e, false));
    cleanupTemp(session);
    session.result = CloudSyncIntegrityResult::IntegrityFail;
    session.status = "Integridade do save na nuvem — local inalterado";
    return session;
  }

  if (localFp == cloudFp) {
    cleanupTemp(session);
    session.result = CloudSyncIntegrityResult::InSync;
    session.status = "Sync Cloud: local e nuvem alinhados";
    return session;
  }

  session.result = CloudSyncIntegrityResult::Conflict;
  session.status = "Conflito no Sync Cloud — escolha Usar local, Usar nuvem ou Ignorar nuvem por agora";
  return session;
}

Maybe<String> CloudSyncIntegrity::chooseLocal(String const& searchDirectory,
    String const& localStoragePath, CloudSyncIntegritySession& session) {
  auto configuration = Root::singleton().configuration();
  String providerId = configuration->get("opensbSyncCloudProvider").optString().value("");
  CloudOAuthProvider provider = CloudOAuthProvider::None;
  if (auto parsed = cloudOAuthProviderFromId(providerId))
    provider = *parsed;
  String remoteFolderId = configuration->get("opensbSyncCloudRemoteFolderId").optString().value("");
  CloudRemoteFs::setApiEnabled(true);
  Maybe<String> err = CloudRemoteFs::uploadSaveMarkersFromLocal(searchDirectory, provider,
      remoteFolderId, localStoragePath);
  cleanupTemp(session);
  if (err)
    return err;
  session.result = CloudSyncIntegrityResult::InSync;
  session.status = "Sync: local enviado — nuvem atualizada";
  return {};
}

Maybe<String> CloudSyncIntegrity::chooseCloud(String const& localStoragePath,
    CloudSyncIntegritySession& session) {
  if (session.tempDirectory.empty() || !File::isDirectory(session.tempDirectory))
    return String("SCI cloud resolve: temp missing");
  try {
    copyMarkers(session.tempDirectory, localStoragePath);
  } catch (std::exception const& e) {
    Logger::warn("OpenStarbound Sync Cloud SCI: apply cloud failed: {}",
        outputException(e, false));
    return String("Falha ao aplicar nuvem no local");
  }
  cleanupTemp(session);
  session.result = CloudSyncIntegrityResult::InSync;
  session.status = "Sync: nuvem aplicada — local atualizado";
  return {};
}

void CloudSyncIntegrity::chooseIgnore(CloudSyncIntegritySession& session) {
  cleanupTemp(session);
  session.result = CloudSyncIntegrityResult::Skipped;
  session.status = "Sync: nuvem ignorada — local inalterado";
}

}
