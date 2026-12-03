#pragma once

#include "StarJson.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"

namespace Star {

// Extra 8 Model E — sidecar next to sbinit (opensb-cloud-storage.json).
// RootLoader may retarget storageDirectory when enabled+path is set.
// Full OAuth provider pickers remain future work; path is user-chosen.
struct CloudStorageConfig {
  bool enabled = false;
  String path;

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
