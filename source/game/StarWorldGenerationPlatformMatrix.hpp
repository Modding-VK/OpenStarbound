#pragma once

#include <cstdint>

namespace Star {

// First H5 / MOD-04 cut: subsystem/platform compatibility matrix. Linux Clang
// remains deferred; GPU compute stays optional with CPU-complete fallback.

enum class WorldGenerationPlatform : uint8_t {
  Windows = 0,
  LinuxGcc,
  LinuxArm,
  MacOs,
  LinuxClangDeferred,
  Count
};

enum class WorldGenerationSubsystem : uint8_t {
  Generation = 0,
  Scripts,
  Save,
  Network,
  HardwareCompute,
  Count
};

enum class WorldGenerationCompatStatus : uint8_t {
  Supported = 0,
  Optional,
  Deferred,
  Unsupported,
  Count
};

struct WorldGenerationPlatformSupport {
  WorldGenerationPlatform platform;
  WorldGenerationCompatStatus status;
};

struct WorldGenerationSubsystemSupport {
  WorldGenerationSubsystem subsystem;
  WorldGenerationCompatStatus status;
  bool cpuFallbackRequired = false;
};

inline WorldGenerationPlatformSupport worldGenerationPlatformSupport(
    WorldGenerationPlatform platform) noexcept {
  switch (platform) {
    case WorldGenerationPlatform::Windows:
    case WorldGenerationPlatform::LinuxGcc:
    case WorldGenerationPlatform::LinuxArm:
    case WorldGenerationPlatform::MacOs:
      return {platform, WorldGenerationCompatStatus::Supported};
    case WorldGenerationPlatform::LinuxClangDeferred:
      return {platform, WorldGenerationCompatStatus::Deferred};
    case WorldGenerationPlatform::Count:
      break;
  }
  return {WorldGenerationPlatform::LinuxClangDeferred, WorldGenerationCompatStatus::Deferred};
}

inline WorldGenerationSubsystemSupport worldGenerationSubsystemSupport(
    WorldGenerationSubsystem subsystem) noexcept {
  switch (subsystem) {
    case WorldGenerationSubsystem::Generation:
    case WorldGenerationSubsystem::Scripts:
    case WorldGenerationSubsystem::Save:
    case WorldGenerationSubsystem::Network:
      return {subsystem, WorldGenerationCompatStatus::Supported, false};
    case WorldGenerationSubsystem::HardwareCompute:
      return {subsystem, WorldGenerationCompatStatus::Optional, true};
    case WorldGenerationSubsystem::Count:
      break;
  }
  return {WorldGenerationSubsystem::HardwareCompute, WorldGenerationCompatStatus::Optional, true};
}

inline bool worldGenerationPlatformInScope(WorldGenerationPlatform platform) noexcept {
  return worldGenerationPlatformSupport(platform).status == WorldGenerationCompatStatus::Supported;
}

inline bool worldGenerationSubsystemRequiresCpuFallback(
    WorldGenerationSubsystem subsystem) noexcept {
  return worldGenerationSubsystemSupport(subsystem).cpuFallbackRequired;
}

inline uint32_t worldGenerationSupportedPlatformCount() noexcept {
  uint32_t count = 0;
  for (uint32_t i = 0; i < static_cast<uint32_t>(WorldGenerationPlatform::Count); ++i) {
    if (worldGenerationPlatformInScope(static_cast<WorldGenerationPlatform>(i)))
      ++count;
  }
  return count;
}

// H5 / MOD-04 m50: distinguish Normal vs Diagnostic builds (Tracy only on
// Diagnostic). Linux Clang remains Deferred — not enabled here.
enum class WorldGenerationBuildVariant : uint8_t {
  Normal = 0,
  Diagnostic,
  Count
};

struct WorldGenerationBuildVariantSupport {
  WorldGenerationBuildVariant variant = WorldGenerationBuildVariant::Normal;
  bool tracyAllowed = false;
  bool distinguishableFromOther = true;
};

struct WorldGenerationPlatformMatrixCoverage {
  static constexpr unsigned ModelVersion = 1;
  uint32_t supportedPlatformMask = 0;
  bool linuxClangDeferred = false;
  bool hardwareComputeOptionalWithCpuFallback = false;
  bool normalBuildDistinctFromDiagnostic = false;
  bool cloudSafeComplete = false;
};

inline WorldGenerationBuildVariantSupport worldGenerationBuildVariantSupport(
    WorldGenerationBuildVariant variant) noexcept {
  WorldGenerationBuildVariantSupport support;
  support.variant = variant;
  support.distinguishableFromOther = true;
  switch (variant) {
    case WorldGenerationBuildVariant::Normal:
      support.tracyAllowed = false;
      break;
    case WorldGenerationBuildVariant::Diagnostic:
      support.tracyAllowed = true;
      break;
    case WorldGenerationBuildVariant::Count:
      support.distinguishableFromOther = false;
      break;
  }
  return support;
}

inline WorldGenerationPlatformMatrixCoverage summarizeWorldGenerationPlatformMatrixCoverage() noexcept {
  WorldGenerationPlatformMatrixCoverage coverage;
  for (uint32_t i = 0; i < static_cast<uint32_t>(WorldGenerationPlatform::Count); ++i) {
    auto platform = static_cast<WorldGenerationPlatform>(i);
    if (worldGenerationPlatformInScope(platform))
      coverage.supportedPlatformMask |= (1u << i);
  }
  coverage.linuxClangDeferred =
      worldGenerationPlatformSupport(WorldGenerationPlatform::LinuxClangDeferred).status
      == WorldGenerationCompatStatus::Deferred;
  auto compute = worldGenerationSubsystemSupport(WorldGenerationSubsystem::HardwareCompute);
  coverage.hardwareComputeOptionalWithCpuFallback =
      compute.status == WorldGenerationCompatStatus::Optional && compute.cpuFallbackRequired;
  auto normal = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Normal);
  auto diagnostic = worldGenerationBuildVariantSupport(WorldGenerationBuildVariant::Diagnostic);
  coverage.normalBuildDistinctFromDiagnostic =
      normal.distinguishableFromOther && diagnostic.distinguishableFromOther
      && normal.tracyAllowed != diagnostic.tracyAllowed && !normal.tracyAllowed;
  coverage.cloudSafeComplete = worldGenerationSupportedPlatformCount() == 4u
      && coverage.linuxClangDeferred
      && coverage.hardwareComputeOptionalWithCpuFallback
      && coverage.normalBuildDistinctFromDiagnostic;
  return coverage;
}

}
