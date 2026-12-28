#include "StarClientContext.hpp"
#include "StarEncode.hpp"
#include "StarFile.hpp"
#include "StarLogging.hpp"
#include "StarRandom.hpp"
#include "StarRoot.hpp"
#include "StarServerClientContext.hpp"
#include "StarWorldGenerationTestDirectory.hpp"
#include "StarWorldStorage.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

String const CustomWorldName = "fixture";

// File that stops accepting data on request, like on a broken disk.
class FailingFile : public File {
public:
  explicit FailingFile(String const& path) : File(path) {
    open(IOMode::ReadWrite | IOMode::Truncate);
  }

  bool failing = false;

  void resize(StreamOffset newSize) override {
    if (newSize > size())
      check();
    File::resize(newSize);
  }
  size_t write(char const* data, size_t len) override {
    check();
    return File::write(data, len);
  }
  size_t writeAbsolute(StreamOffset position, char const* data, size_t len) override {
    check();
    return File::writeAbsolute(position, data, len);
  }

private:
  void check() const {
    if (failing)
      throw IOException("fixture write failure");
  }
};

// Large enough that storing it needs new blocks, like real world metadata.
VersionedJson fixtureMetadata() {
  return VersionedJson{"WorldMetadata", 1, JsonObject{{"fixture", hexEncode(Random::randBytes(8192))}}};
}

class CountingSink : public LogSink {
public:
  void log(char const* message, LogLevel level) override {
    if (level == LogLevel::Error && String(message).contains("Ignoring empty"))
      ++ignoredUpdates;
  }

  unsigned ignoredUpdates = 0;
};

// A real world storage without a WorldServer. It never loads a sector.
struct FailingWorld {
  Star::Test::GenerationTestDirectory directory;
  shared_ptr<FailingFile> file = make_shared<FailingFile>(File::relativeTo(directory.path(), "live.world"));
  WorldStorage storage{Vec2U(64, 64), file, nullptr};
  WorldChunks healthyChunks = storage.readChunks();

  // Same steps and error handling as WorldServerThread::readChunks.
  WorldChunks protectedRead() {
    try {
      storage.setWorldMetadata(fixtureMetadata());
      return storage.readChunks();
    } catch (std::exception const&) {
      return {};
    }
  }
};

ByteArray sectorKey(uint8_t index) {
  char key[5] = {1, 0, (char)index, 0, 0};
  return ByteArray(key, sizeof(key));
}

WorldChunks withSectors(WorldChunks chunks, uint8_t first, uint8_t count) {
  for (unsigned i = first; i < (unsigned)first + count; ++i)
    chunks[sectorKey(i)] = ByteArray(200, (char)i);
  return chunks;
}

// WorldStorage reads its configuration from the Root. These first-party files
// are enough for it, so no installed game assets are needed.
struct FixtureRoot {
  Star::Test::GenerationTestDirectory assets;
  Star::Test::GenerationTestDirectory storage;
  std::unique_ptr<Root> root;

  FixtureRoot() {
    assets.write("_metadata", "{\"name\":\"client-world-chunks-fixture\"}");
    assets.write("preload.config", "[]");
    assets.write("client.config", "{\"defaultFootstepSound\":\"\"}");
    assets.write("metamaterials.config", "[]");
    assets.write("worldstorage.config",
        "{\"sectorTimeToLive\":[60,60],\"generationQueueTimeToLive\":60,\"forceUnloadTries\":1}");
    Root::Settings settings{};
    settings.assetsSettings.assetTimeToLive = 60.0f;
    settings.assetsSettings.workerPoolSize = 0;
    settings.assetSources = {assets.path()};
    settings.storageDirectory = storage.path();
    settings.defaultConfiguration = JsonObject{
        {"configurationVersion", 1}, {"safe", JsonObject{{"allowRemoteAssets", false}}}};
    settings.logLevel = LogLevel::Error;
    settings.quiet = true;
    settings.includeUGC = false;
    root = std::make_unique<Root>(settings);
  }
};

class ClientWorldChunksTest : public testing::Test {
protected:
  FixtureRoot root;
  Star::Test::GenerationTestDirectory directory;
  shared_ptr<CountingSink> sink = make_shared<CountingSink>();
  Uuid uuid;
  ClientContext client{Uuid(), uuid, uuid};
  FailingWorld world;
  // 84 entries: the metadata of the real storage and 83 sectors.
  WorldChunks stored = withSectors(world.healthyChunks, 0, 83);

  void SetUp() override {
    ASSERT_EQ(world.healthyChunks.size(), 1u);
    ASSERT_EQ(stored.size(), 84u);
    Logger::addSink(sink);
  }
  void TearDown() override {
    Logger::removeSink(sink);
  }

  ServerClientContext makeServer(WorldChunks shipChunks) const {
    return ServerClientContext(1, {}, NetCompatibilityRules(), uuid, "player", "human", false, std::move(shipChunks), "");
  }

  String shipFile() const {
    return File::relativeTo(directory.path(), "player.shipworld");
  }
  String customWorldFile() const {
    return File::relativeTo(directory.path(), "fixture.world");
  }

