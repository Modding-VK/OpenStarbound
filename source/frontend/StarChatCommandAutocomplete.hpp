#pragma once

#include "StarJson.hpp"
#include "StarString.hpp"
#include "StarList.hpp"
#include "StarMaybe.hpp"

namespace Star {

// Extra 3 — privilege-filtered chat command autocomplete.
// Master switch key `opensbChatCommandAutocomplete` (Extra7 Extras UI + Chat gate in #178).
class ChatCommandAutocomplete {
public:
  // Shared with Extra7 allowlist / RootLoader / Chat::tryAutocompleteCommand.
  static constexpr char const* ConfigKey = "opensbChatCommandAutocomplete";

  // Missing/null ⇒ enabled (default true). Explicit false ⇒ OFF.
  static bool enabledFromConfigValue(Json const& value);

  // Merge help.config tiers + optional extra names. Non-admin omits admin/debug tiers.
  static StringList allowedCommands(Json const& helpConfig, bool isAdmin, StringList const& extraNames = {});

  // E3-R1: max rows shown in native chat match preview.
  static size_t constexpr MaxPreviewRows = 8;

  // Completes the command token after leading '/'. After a space, cycles the
  // fixed continuation tokens that command accepts at that point. A free value
  // (for example the /noclip speed number) is never invented. cycleIndex
  // advances when multiple matches share no longer common prefix.
  // reverse=true (Shift+Tab / E3-R2) walks the cycle backward.
  // Returns full replacement text for the chat box (includes leading '/').
  // Optional outs: full match list + index of the applied pick (0 for single/LCP).
  // E3-R3: preserves typed casing on the overlapping prefix of the completed token.
  // Continuations are offered only when the command name is in allowedSorted.
  static Maybe<String> complete(String const& chatText, StringList const& allowedSorted, size_t& cycleIndex,
      StringList* matchedOut = nullptr, size_t* selectedOut = nullptr, bool reverse = false);

  // Matches whose names begin with prefix (case-insensitive), sorted.
  static StringList matches(String const& commandPrefix, StringList const& allowedSorted);

  // Window of at most maxRows keeping selectedIndex visible; sets highlight within slice + capped flag.
  static StringList previewSlice(StringList const& matched, size_t selectedIndex, size_t maxRows,
      size_t& highlightOut, bool& cappedOut);
};

}
