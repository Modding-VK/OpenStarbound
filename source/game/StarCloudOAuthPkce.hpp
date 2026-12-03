#pragma once

#include "StarCloudOAuthTokens.hpp"
#include "StarString.hpp"

namespace Star {

struct CloudOAuthPkcePair {
  String verifier;
  String challenge; // S256, base64url
};

CloudOAuthPkcePair cloudOAuthGeneratePkce();

String cloudOAuthUrlEncode(String const& value);

// Identity-only auth URLs (E8-P0-2b). Files scopes deferred to 2c.
String cloudOAuthGoogleAuthUrl(String const& clientId, String const& redirectUri,
    String const& state, String const& codeChallenge);
String cloudOAuthOneDriveAuthUrl(String const& clientId, String const& tenant,
    String const& redirectUri, String const& state, String const& codeChallenge);

String cloudOAuthDefaultRedirectUri();

}
