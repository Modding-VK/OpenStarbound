#pragma once

#include "StarCloudOAuthTokens.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"

#include <functional>

namespace Star {

// Extra 8 P0-2b / E8-loopback — browser PKCE flow. Auth code arrives via in-process
// loopback listener (127.0.0.1:8765/opensb/oauth, memory-first) with gitignored drop
// file fallback. Never log codes/tokens/verifiers.
class CloudOAuthFlow {
public:
  static String authCodeDropFileName();
  static String authCodeDropPath(String const& searchDirectory);

  // Opens system browser to vendor authorize URL. Starts loopback listener when possible.
  // Returns none on success, or status error. Bind failure leaves drop fallback usable.
  static Maybe<String> begin(String const& searchDirectory, CloudOAuthProvider provider,
      std::function<void(String const& url)> openUrl);

  // Poll order: memory capture → drop file → wait. On code, exchange + store refresh +
  // return non-secret account label. Returns none if still waiting or idle; error on failure.
  // On success returns none and fills outLabel.
  static Maybe<String> poll(String const& searchDirectory, Maybe<String>& outLabel);

  // TR-2 — exchange stored refresh for access + non-secret label (no browser).
  // Returns none on success (outLabel set); error string on failure (caller may re-auth).
  static Maybe<String> silentRefresh(String const& searchDirectory, CloudOAuthProvider provider,
      Maybe<String>& outLabel);

  // E8-P0-2c — Bearer for Drive/Graph. Never log outAccess. Same silent path as TR-2.
  static Maybe<String> accessToken(String const& searchDirectory, CloudOAuthProvider provider,
      String& outAccess);

  // TR-4 — best-effort vendor revoke then delete local slot. Never logs token values.
  static void revokeAndClear(String const& searchDirectory, CloudOAuthProvider provider);

  static bool isPending();
  static CloudOAuthProvider pendingProvider();
  static void cancelPending();
};

}
