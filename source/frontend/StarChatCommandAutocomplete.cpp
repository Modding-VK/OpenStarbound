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
String preserveTypedCase(String const& typedRest, String const& canonical);

bool isSpace(String::Char c) {
  return c == ' ' || c == '\t';
}

bool hasSpace(String const& text) {
  return text.find(' ') != NPos || text.find('\t') != NPos;
}

StringList splitTokens(String const& text) {
  StringList tokens;
  String current;
  for (size_t i = 0; i < text.size(); ++i) {
    String::Char c = text[i];
    if (isSpace(c)) {
      if (!current.empty()) {
        tokens.append(current);
        current.clear();
      }
    } else {
      current += c;
    }
  }
  if (!current.empty())
    tokens.append(current);
  return tokens;
}

bool allowedExact(String const& command, StringList const& allowedSorted) {
  String needle = command.toLower();
  for (auto const& name : allowedSorted) {
    if (name == needle)
      return true;
  }
  return false;
}

StringList sortedTokens(std::initializer_list<char const*> tokens) {
  StringList out;
  for (auto token : tokens)
    out.append(token);
  sort(out);
  return out;
}

bool looksNegativeNumber(String const& token) {
  if (!token.beginsWith("-") || token.size() < 2)
    return false;
  bool digit = false;
  bool dot = false;
  for (size_t i = 1; i < token.size(); ++i) {
    char c = token[i];
    if (c >= '0' && c <= '9')
      digit = true;
    else if (c == '.' && !dot)
      dot = true;
    else
      return false;
  }
  return digit;
}

String lowerAt(StringList const& tokens, size_t index) {
  if (index >= tokens.size())
    return {};
  return tokens[index].toLower();
}

// Fixed tokens the command handlers accept after `prior` arguments.
// Free values (numbers, names, ids, filters) contribute no tokens.
StringList fixedContinuations(String const& command, StringList const& prior) {
  String cmd = command.toLower();
  String a0 = lowerAt(prior, 0);
  String a1 = lowerAt(prior, 1);
  String a2 = lowerAt(prior, 2);

  if (cmd == "noclip") {
    if (prior.empty())
      return sortedTokens({"speed"});
    return {};
  }
  if (cmd == "debug") {
    if (prior.empty())
      return sortedTokens({"heatmap", "hud", "perf", "sectorheatmap", "threads"});
    if (prior.size() == 1 && a0 == "threads")
      return sortedTokens({"next", "previous"});
    if (prior.size() == 1 && (a0 == "heatmap" || a0 == "sectorheatmap"))
      return sortedTokens({"cpu", "fila", "grid", "gridn", "n", "queue"});
    return {};
  }
  if (cmd == "gamepadaim") {
    if (prior.empty())
      return sortedTokens({"bolinha", "cursor", "help", "joystick", "kbm", "mouse", "pad", "status", "stick", "swap", "toggle"});
    return {};
  }
  if (cmd == "input") {
    if (prior.empty())
      return sortedTokens({"events", "help", "osd"});
    if (prior.size() == 1 && a0 == "events")
      return sortedTokens({"clear", "disable", "enable", "off", "on", "read", "status", "tail"});
    if (prior.size() == 1 && a0 == "osd")
      return sortedTokens({"compact", "debug", "off"});
    return {};
  }
  if (cmd == "ui") {
    if (prior.empty())
      return sortedTokens({"click", "events", "help", "invoke", "list", "sectors"});
    if (prior.size() == 1 && a0 == "events")
      return sortedTokens({"clear", "disable", "enable", "off", "on", "read", "status", "tail"});
    if (prior.size() == 1 && a0 == "list")
      return sortedTokens({"all", "cinematic", "error", "options", "title", "widgets", "world"});
    if (prior.size() == 1 && a0 == "sectors")
      return sortedTokens({"close", "cpu", "dock", "fila", "grid", "gridn", "heatmap", "n", "open", "queue"});
    if (prior.size() == 2 && a0 == "sectors" && a1 == "dock")
      return sortedTokens({"left", "right"});
    return {};
  }
  if (cmd == "render") {
    if (prior.empty())
      return sortedTokens({"back", "backarm", "body", "chest", "emote", "facialhair", "facialmask", "frontarm", "hair", "hat", "head", "legs"});
    if (prior.size() == 1 && a0 == "chest")
      return sortedTokens({"back", "front", "torso"});
    if (prior.size() == 2 && a0 == "chest" && (a1 == "back" || a1 == "front" || a1 == "torso"))
      return sortedTokens({"old"});
    return {};
  }
  if (cmd == "giveessentialitem") {
    if (prior.size() == 1)
      return sortedTokens({"beamaxe", "inspectiontool", "painttool", "wiretool"});
    return {};
  }
  if (cmd == "respawninworld") {
    if (prior.empty())
      return sortedTokens({"false", "true"});
    return {};
  }
  if (cmd == "ban") {
    if (prior.size() == 2)
      return sortedTokens({"both", "ip", "uuid"});
    return {};
  }
  if (cmd == "timewarp") {
    if (prior.size() == 1 && looksNegativeNumber(prior[0]))
      return sortedTokens({"please"});
    return {};
  }
  if (cmd == "setweather") {
    if (prior.size() == 1)
      return sortedTokens({"force"});
    return {};
  }
  (void)a2;
  return {};
}

Maybe<String> completeArgument(String const& rest, StringList const& allowedSorted,
    size_t& cycleIndex, StringList* matchedOut, size_t* selectedOut, bool reverse) {
  bool endsWithSpace = !rest.empty() && isSpace(rest[rest.size() - 1]);
  StringList tokens = splitTokens(rest);
  if (tokens.empty())
    return {};

  String command = tokens[0];
  if (!allowedExact(command, allowedSorted))
    return {};

  StringList prior;
  String partial;
  for (size_t i = 1; i < tokens.size(); ++i) {
    if (!endsWithSpace && i + 1 == tokens.size())
      partial = tokens[i];
    else
      prior.append(tokens[i]);
  }

  StringList candidates = fixedContinuations(command, prior);
  StringList matched;
  for (auto const& token : candidates) {
    if (partial.empty() || token.beginsWith(partial, String::CaseInsensitive))
      matched.append(token);
  }
  if (matchedOut)
    *matchedOut = matched;
  if (matched.empty())
    return {};

  size_t n = matched.size();
  size_t pickIndex;
  if (n == 1) {
    pickIndex = 0;
    cycleIndex = 0;
  } else if (reverse) {
    pickIndex = (cycleIndex == 0) ? (n - 1) : ((cycleIndex + n - 2) % n);
    cycleIndex = pickIndex + 1;
  } else {
    pickIndex = cycleIndex % n;
    cycleIndex = pickIndex + 1;
  }
  if (selectedOut)
    *selectedOut = pickIndex;

  String out = String("/") + command;
  for (auto const& token : prior) {
    out += " ";
    out += token;
  }
  out += " ";
  out += preserveTypedCase(partial, matched[pickIndex]);
  return out;
}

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
  // After the command token, Tab cycles fixed continuations of that command.
  if (hasSpace(rest))
    return completeArgument(rest, allowedSorted, cycleIndex, matchedOut, selectedOut, reverse);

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
