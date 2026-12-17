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

// Auth URLs. E8-P0-2c: includeFilesScopes adds drive.file / Files.ReadWrite (AC-7).
// Default true for new consent (TR-8 single set). Identity-only kept for rare callers.
String cloudOAuthGoogleAuthUrl(String const& clientId, String const& redirectUri,
    String const& state, String const& codeChallenge, bool includeFilesScopes = true);
String cloudOAuthOneDriveAuthUrl(String const& clientId, String const& tenant,
    String const& redirectUri, String const& state, String const& codeChallenge,
    bool includeFilesScopes = true);

// Scope strings for token exchange / silent refresh (TR-9: one offline_access).
String cloudOAuthGoogleScopeString(bool includeFilesScopes);
String cloudOAuthOneDriveScopeString(bool includeFilesScopes);

String cloudOAuthDefaultRedirectUri();

}
