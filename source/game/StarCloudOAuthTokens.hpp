#pragma once

#include "StarMaybe.hpp"
#include "StarString.hpp"

namespace Star {

// Extra 8 P0-2 / Q2b=C — dual isolated refresh-token slots (Drive ≠ OneDrive).
// Paths are next to boot, never under storageDirectory / sidecar / git.
// Values are never logged. Live browser OAuth + public client IDs stay outside git.
enum class CloudOAuthProvider {
  None,
  GoogleDrive,
  OneDrive
};

String cloudOAuthProviderId(CloudOAuthProvider provider);
Maybe<CloudOAuthProvider> cloudOAuthProviderFromId(String const& id);
String cloudOAuthProviderLabel(CloudOAuthProvider provider);

class CloudOAuthTokens {
public:
  // Search directory = boot / CWD (same root used for opensb-cloud-storage.json).
  static String slotsFileName();
  static String slotsPath(String const& searchDirectory);

  static bool hasRefresh(String const& searchDirectory, CloudOAuthProvider provider);
  // Opaque read for in-process silent refresh / revoke — never log the value.
  static Maybe<String> tryGetRefresh(String const& searchDirectory, CloudOAuthProvider provider);
  // Opaque write — never log `refresh`. Empty refresh deletes the slot.
  static void setRefresh(String const& searchDirectory, CloudOAuthProvider provider, String const& refresh);
  static void clearSlot(String const& searchDirectory, CloudOAuthProvider provider);
  static void clearActive(String const& searchDirectory, CloudOAuthProvider active);
  static void clearAll(String const& searchDirectory);
};

}
