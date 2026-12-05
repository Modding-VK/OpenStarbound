#include "gtest/gtest.h"

#include "StarChatCommandAutocomplete.hpp"
#include "StarJson.hpp"

using namespace Star;

TEST(ChatCommandAutocompleteTest, NonAdminOmitsAdminTiers) {
  Json help = JsonObject{
    {"basicCommands", JsonObject{{"help", "h"}, {"admin", "a"}}},
    {"openSbCommands", JsonObject{{"swap", "s"}}},
    {"adminCommands", JsonObject{{"spawnitem", "x"}}},
    {"debugCommands", JsonObject{{"debug", "d"}}},
    {"openSbDebugCommands", JsonObject{{"run", "r"}}}
  };

  auto player = ChatCommandAutocomplete::allowedCommands(help, false, {"whoami"});
  EXPECT_TRUE(player.contains("help"));
  EXPECT_TRUE(player.contains("admin"));
  EXPECT_TRUE(player.contains("swap"));
  EXPECT_TRUE(player.contains("whoami"));
  EXPECT_FALSE(player.contains("spawnitem"));
  EXPECT_FALSE(player.contains("run"));

  auto admin = ChatCommandAutocomplete::allowedCommands(help, true, {"whoami", "setgravity"});
  EXPECT_TRUE(admin.contains("spawnitem"));
  EXPECT_TRUE(admin.contains("debug"));
  EXPECT_TRUE(admin.contains("run"));
  EXPECT_TRUE(admin.contains("setgravity"));
}

TEST(ChatCommandAutocompleteTest, CompleteSingleAndCycle) {
  StringList allowed{"debug", "deaths", "reload"};
  size_t cycle = 0;
  auto one = ChatCommandAutocomplete::complete("/dea", allowed, cycle);
  ASSERT_TRUE(one);
  EXPECT_EQ(*one, "/deaths ");

  // Ambiguous `/d`: first Tab expands the shared prefix; cycling starts after that.
  cycle = 0;
  auto prefix = ChatCommandAutocomplete::complete("/d", allowed, cycle);
  ASSERT_TRUE(prefix);
  EXPECT_EQ(*prefix, "/de");

  cycle = 0;
  auto first = ChatCommandAutocomplete::complete("/de", allowed, cycle);
  ASSERT_TRUE(first);
  auto second = ChatCommandAutocomplete::complete("/de", allowed, cycle);
  ASSERT_TRUE(second);
  EXPECT_NE(*first, *second);
  EXPECT_TRUE(first->beginsWith("/de"));
  EXPECT_TRUE(second->beginsWith("/de"));
}

TEST(ChatCommandAutocompleteTest, NoCompleteOnArgsOrNonSlash) {
  StringList allowed{"debug"};
  size_t cycle = 0;
  EXPECT_FALSE(ChatCommandAutocomplete::complete("hello", allowed, cycle));
  EXPECT_FALSE(ChatCommandAutocomplete::complete("/debug foo", allowed, cycle));
}

// E3-R4: bare `/` must not cycle the full allowlist or feed preview.
TEST(ChatCommandAutocompleteTest, BareSlashNoOp) {
  StringList allowed{"debug", "deaths", "reload", "whoami"};
  size_t cycle = 7;
  StringList matchedOut{"sentinel"};
  size_t selected = 99;
  EXPECT_FALSE(ChatCommandAutocomplete::complete("/", allowed, cycle, &matchedOut, &selected));
  EXPECT_EQ(cycle, 7u);
  EXPECT_TRUE(matchedOut.empty());
  EXPECT_EQ(selected, 99u);
  // Still completes once a character is typed.
  auto one = ChatCommandAutocomplete::complete("/w", allowed, cycle);
  ASSERT_TRUE(one);
  EXPECT_EQ(*one, "/whoami ");
}

// E3-R2: Shift+Tab walks the cycle backward.
TEST(ChatCommandAutocompleteTest, ReverseCycle) {
  StringList allowed{"deaths", "debug"};
  size_t cycle = 0;
  auto forward = ChatCommandAutocomplete::complete("/de", allowed, cycle, nullptr, nullptr, false);
  ASSERT_TRUE(forward);
  EXPECT_EQ(*forward, "/deaths ");
  // After forward pick index 0 (cycle→1), reverse jumps to the other match.
  auto reverse = ChatCommandAutocomplete::complete("/de", allowed, cycle, nullptr, nullptr, true);
  ASSERT_TRUE(reverse);
  EXPECT_EQ(*reverse, "/debug ");
  auto reverseAgain = ChatCommandAutocomplete::complete("/de", allowed, cycle, nullptr, nullptr, true);
  ASSERT_TRUE(reverseAgain);
  EXPECT_EQ(*reverseAgain, "/deaths ");
}

