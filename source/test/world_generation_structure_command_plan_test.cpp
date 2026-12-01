#include "StarWorldGenerationStructureCommandPlan.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {
WorldRegionPartition partition() {
  return WorldRegionPartition(WorldGeometry(Vec2U{128, 128}));
}

WorldGenerationTmxStaticProduct makeStaticProduct() {
  WorldGenerationTmxStaticBlueprint blueprint;
  blueprint.identity.assetKey = "dungeons/md04/map.json";
  blueprint.identity.assetGeneration = 3;
  WorldGenerationTmxStaticLayer layer;
  layer.name = "front";
  layer.width = 2;
  layer.height = 2;
  layer.gids = {1u, 2u, 3u, 4u};
  blueprint.layers = {layer};
  auto product = WorldGenerationTmxStaticProduct::tryBuild(std::move(blueprint));
  EXPECT_TRUE(product.has_value());
  return std::move(*product);
}

WorldGenerationTmxBindingPlan makeBinding(WorldGenerationTmxStaticProduct const& staticProduct) {
  WorldGenerationTmxBindingPlanIdentity identity;
  identity.staticIdentity = staticProduct.identity();
  identity.bindingSeed = 9;
  auto plan = WorldGenerationTmxBindingPlan::tryPlan(identity, staticProduct, {});
  EXPECT_TRUE(plan.has_value());
  return std::move(*plan);
}

WorldGenerationStructureCommandPlanIdentity makeIdentity(WorldGenerationTmxBindingPlan const& binding) {
  WorldGenerationStructureCommandPlanIdentity out;
  out.bindingIdentity = binding.identity();
  out.structureEpoch = 5;
  return out;
}

struct StructureCommandFakeWriter : StructureCommandWriter {
  List<WorldGenerationStructureCommand> applied;
  List<Vec2I> clearedPositions;
  uint32_t clearTileEntityOps = 0;

  void reset() {
    applied.clear();
    clearedPositions.clear();
    clearTileEntityOps = 0;
  }

  bool clearTileEntities(
      Vec2I position,
      List<Vec2I> const& entityReach,
      uint64_t auxiliary,
      String const& label) override {
    ++clearTileEntityOps;
    clearedPositions.append(position);
    for (auto const& p : entityReach)
      clearedPositions.append(p);
    WorldGenerationStructureCommand log;
    log.kind = WorldGenerationStructureCommandKind::ClearTileEntities;
    log.position = position;
    log.auxiliary = auxiliary;
    log.label = label;
    applied.append(std::move(log));
    return true;
  }

  bool applyCommand(WorldGenerationStructureCommand const& command) override {
    if (command.kind == WorldGenerationStructureCommandKind::ClearTileEntities)
      return clearTileEntities(command.position, {}, command.auxiliary, command.label);
    applied.append(command);
    return true;
  }
};

HashMap<Vec2U, uint64_t> makeLiveRevisions(WorldGenerationStructureCommandPlan const& plan) {
  HashMap<Vec2U, uint64_t> live;
  for (auto const& reservation : plan.reservations())
    live[reservation.region] = reservation.expectedRevision;
  return live;
}
}

TEST(WorldGenerationStructureCommandPlanTest, BuildsOrderedCommandsAndFootprint) {
  auto staticProduct = makeStaticProduct();
  auto binding = makeBinding(staticProduct);
  auto identity = makeIdentity(binding);
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {4, 4}, {}, {}, {}, 10, 0, "mat"},
      {WorldGenerationStructureCommandKind::PlaceObject, {5, 4}, {{5, 5}}, {{5, 4}}, {{5, 4}, {6, 4}}, 1, 0, "chest"},
      {WorldGenerationStructureCommandKind::ClearTileEntities, {5, 4}, {{4, 4}, {6, 4}}, {{5, 4}}, {}, 0, 1, "clear"}};
  HashMap<Vec2U, uint64_t> revisions;
  auto region = partition().regionForPosition({4, 4});
  ASSERT_TRUE(region.isValid());
  revisions[*region] = 11;

  auto plan = WorldGenerationStructureCommandPlan::tryPlan(
      identity, binding, drafts, {128, 128}, partition(), revisions);
  ASSERT_TRUE(plan.has_value());
  ASSERT_EQ(3u, plan->commands().size());
  EXPECT_EQ(1u, plan->commands()[0].sequence);
  EXPECT_EQ(WorldGenerationStructureCommandKind::SetForegroundMaterial, plan->commands()[0].kind);
  EXPECT_EQ(WorldGenerationStructureCommandKind::ClearTileEntities, plan->commands()[2].kind);
  EXPECT_FALSE(plan->footprint().empty());
  EXPECT_TRUE(plan->footprint().writeSet.contains(Vec2I(4, 4)));
  EXPECT_TRUE(plan->footprint().entityReach.contains(Vec2I(6, 4)));
  ASSERT_FALSE(plan->reservations().empty());
  EXPECT_EQ(1u, plan->reservations()[0].sequence);
  EXPECT_TRUE(plan->tryConsume(identity, revisions));
}

