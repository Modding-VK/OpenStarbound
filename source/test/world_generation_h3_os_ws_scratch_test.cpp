#include "StarWorldGenerationLivePublishOsStorage.hpp"

#include "gtest/gtest.h"

using namespace Star;

// Cloud NoAssets: OS FakeScratch path (PHYSICAL writesWorldStorage=true, no SQLite).
// Filter: WorldGenerationH3OsWsScratchTest.*

namespace {
WorldGenerationPreparedProductIdentity sampleIdentity(Vec2I sector = {3, 4}) {
  return WorldGenerationPreparedProductIdentity{sector, 31, 32, 33};
}
}

TEST(WorldGenerationH3OsWsScratchTest, UnauthorizedStillRefused) {
  EXPECT_TRUE(WorldGenerationLivePublishOsFakeScratchHost::WritesWorldStorage);
  EXPECT_FALSE(WorldGenerationLivePublishOsFakeScratchHost::OpensSqlite);
  EXPECT_FALSE(WorldGenerationLivePublishOsFakeScratchHost::DenseUint32);

  WorldGenerationPublicationLiveOsStorageHarness live("h3-os-unauth");
  auto refused = live.refuseUnauthorized(5, sampleIdentity(), 0x111, 32);
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::LiveRefused, refused.status);
  EXPECT_FALSE(refused.writesWorldStorage);
  EXPECT_FALSE(refused.intent.writesWorldStorage);
  EXPECT_EQ(0u, live.scratch().writes());
}

TEST(WorldGenerationH3OsWsScratchTest, AuthorizedOsFakeScratchPhysicalWrite) {
  WorldGenerationPublicationLiveOsStorageHarness live("h3-os-auth");
  auto applied = live.publishAuthorizedLiveDeferred(
      8, sampleIdentity({2, 1}), 0x222, 48, "scratch-h3-os-ws-cloud.world");
  EXPECT_EQ(WorldGenerationPublicationLiveShadowStatus::AuthorizedSandboxApplied, applied.status);
  EXPECT_EQ(WorldGenerationLivePublishOutcome::AppliedAuthorizedSandbox, applied.intent.outcome);
  EXPECT_TRUE(applied.intent.writesWorldStorage);
  EXPECT_TRUE(applied.writesWorldStorage);
  EXPECT_EQ(WorldGenerationLivePublishOsStorageOutcome::Committed, applied.osRecord.outcome);
  EXPECT_TRUE(applied.osRecord.writesWorldStorage);
  EXPECT_EQ(1u, live.scratch().writes());
  EXPECT_GT(applied.osRecord.storedBytes, 0u);
  auto got = live.scratch().get(8, sampleIdentity({2, 1}).sector);
  ASSERT_TRUE(got);
  EXPECT_EQ(applied.osRecord.storedBytes, got->size());
}

TEST(WorldGenerationH3OsWsScratchTest, FlagsDocumentOsPath) {
  EXPECT_TRUE(WorldGenerationLivePublishOsFakeScratchHost::WritesWorldStorage);
  EXPECT_FALSE(WorldGenerationLivePublishOsFakeScratchHost::OpensSqlite);
  EXPECT_FALSE(WorldGenerationLivePublishOsFakeScratchHost::RequiresRoot);
}
