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

// Residual vs Extra7 #178: runtime gate + RootLoader live there; NoAssets covers key contract.
TEST(ChatCommandAutocompleteTest, ExtrasToggleConfigGate) {
  EXPECT_EQ(String(ChatCommandAutocomplete::ConfigKey), String("opensbChatCommandAutocomplete"));
  EXPECT_TRUE(ChatCommandAutocomplete::enabledFromConfigValue(Json()));
  EXPECT_TRUE(ChatCommandAutocomplete::enabledFromConfigValue(Json(true)));
  EXPECT_FALSE(ChatCommandAutocomplete::enabledFromConfigValue(Json(false)));
}
