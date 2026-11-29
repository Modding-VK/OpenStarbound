#include "StarWorldGenerationClangCiM25Wiring.hpp"
#include "StarWorldGenerationPlatformMatrix.hpp"

#include "gtest/gtest.h"

#include <cstring>

using namespace Star;

TEST(WorldGenerationH3ClangCiM25Test, WiringDocumentsDispatchOnlyWithoutMatrixFlip) {
  EXPECT_TRUE(worldGenerationClangCiM25WiringValid());
  EXPECT_STREQ(WorldGenerationClangCiM25Wiring::TestPreset, "linux-release-clang");
  EXPECT_STREQ(WorldGenerationClangCiM25Wiring::WorkflowFile,
      ".github/workflows/ci-linux-clang.yml");
  EXPECT_TRUE(WorldGenerationClangCiM25Wiring::DispatchOnly);
  EXPECT_FALSE(WorldGenerationClangCiM25Wiring::PushGate);
  EXPECT_FALSE(WorldGenerationClangCiM25Wiring::FlipsPlatformMatrix);

  // Platform matrix must remain Deferred — this tip does not reopen MOD-04 %.
  EXPECT_FALSE(worldGenerationPlatformInScope(WorldGenerationPlatform::LinuxClangDeferred));
  EXPECT_EQ(worldGenerationPlatformSupport(WorldGenerationPlatform::LinuxClangDeferred).status,
      WorldGenerationCompatStatus::Deferred);
}
