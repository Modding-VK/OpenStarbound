#pragma once

#include "StarWorldGenerationTmxBindingPlan.hpp"

#include <cstdint>

// A2-MD-03 PLENO · BindingPlan FromSeed vivo probe ≠ sombra selectedIndex.
// Cloud FakeHost: tryPlanFromSeed SeedStable / DifferentSeed / Retry / InvertedPrep.
// DenseUint32 OFF · Programs untouched · tip-docs forbidden.
// Ban: reopen tip-gate PASS_MIN · FromSeed tip material · SEED-STREAM · MD-04+.
// Cites: h0-md03-pleno-probe-glue-sketch · ORDER Liberação TOTAL · GO/MISS H0 A2 residual

namespace Star {

struct WorldGenerationA2Md03VivoFlags {
  static constexpr bool DenseUint32 = false;
  static constexpr bool OpensPrograms = false;
  static constexpr bool RequiresGui = false;
  static constexpr bool MaterializesBrushes = false;
  static constexpr bool ReopensTipGate = false;
};

struct WorldGenerationA2Md03VivoTokens {
  static constexpr char const* Ok = "HARNESS_OK";
  static constexpr char const* ShadowOnly = "BINDINGPLAN_SHADOW_ONLY";
  static constexpr char const* Miss = "HARNESS_MISS";
  static constexpr char const* SkipNoAssets = "HARNESS_SKIP_NO_ASSETS";
  static constexpr char const* Probe = "world_generation_a2_md03_vivo_probe";
};

struct WorldGenerationA2Md03VivoAction {
  unsigned seedStableOk = 0;
  unsigned differentSeedDiverges = 0;
  unsigned retrySameSeedOk = 0;
  unsigned invertedPrepOk = 0;
  unsigned nChoices = 0;
  uint64_t bindingSeed = 0;
  unsigned dense = 0;
  char const* token = WorldGenerationA2Md03VivoTokens::Miss;

  bool aceitaOk() const {
    return seedStableOk >= 1 && differentSeedDiverges >= 1 && retrySameSeedOk >= 1
        && invertedPrepOk >= 1 && nChoices >= 1 && dense == 0
        && token == WorldGenerationA2Md03VivoTokens::Ok
        && !WorldGenerationA2Md03VivoFlags::DenseUint32
        && !WorldGenerationA2Md03VivoFlags::MaterializesBrushes
        && !WorldGenerationA2Md03VivoFlags::ReopensTipGate;
  }
};

class WorldGenerationA2Md03VivoFakeHost {
public:
  static std::optional<WorldGenerationTmxStaticProduct> tryMakeStaticProduct() {
    WorldGenerationTmxStaticBlueprint blueprint;
    blueprint.identity.assetKey = "dungeons/md03/map.json";
    blueprint.identity.assetGeneration = 2;
    WorldGenerationTmxStaticLayer layer;
    layer.name = "front";
    layer.width = 1;
    layer.height = 1;
    layer.gids = {7u};
    blueprint.layers = {layer};
    return WorldGenerationTmxStaticProduct::tryBuild(std::move(blueprint));
  }

  static WorldGenerationTmxBindingPlanIdentity makeIdentity(
      WorldGenerationTmxStaticIdentity staticId, uint64_t bindingSeed = 42) {
    WorldGenerationTmxBindingPlanIdentity out;
    out.staticIdentity = std::move(staticId);
    out.bindingSeed = bindingSeed;
    return out;
  }

  static List<WorldGenerationTmxBindingRequest> makeRngRequests() {
    // selectedIndex garbage on purpose — FromSeed is optionCount-only.
    return {
        {WorldGenerationTmxBindingKind::RandomBrush, {0, 0}, "floor", 3, 99},
        {WorldGenerationTmxBindingKind::NpcBrush, {0, 0}, "guard", 2, 99},
        {WorldGenerationTmxBindingKind::ConnectorPick, {1, 0}, "east", 5, 99}};
  }

  WorldGenerationA2Md03VivoAction runFromSeedFacadeEqFake() {
    WorldGenerationA2Md03VivoAction line;
    line.dense = WorldGenerationA2Md03VivoFlags::DenseUint32 ? 1u : 0u;

    auto staticProduct = tryMakeStaticProduct();
    if (!staticProduct) {
      line.token = WorldGenerationA2Md03VivoTokens::Miss;
      return line;
    }
    auto identity = makeIdentity(staticProduct->identity());
    line.bindingSeed = identity.bindingSeed;
    auto reqs = makeRngRequests();

    auto a = WorldGenerationTmxBindingPlan::tryPlanFromSeed(identity, *staticProduct, reqs);
    auto b = WorldGenerationTmxBindingPlan::tryPlanFromSeed(identity, *staticProduct, reqs);
    if (!a || !b || a->choices() != b->choices() || a->choices().empty()) {
      line.token = WorldGenerationA2Md03VivoTokens::Miss;
      return line;
    }
    line.seedStableOk = 1;
    line.nChoices = (unsigned)a->choices().size();

    auto idB = identity;
    idB.bindingSeed = identity.bindingSeed + 1;
    auto diverged = WorldGenerationTmxBindingPlan::tryPlanFromSeed(idB, *staticProduct, reqs);
    if (!diverged || diverged->choices() == a->choices()) {
      line.token = WorldGenerationA2Md03VivoTokens::Miss;
      return line;
    }
    line.differentSeedDiverges = 1;

    a->discard();
    auto retry = WorldGenerationTmxBindingPlan::tryPlanFromSeed(identity, *staticProduct, reqs);
    auto again = WorldGenerationTmxBindingPlan::tryPlanFromSeed(identity, *staticProduct, reqs);
    if (!retry || !again || retry->choices() != again->choices()) {
      line.token = WorldGenerationA2Md03VivoTokens::Miss;
      return line;
    }
    line.retrySameSeedOk = 1;

    auto inverted = reqs;
    inverted.reverse();
    for (auto& request : inverted)
      request.selectedIndex = 0;
    auto inv = WorldGenerationTmxBindingPlan::tryPlanFromSeed(identity, *staticProduct, inverted);
    if (!inv || inv->choices() != retry->choices()) {
      line.token = WorldGenerationA2Md03VivoTokens::Miss;
      return line;
    }
    line.invertedPrepOk = 1;
    line.token = WorldGenerationA2Md03VivoTokens::Ok;
    return line;
  }
};

}