// E3-R3: preserve typed casing on the completed token overlap.
TEST(ChatCommandAutocompleteTest, PreserveTypedCase) {
  StringList allowed{"deaths", "debug"};
  size_t cycle = 0;
  auto one = ChatCommandAutocomplete::complete("/Dea", allowed, cycle);
  ASSERT_TRUE(one);
  EXPECT_EQ(*one, "/Deaths ");
}

// E3-R5/R6 policy locks (processor applies filters; pure allowlist must honor tiers).
TEST(ChatCommandAutocompleteTest, NonAdminOmitsDebugTierAndKeepsPublicIdentity) {
  Json help = JsonObject{
    {"basicCommands", JsonObject{{"help", "h"}}},
    {"openSbCommands", JsonObject{{"sectors", "s"}, {"gamepad", "g"}, {"ui", "u"}}},
    {"openSbDebugCommands", JsonObject{{"debug", "d"}, {"run", "r"}}}
  };
  // Non-admin extras mirror post-R6 publicBuiltins (no debug/reload/macros).
  auto player = ChatCommandAutocomplete::allowedCommands(help, false,
      {"whoami", "played", "deaths", "sectors", "gamepad", "gamepadsmart", "ui"});
  EXPECT_TRUE(player.contains("whoami"));
  EXPECT_TRUE(player.contains("sectors"));
  EXPECT_TRUE(player.contains("ui"));
  EXPECT_FALSE(player.contains("debug"));
  EXPECT_FALSE(player.contains("run"));
  EXPECT_FALSE(player.contains("reload"));

  auto admin = ChatCommandAutocomplete::allowedCommands(help, true,
      {"whoami", "debug", "reload", "mymacro"});
  EXPECT_TRUE(admin.contains("debug"));
  EXPECT_TRUE(admin.contains("reload"));
  EXPECT_TRUE(admin.contains("mymacro"));
}

// Residual vs Extra7 #178: runtime gate + RootLoader live there; NoAssets covers key contract.
TEST(ChatCommandAutocompleteTest, ExtrasToggleConfigGate) {
  EXPECT_EQ(String(ChatCommandAutocomplete::ConfigKey), String("opensbChatCommandAutocomplete"));
  EXPECT_TRUE(ChatCommandAutocomplete::enabledFromConfigValue(Json()));
  EXPECT_TRUE(ChatCommandAutocomplete::enabledFromConfigValue(Json(true)));
  EXPECT_FALSE(ChatCommandAutocomplete::enabledFromConfigValue(Json(false)));
}

// E3-R1: preview slice keeps selection visible and caps at MaxPreviewRows.
TEST(ChatCommandAutocompleteTest, PreviewSliceCapAndHighlight) {
  StringList matched;
  for (size_t i = 0; i < 12; ++i)
    matched.append(strf("cmd{:02d}", (int)i));

  size_t highlight = 99;
  bool capped = false;
  auto top = ChatCommandAutocomplete::previewSlice(matched, 0, ChatCommandAutocomplete::MaxPreviewRows, highlight, capped);
  EXPECT_TRUE(capped);
  EXPECT_EQ(top.size(), ChatCommandAutocomplete::MaxPreviewRows);
  EXPECT_EQ(highlight, 0u);
  EXPECT_EQ(top[0], String("cmd00"));

  auto mid = ChatCommandAutocomplete::previewSlice(matched, 9, ChatCommandAutocomplete::MaxPreviewRows, highlight, capped);
  EXPECT_TRUE(capped);
  EXPECT_EQ(mid.size(), ChatCommandAutocomplete::MaxPreviewRows);
  EXPECT_EQ(mid[highlight], String("cmd09"));

  StringList matchedOut;
  size_t selected = 99;
  size_t cycle = 0;
  auto completed = ChatCommandAutocomplete::complete("/cmd0", matched, cycle, &matchedOut, &selected);
  ASSERT_TRUE(completed);
  EXPECT_EQ(matchedOut.size(), 10u); // cmd00..cmd09
  EXPECT_LT(selected, matchedOut.size());
}