TEST(WorldGenerationStructureCommandPlanTest, WrapsFootprintAcrossWorldX) {
  auto staticProduct = makeStaticProduct();
  auto binding = makeBinding(staticProduct);
  auto identity = makeIdentity(binding);
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetBackgroundMaterial, {127, 2}, {{128, 2}}, {{128, 2}}, {}, 3, 0, "wrap"}};
  HashMap<Vec2U, uint64_t> revisions;
  auto region = partition().regionForPosition({127, 2});
  ASSERT_TRUE(region.isValid());
  revisions[*region] = 1;
  auto wrappedRegion = partition().regionForPosition({0, 2});
  ASSERT_TRUE(wrappedRegion.isValid());
  revisions[*wrappedRegion] = 1;

  auto plan = WorldGenerationStructureCommandPlan::tryPlan(
      identity, binding, drafts, {128, 128}, partition(), revisions);
  ASSERT_TRUE(plan.has_value());
  EXPECT_TRUE(plan->footprint().writeSet.contains(Vec2I(0, 2)));
  EXPECT_TRUE(plan->footprint().readSet.contains(Vec2I(0, 2)));
}

TEST(WorldGenerationStructureCommandPlanTest, StaleRegionRevisionRefusesConsume) {
  auto staticProduct = makeStaticProduct();
  auto binding = makeBinding(staticProduct);
  auto identity = makeIdentity(binding);
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SpawnNpc, {8, 8}, {}, {}, {{8, 8}}, 0, 0, "npc"}};
  HashMap<Vec2U, uint64_t> revisions;
  auto region = partition().regionForPosition({8, 8});
  ASSERT_TRUE(region.isValid());
  revisions[*region] = 4;
  auto plan = WorldGenerationStructureCommandPlan::tryPlan(
      identity, binding, drafts, {128, 128}, partition(), revisions);
  ASSERT_TRUE(plan.has_value());
  revisions[*region] = 5;
  EXPECT_FALSE(plan->tryConsume(identity, revisions));
  EXPECT_TRUE(plan->active());
}

TEST(WorldGenerationStructureCommandPlanTest, TruncatedFootprintNeverAuthorizesConsume) {
  auto staticProduct = makeStaticProduct();
  auto binding = makeBinding(staticProduct);
  auto identity = makeIdentity(binding);
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::MarkTerrain, {1, 1}, {}, {{1, 1}}, {}, 0, 0, "terrain"}};
  HashMap<Vec2U, uint64_t> revisions;
  auto region = partition().regionForPosition({1, 1});
  ASSERT_TRUE(region.isValid());
  revisions[*region] = 2;
  auto plan = WorldGenerationStructureCommandPlan::tryPlan(
      identity, binding, drafts, {128, 128}, partition(), revisions, true);
  ASSERT_TRUE(plan.has_value());
  EXPECT_TRUE(plan->footprint().truncated);
  EXPECT_FALSE(plan->tryConsume(identity, revisions));
}

TEST(WorldGenerationStructureCommandPlanTest, BindingMismatchRefusesPlan) {
  auto staticProduct = makeStaticProduct();
  auto binding = makeBinding(staticProduct);
  auto identity = makeIdentity(binding);
  identity.bindingIdentity.bindingSeed = 99;
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::AddDrop, {0, 0}, {}, {}, {}, 1, 0, "drop"}};
  EXPECT_FALSE(WorldGenerationStructureCommandPlan::tryPlan(
      identity, binding, drafts, {128, 128}, partition(), {}).has_value());
}

TEST(WorldGenerationStructureCommandPlanTest, DiscardClearsCommandsAndFootprint) {
  auto staticProduct = makeStaticProduct();
  auto binding = makeBinding(staticProduct);
  auto identity = makeIdentity(binding);
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::ConnectWire, {2, 2}, {{2, 3}}, {{2, 2}, {2, 3}}, {}, 0, 0, "wire"}};
  HashMap<Vec2U, uint64_t> revisions;
  auto region = partition().regionForPosition({2, 2});
  ASSERT_TRUE(region.isValid());
  revisions[*region] = 1;
  auto plan = WorldGenerationStructureCommandPlan::tryPlan(
      identity, binding, drafts, {128, 128}, partition(), revisions);
  ASSERT_TRUE(plan.has_value());
  plan->discard();
  EXPECT_FALSE(plan->active());
  EXPECT_TRUE(plan->commands().empty());
  EXPECT_TRUE(plan->footprint().empty());
  EXPECT_TRUE(plan->reservations().empty());
}

