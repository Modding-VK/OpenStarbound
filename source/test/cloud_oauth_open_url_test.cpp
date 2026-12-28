#include "StarCloudOAuthPkce.hpp"
#include "StarDesktopUrlDispatch.hpp"

#include "gtest/gtest.h"

#include <string>

using namespace Star;

namespace {

std::string g_openedUrl;

bool captureOpenedUrl(char const* url) {
  g_openedUrl = url ? url : "";
  return true;
}

void expectGoogleQueryAfterFirstAmpersand(String const& url) {
  size_t amp = url.find('&');
  ASSERT_NE(amp, NPos);
  String rest = url.substr(amp);
  EXPECT_TRUE(rest.contains("response_type="));
  EXPECT_TRUE(rest.contains("redirect_uri="));
}

}

TEST(CloudOAuthOpenUrlTest, GoogleAuthUrlKeepsQueryAfterFirstAmpersand) {
  String url = cloudOAuthGoogleAuthUrl(
      "placeholder-client",
      cloudOAuthDefaultRedirectUri(),
      "placeholder-state",
      "placeholder-challenge");
  expectGoogleQueryAfterFirstAmpersand(url);
  EXPECT_TRUE(url.contains("?client_id="));
}

TEST(CloudOAuthOpenUrlTest, OpenerReceivesCompleteGoogleAuthUrl) {
  String url = cloudOAuthGoogleAuthUrl(
      "placeholder-client",
      cloudOAuthDefaultRedirectUri(),
      "placeholder-state",
      "placeholder-challenge");
  g_openedUrl.clear();
  ASSERT_TRUE(desktopDispatchOpenUrl(url, captureOpenedUrl));
  EXPECT_EQ(g_openedUrl, url.utf8());
  String opened(g_openedUrl);
  expectGoogleQueryAfterFirstAmpersand(opened);
}

TEST(CloudOAuthOpenUrlTest, TruncatingAtFirstAmpersandDropsRequiredGoogleParams) {
  String url = cloudOAuthGoogleAuthUrl(
      "placeholder-client",
      cloudOAuthDefaultRedirectUri(),
      "placeholder-state",
      "placeholder-challenge");
  size_t amp = url.find('&');
  ASSERT_NE(amp, NPos);
  String truncated = url.substr(0, amp);
  EXPECT_FALSE(truncated.contains("response_type="));
  EXPECT_FALSE(truncated.contains("redirect_uri="));
}
