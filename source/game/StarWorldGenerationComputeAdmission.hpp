#pragma once

#include "StarWorldGenerationCompute.hpp"
#include "StarWorldGenerationComputePublish.hpp"
#include "StarWorldGenerationComputeTransportCost.hpp"

namespace Star {

// GPU-02 / m50 preparation-admission + GPU-05 transport cost (limited):
// Admit Terrain/Biome preparation work into the compute service and track it
// for later staging via PublishGate. Never writes tiles/entities/generateQueue.
// DenseUint32 kernels are refused here (horizontal STOP).
//
// Backend selection uses the transport-cost model (estimate or measured sample).
// Not a 50% claim and not full GPU-05 acceptance (setores/s / Project review).

enum class WorldGenerationComputeAdmissionVerdict : uint8_t {
  Admitted = 0,
  RefusedKernel = 1,
  RefusedInactive = 2,
  RefusedCapacity = 3,
  RefusedEmpty = 4
};

struct WorldGenerationComputeAdmissionRequest {
  WorldGenerationComputeInputIdentity identity{};
  List<uint32_t> input;
  uint32_t parameter = 0;
  // When true, prefer CPU even if GPU appears available (urgent / low-latency).
  bool preferLowLatency = false;
};

struct WorldGenerationComputeAdmissionDecision {
  WorldGenerationComputeBackend backend = WorldGenerationComputeBackend::CpuReference;
  char const* reason = "uninitialized";
  // Predicted CPU or GPU wall us from the transport-cost model.
  uint64_t costScore = 0;
};

struct WorldGenerationComputeAdmissionRecord {
  WorldGenerationComputeTicket ticket{};
  WorldGenerationComputeInputIdentity identity{};
  WorldGenerationComputeBackend backend = WorldGenerationComputeBackend::CpuReference;
  uint64_t inputFingerprint = 0;
  char const* decisionReason = "";
  WorldGenerationComputeAdmissionVerdict verdict =
      WorldGenerationComputeAdmissionVerdict::RefusedInactive;
};

class WorldGenerationComputeAdmission {
public:
  // Preparation kernels only (TerrainField* / BiomeIdBucket). DenseUint32* → false.
  static bool isPreparationKernel(WorldGenerationComputeKernel kernel) noexcept;

  // Transport-inclusive backend pick (estimate unless model has measured sample).
  static WorldGenerationComputeAdmissionDecision selectBackend(
      WorldGenerationComputeCapabilities const& capabilities,
      WorldGenerationComputeAdmissionRequest const& request, bool gpuFenceRehearsal) noexcept;

  static WorldGenerationComputeAdmissionDecision selectBackend(
      WorldGenerationComputeTransportCostModel const& model,
      WorldGenerationComputeCapabilities const& capabilities,
      WorldGenerationComputeAdmissionRequest const& request, bool gpuFenceRehearsal) noexcept;

  static char const* admissionVerdictName(WorldGenerationComputeAdmissionVerdict verdict) noexcept;
  static char const* fingerprintReason(WorldGenerationComputeAdmissionDecision const& decision) noexcept;

  WorldGenerationComputeTransportCostModel& transportCostModel() noexcept { return m_transport; }
  WorldGenerationComputeTransportCostModel const& transportCostModel() const noexcept {
    return m_transport;
  }
  void recordTransportSample(WorldGenerationComputeTransportCostSample sample) noexcept {
    m_transport.recordSample(std::move(sample));
  }

  // Submit preparation work; track fingerprints for later stageReadyOpen.
  // Does not stage and does not apply to the live world.
  WorldGenerationComputeAdmissionRecord admit(WorldGenerationComputeService& service,
      WorldGenerationComputeAdmissionRequest request, bool gpuFenceRehearsal);

  size_t pendingCount() const noexcept { return m_pending.size(); }
  List<WorldGenerationComputeAdmissionRecord> listPending() const;

  // Stage Ready pending tickets through the publish gate (consumes them).
  // Returns how many records reached Staged. Live apply remains refused by the gate.
  size_t stageReadyOpen(WorldGenerationComputeService& service,
      WorldGenerationComputePublishGate& gate, size_t maxRecords = 0);

  size_t clearPending() noexcept;

private:
  List<WorldGenerationComputeAdmissionRecord> m_pending;
  WorldGenerationComputeTransportCostModel m_transport;
};

}
