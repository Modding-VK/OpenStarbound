#include "StarChatCommandAutocomplete.hpp"

#include "StarSet.hpp"

namespace Star {

bool ChatCommandAutocomplete::enabledFromConfigValue(Json const& value) {
  if (value.isNull())
    return true;
  if (auto b = value.optBool())
    return *b;
  return true;
}

namespace {

void appendObjectKeys(Json const& object, HashSet<String>& into) {
  if (!object.isType(Json::Type::Object))
    return;
  for (auto const& pair : object.toObject())
    into.add(pair.first.toLower());
}

String longestCommonPrefix(StringList const& names) {
  if (names.empty())
    return {};
  String prefix = names[0];
  for (size_t i = 1; i < names.size(); ++i) {
    size_t n = min(prefix.size(), names[i].size());
    size_t k = 0;
    while (k < n && String::toLower(prefix[k]) == String::toLower(names[i][k]))
      ++k;
    prefix = prefix.substr(0, k);
    if (prefix.empty())
      break;
  }
  return prefix;
}

// E3-R3: keep the player's typed letter-case for the overlap; remainder from canonical.
String preserveTypedCase(String const& typedRest, String const& canonical) {
  String out;
  size_t n = min(typedRest.size(), canonical.size());
  for (size_t i = 0; i < n; ++i) {
    auto t = typedRest[i];
    auto c = canonical[i];
    auto tl = String::toLower(t);
    auto tu = String::toUpper(t);
    if (tl != tu) {
      out += (t == tu) ? String::toUpper(c) : String::toLower(c);
    } else {
      out += c;
    }
  }
  if (canonical.size() > n)
    out += canonical.substr(n);
  return out;
}

}

StringList ChatCommandAutocomplete::allowedCommands(Json const& helpConfig, bool isAdmin, StringList const& extraNames) {
  HashSet<String> names;
  if (helpConfig.isType(Json::Type::Object)) {
    appendObjectKeys(helpConfig.get("basicCommands", JsonObject{}), names);
    appendObjectKeys(helpConfig.get("openSbCommands", JsonObject{}), names);
    if (isAdmin) {
      appendObjectKeys(helpConfig.get("adminCommands", JsonObject{}), names);
      appendObjectKeys(helpConfig.get("debugCommands", JsonObject{}), names);
      appendObjectKeys(helpConfig.get("openSbDebugCommands", JsonObject{}), names);
    }
  }
  for (auto const& name : extraNames)
    names.add(name.toLower());

  StringList out = StringList::from(names);
  sort(out);
  return out;
}

StringList ChatCommandAutocomplete::matches(String const& commandPrefix, StringList const& allowedSorted) {
  StringList out;
  for (auto const& name : allowedSorted) {
    if (commandPrefix.empty() || name.beginsWith(commandPrefix, String::CaseInsensitive))
      out.append(name);
  }
  return out;
}

Maybe<String> ChatCommandAutocomplete::complete(String const& chatText, StringList const& allowedSorted, size_t& cycleIndex,
    StringList* matchedOut, size_t* selectedOut, bool reverse) {
  if (!chatText.beginsWith("/"))
    return {};

  String rest = chatText.substr(1);
  // Only autocomplete the command token (before first whitespace).
  if (rest.find(' ') != NPos || rest.find('\t') != NPos)
    return {};

  // E3-R4: bare `/`+Tab is a no-op (avoid full-allowlist cycle / preview blast).
  if (rest.empty()) {
    if (matchedOut)
      matchedOut->clear();
    return {};
  }

  auto matched = matches(rest, allowedSorted);
  if (matchedOut)
    *matchedOut = matched;
  if (matched.empty())
    return {};

  if (matched.size() == 1) {
    cycleIndex = 0;
    if (selectedOut)
      *selectedOut = 0;
    return String("/") + preserveTypedCase(rest, matched[0]) + " ";
  }

  String common = longestCommonPrefix(matched);
  if (common.size() > rest.size()) {
    cycleIndex = 0;
    if (selectedOut)
      *selectedOut = 0;
    return String("/") + preserveTypedCase(rest, common);
  }

  size_t n = matched.size();
  size_t pickIndex;
  if (reverse) {
    // E3-R2: cycleIndex is next-forward; walk to the candidate before last shown.
    // Initial Shift+Tab (cycle==0) starts at the last match.
    pickIndex = (cycleIndex == 0) ? (n - 1) : ((cycleIndex + n - 2) % n);
  } else {
    pickIndex = cycleIndex % n;
  }
  if (selectedOut)
    *selectedOut = pickIndex;
  String pick = matched[pickIndex];
  cycleIndex = pickIndex + 1;
  return String("/") + preserveTypedCase(rest, pick) + " ";
}

StringList ChatCommandAutocomplete::previewSlice(StringList const& matched, size_t selectedIndex, size_t maxRows,
    size_t& highlightOut, bool& cappedOut) {
  highlightOut = 0;
  cappedOut = false;
  if (matched.empty() || maxRows == 0)
    return {};

  size_t n = matched.size();
  cappedOut = n > maxRows;
  size_t sel = selectedIndex % n;
  size_t start = 0;
  if (cappedOut) {
    if (sel + 1 >= maxRows)
      start = sel + 1 - maxRows;
    if (start + maxRows > n)
      start = n - maxRows;
  }
  highlightOut = sel - start;
  StringList out;
  size_t end = min(start + maxRows, n);
  for (size_t i = start; i < end; ++i)
    out.append(matched[i]);
  return out;
}

}