TEST(WorldGenerationStructureCommandPlanTest, ApplyDraftClear) {
  auto staticProduct = makeStaticProduct();
  auto binding = makeBinding(staticProduct);
  auto identity = makeIdentity(binding);
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {4, 4}, {}, {}, {}, 10, 0, "mat"},
      {WorldGenerationStructureCommandKind::ClearTileEntities, {5, 4}, {{4, 4}}, {{5, 4}}, {{5, 4}, {6, 4}}, 0, 1, "clear"}};
  HashMap<Vec2U, uint64_t> revisions;
  auto region = partition().regionForPosition({4, 4});
  ASSERT_TRUE(region.isValid());
  revisions[*region] = 11;
  auto regionClear = partition().regionForPosition({5, 4});
  ASSERT_TRUE(regionClear.isValid());
  revisions[*regionClear] = 11;
  auto regionReach = partition().regionForPosition({6, 4});
  ASSERT_TRUE(regionReach.isValid());
  revisions[*regionReach] = 11;

  auto plan = WorldGenerationStructureCommandPlan::tryPlan(
      identity, binding, drafts, {128, 128}, partition(), revisions);
  ASSERT_TRUE(plan.has_value());
  StructureCommandFakeWriter writer;
  auto live = makeLiveRevisions(*plan);
  EXPECT_TRUE(applyStructureCommandPlanToWriter(*plan, writer, identity, live));
  EXPECT_GE(writer.clearTileEntityOps, 1u);
  EXPECT_TRUE(writer.clearedPositions.contains(Vec2I(5, 4)));
  EXPECT_GE(writer.applied.size(), 2u);
}

TEST(WorldGenerationStructureCommandPlanTest, Footprint) {
  auto staticProduct = makeStaticProduct();
  auto binding = makeBinding(staticProduct);
  auto identity = makeIdentity(binding);
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::MarkTerrain, {1, 1}, {}, {{1, 1}}, {}, 0, 0, "terrain"}};
  HashMap<Vec2U, uint64_t> revisions;
  auto region = partition().regionForPosition({1, 1});
  ASSERT_TRUE(region.isValid());
  revisions[*region] = 2;
  auto plan = WorldGenerationStructureCommandPlan::tryPlan(
      identity, binding, drafts, {128, 128}, partition(), revisions, true);
  ASSERT_TRUE(plan.has_value());
  EXPECT_TRUE(plan->footprint().truncated);

  StructureCommandFakeWriter writer;
  auto live = makeLiveRevisions(*plan);
  EXPECT_FALSE(applyStructureCommandPlanToWriter(*plan, writer, identity, live));
  EXPECT_TRUE(writer.applied.empty());
  EXPECT_EQ(0u, writer.clearTileEntityOps);
}

TEST(WorldGenerationStructureCommandPlanTest, Conflict) {
  auto staticProduct = makeStaticProduct();
  auto binding = makeBinding(staticProduct);
  auto identity = makeIdentity(binding);
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SpawnNpc, {8, 8}, {}, {}, {{8, 8}}, 0, 0, "npc"}};
  HashMap<Vec2U, uint64_t> revisions;
  auto region = partition().regionForPosition({8, 8});
  ASSERT_TRUE(region.isValid());
  revisions[*region] = 4;
  auto plan = WorldGenerationStructureCommandPlan::tryPlan(
      identity, binding, drafts, {128, 128}, partition(), revisions);
  ASSERT_TRUE(plan.has_value());

  auto live = makeLiveRevisions(*plan);
  live[*region] = 5;
  StructureCommandFakeWriter writer;
  EXPECT_FALSE(applyStructureCommandPlanToWriter(*plan, writer, identity, live));
  EXPECT_TRUE(writer.applied.empty());
  EXPECT_EQ(0u, writer.clearTileEntityOps);
}

TEST(WorldGenerationStructureCommandPlanTest, tryPlanWriter) {
  auto staticProduct = makeStaticProduct();
  auto binding = makeBinding(staticProduct);
  auto identity = makeIdentity(binding);
  List<WorldGenerationStructureCommandDraft> drafts = {
      {WorldGenerationStructureCommandKind::SetForegroundMaterial, {4, 4}, {}, {}, {}, 10, 0, "mat"},
      {WorldGenerationStructureCommandKind::PlaceObject, {5, 4}, {}, {}, {}, 1, 0, "chest"}};
  HashMap<Vec2U, uint64_t> revisions;
  auto region = partition().regionForPosition({4, 4});
  ASSERT_TRUE(region.isValid());
  revisions[*region] = 11;
  auto regionB = partition().regionForPosition({5, 4});
  ASSERT_TRUE(regionB.isValid());
  revisions[*regionB] = 11;

  auto plan = WorldGenerationStructureCommandPlan::tryPlan(
      identity, binding, drafts, {128, 128}, partition(), revisions);
  ASSERT_TRUE(plan.has_value());

  StructureCommandFakeWriter writer;
  auto live = makeLiveRevisions(*plan);
  EXPECT_TRUE(applyStructureCommandPlanToWriter(*plan, writer, identity, live));
  ASSERT_EQ(2u, writer.applied.size());
  EXPECT_EQ(WorldGenerationStructureCommandKind::SetForegroundMaterial, writer.applied[0].kind);
  EXPECT_EQ(WorldGenerationStructureCommandKind::PlaceObject, writer.applied[1].kind);
  // Shadow consume stays revalidate-only — does not touch FakeWriter further.
  size_t before = writer.applied.size();
  EXPECT_TRUE(plan->tryConsume(identity, live));
  EXPECT_EQ(before, writer.applied.size());
  EXPECT_EQ(0u, writer.clearTileEntityOps);
}