  // Sends the server update through the client and saves it as UniverseClient does.
  void sendUpdate(ServerClientContext& server) {
    client.readUpdate(server.writeUpdate(), NetCompatibilityRules());
    WorldStorage::applyWorldChunksUpdateToFile(shipFile(), client.newShipUpdates());
    for (auto const& p : client.newCustomWorldUpdates()) {
      EXPECT_EQ(p.first, CustomWorldName);
      WorldStorage::applyWorldChunksUpdateToFile(customWorldFile(), p.second);
    }
  }
};

}

TEST_F(ClientWorldChunksTest, FailedShipReadKeepsTheShipFile) {
  auto server = makeServer(stored);
  WorldStorage::applyWorldChunksUpdateToFile(shipFile(), stored);

  world.file->failing = true;
  auto read = world.protectedRead();
  world.file->failing = false;
  ASSERT_TRUE(read.empty());
  server.updateShipChunks(read);
  sendUpdate(server);

  EXPECT_EQ(server.shipChunks(), stored);
  EXPECT_EQ(WorldStorage::getWorldChunksFromFile(shipFile()), stored);
}

TEST_F(ClientWorldChunksTest, FailedCustomWorldReadKeepsTheWorldFile) {
  auto server = makeServer({});
  server.customWorldReceived(CustomWorldName, stored);
  WorldStorage::applyWorldChunksUpdateToFile(customWorldFile(), stored);

  world.file->failing = true;
  auto read = world.protectedRead();
  world.file->failing = false;
  ASSERT_TRUE(read.empty());
  server.updateCustomWorldChunks(CustomWorldName, read);
  sendUpdate(server);

  EXPECT_EQ(*server.customWorldChunks(CustomWorldName), stored);
  EXPECT_EQ(WorldStorage::getWorldChunksFromFile(customWorldFile()), stored);
}

TEST_F(ClientWorldChunksTest, FailedReadKeepsAnUpdateThatWasNotSentYet) {
  auto server = makeServer({});
  server.updateShipChunks(stored);
  server.updateShipChunks({});
  server.updateCustomWorldChunks(CustomWorldName, stored);
  server.updateCustomWorldChunks(CustomWorldName, {});
  sendUpdate(server);

  EXPECT_EQ(WorldStorage::getWorldChunksFromFile(shipFile()), stored);
  EXPECT_EQ(WorldStorage::getWorldChunksFromFile(customWorldFile()), stored);
}

// A ship that cannot be loaded is rebuilt, and entries that only the old ship
// had must still be removed. This also covers a good read after a failed one.
TEST_F(ClientWorldChunksTest, RebuiltWorldStillReplacesTheOldEntries) {
  auto server = makeServer(stored);
  server.customWorldReceived(CustomWorldName, stored);
  WorldStorage::applyWorldChunksUpdateToFile(shipFile(), stored);
  WorldStorage::applyWorldChunksUpdateToFile(customWorldFile(), stored);
  auto rebuilt = withSectors(world.healthyChunks, 80, 10);

  server.updateShipChunks({});
  server.updateCustomWorldChunks(CustomWorldName, {});
  server.updateShipChunks(rebuilt);
  server.updateCustomWorldChunks(CustomWorldName, rebuilt);
  sendUpdate(server);

  EXPECT_EQ(server.shipChunks(), rebuilt);
  EXPECT_EQ(WorldStorage::getWorldChunksFromFile(shipFile()), rebuilt);
  EXPECT_EQ(WorldStorage::getWorldChunksFromFile(customWorldFile()), rebuilt);
}

// The client answers with no chunks when the custom world does not exist yet.
TEST_F(ClientWorldChunksTest, NewWorldsStartEmptyWithoutAReport) {
  auto server = makeServer({});
  server.customWorldReceived(CustomWorldName, {});
  server.updateShipChunks({});
  server.updateCustomWorldChunks(CustomWorldName, {});
  EXPECT_EQ(sink->ignoredUpdates, 0u);

  server.updateShipChunks(stored);
  server.updateCustomWorldChunks(CustomWorldName, stored);
  sendUpdate(server);
  EXPECT_EQ(WorldStorage::getWorldChunksFromFile(shipFile()), stored);
  EXPECT_EQ(WorldStorage::getWorldChunksFromFile(customWorldFile()), stored);
}

TEST_F(ClientWorldChunksTest, RepeatedFailuresAreReportedOnceUntilAGoodRead) {
  auto server = makeServer(stored);
  for (unsigned i = 0; i < 3; ++i)
    server.updateShipChunks({});
  EXPECT_EQ(sink->ignoredUpdates, 1u);

  server.customWorldReceived(CustomWorldName, stored);
  for (unsigned i = 0; i < 3; ++i)
    server.updateCustomWorldChunks(CustomWorldName, {});
  EXPECT_EQ(sink->ignoredUpdates, 2u);

  server.updateShipChunks(stored);
  server.updateShipChunks({});
  server.updateCustomWorldChunks(CustomWorldName, stored);
  server.updateCustomWorldChunks(CustomWorldName, {});
  EXPECT_EQ(sink->ignoredUpdates, 4u);
}
