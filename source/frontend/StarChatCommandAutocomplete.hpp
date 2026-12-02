#pragma once

#include "StarJson.hpp"
#include "StarString.hpp"
#include "StarList.hpp"
#include "StarMaybe.hpp"

namespace Star {

// Extra 3 — privilege-filtered chat command autocomplete (branch Extra; ¬absorb until GO).
class ChatCommandAutocomplete {
public:
  // Merge help.config tiers + optional extra names. Non-admin omits admin/debug tiers.
  static StringList allowedCommands(Json const& helpConfig, bool isAdmin, StringList const& extraNames = {});

  // Completes the command token after leading '/'. Ignores args after first space.
  // cycleIndex advances when multiple matches share no longer common prefix.
  // Returns full replacement text for the chat box (includes leading '/').
  static Maybe<String> complete(String const& chatText, StringList const& allowedSorted, size_t& cycleIndex);

  // Matches whose names begin with prefix (case-insensitive), sorted.
  static StringList matches(String const& commandPrefix, StringList const& allowedSorted);
};

}
