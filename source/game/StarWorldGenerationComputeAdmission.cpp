#include "StarWorldGenerationComputeAdmission.hpp"

namespace Star {

bool WorldGenerationComputeAdmission::isPreparationKernel(
    WorldGenerationComputeKernel kernel) noexcept {
  switch (kernel) {
    case WorldGenerationComputeKernel::TerrainFieldMax2:
    case WorldGenerationComputeKernel::TerrainFieldMin2:
    case WorldGenerationComputeKernel::TerrainFieldClampU16:
    case WorldGenerationComputeKernel::BiomeIdBucket:
      return true;
    default:
      return false;
  }
}

WorldGenerationComputeAdmissionDecision WorldGenerationComputeAdmission::selectBackend(
    WorldGenerationComputeTransportCostModel const& model,
    WorldGenerationComputeCapabilities const& capabilities,
    WorldGenerationComputeAdmissionRequest const& request, bool gpuFenceRehearsal) noexcept {
  auto chosen = model.chooseBackend(
      capabilities, request.input.size(), request.preferLowLatency, gpuFenceRehearsal);
  WorldGenerationComputeAdmissionDecision decision;
  decision.backend = chosen.backend;
  decision.reason = chosen.reason;
  decision.costScore = chosen.costScore;
  return decision;
}

WorldGenerationComputeAdmissionDecision WorldGenerationComputeAdmission::selectBackend(
    WorldGenerationComputeCapabilities const& capabilities,
    WorldGenerationComputeAdmissionRequest const& request, bool gpuFenceRehearsal) noexcept {
  WorldGenerationComputeTransportCostModel empty;
  return selectBackend(empty, capabilities, request, gpuFenceRehearsal);
}

char const* WorldGenerationComputeAdmission::admissionVerdictName(
    WorldGenerationComputeAdmissionVerdict verdict) noexcept {
  switch (verdict) {
    case WorldGenerationComputeAdmissionVerdict::Admitted: return "Admitted";
    case WorldGenerationComputeAdmissionVerdict::RefusedKernel: return "RefusedKernel";
    case WorldGenerationComputeAdmissionVerdict::RefusedInactive: return "RefusedInactive";
    case WorldGenerationComputeAdmissionVerdict::RefusedCapacity: return "RefusedCapacity";
    case WorldGenerationComputeAdmissionVerdict::RefusedEmpty: return "RefusedEmpty";
  }
  return nullptr;
}

char const* WorldGenerationComputeAdmission::fingerprintReason(
    WorldGenerationComputeAdmissionDecision const& decision) noexcept {
  return decision.reason ? decision.reason : "";
}

WorldGenerationComputeAdmissionRecord WorldGenerationComputeAdmission::admit(
    WorldGenerationComputeService& service, WorldGenerationComputeAdmissionRequest request,
    bool gpuFenceRehearsal) {
  WorldGenerationComputeAdmissionRecord record;
  record.identity = request.identity;
  record.inputFingerprint = WorldGenerationComputeService::fingerprintInput(request.input);

  if (request.input.empty()) {
    record.verdict = WorldGenerationComputeAdmissionVerdict::RefusedEmpty;
    return record;
  }
  if (!isPreparationKernel(request.identity.kernel)) {
    record.verdict = WorldGenerationComputeAdmissionVerdict::RefusedKernel;
    return record;
  }

  auto decision = selectBackend(m_transport, service.capabilities(), request, gpuFenceRehearsal);
  record.backend = decision.backend;
  record.decisionReason = decision.reason;

  auto ticket = service.submit(std::move(request.identity), std::move(request.input),
      request.parameter, decision.backend);
  if (!ticket) {
    record.verdict = WorldGenerationComputeAdmissionVerdict::RefusedCapacity;
    return record;
  }

  record.ticket = *ticket;
  record.verdict = WorldGenerationComputeAdmissionVerdict::Admitted;
  m_pending.append(record);
  return record;
}

List<WorldGenerationComputeAdmissionRecord> WorldGenerationComputeAdmission::listPending() const {
  return m_pending;
}

size_t WorldGenerationComputeAdmission::stageReadyOpen(WorldGenerationComputeService& service,
    WorldGenerationComputePublishGate& gate, size_t maxRecords) {
  size_t staged = 0;
  size_t i = 0;
  while (i < m_pending.size()) {
    if (maxRecords != 0 && staged >= maxRecords)
      break;
    auto& pending = m_pending[i];
    auto report = gate.stageReady(
        service, pending.ticket, pending.identity, pending.inputFingerprint);
    if (report.verdict == WorldGenerationComputePublishVerdict::NotReady) {
      ++i;
      continue;
    }
    // Staged, stale, unknown, etc. — drop from pending (ticket consumed or gone).
    if (report.verdict == WorldGenerationComputePublishVerdict::Staged)
      ++staged;
    m_pending.eraseAt(i);
  }
  return staged;
}

size_t WorldGenerationComputeAdmission::clearPending() noexcept {
  size_t n = m_pending.size();
  m_pending.clear();
  return n;
}

}
