#pragma once

#include "StarCloudOAuthTokens.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"

namespace Star {

// Extra 8 P0-2b — public client IDs loaded from out-of-band file (never git).
// File: opensb-oauth-clients.json next to boot (gitignored). Example shipped in doc.
struct CloudOAuthClientConfig {
  String clientId;
  String tenant = "consumers"; // OneDrive / Entra only
};

class CloudOAuthClients {
public:
  static String clientsFileName();
  static String clientsPath(String const& searchDirectory);
  static Maybe<CloudOAuthClientConfig> tryLoad(String const& searchDirectory, CloudOAuthProvider provider);
};

}
