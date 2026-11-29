#pragma once

namespace Star {

// H3 residual §2 / MOD-04: documents Linux Clang CI wiring for tip m25.
// Does NOT flip WorldGenerationPlatform::LinuxClangDeferred → Supported.
struct WorldGenerationClangCiM25Wiring {
  static constexpr unsigned ModelVersion = 1;
  static constexpr char const* ConfigurePreset = "linux-release-clang";
  static constexpr char const* BuildPreset = "linux-release-clang";
  static constexpr char const* TestPreset = "linux-release-clang";
  static constexpr char const* WorkflowFile = ".github/workflows/ci-linux-clang.yml";
  static constexpr bool PushGate = false;
  static constexpr bool DispatchOnly = true;
  static constexpr bool FlipsPlatformMatrix = false;
  static constexpr bool JemallocOffInCi = true;
};

constexpr bool worldGenerationClangCiM25WiringValid() noexcept {
  return WorldGenerationClangCiM25Wiring::ModelVersion == 1
      && WorldGenerationClangCiM25Wiring::DispatchOnly
      && !WorldGenerationClangCiM25Wiring::PushGate
      && !WorldGenerationClangCiM25Wiring::FlipsPlatformMatrix
      && WorldGenerationClangCiM25Wiring::JemallocOffInCi;
}

} // namespace Star
