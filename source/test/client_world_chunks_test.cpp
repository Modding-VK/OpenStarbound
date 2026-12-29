#include "StarClientContext.hpp"
#include "StarEncode.hpp"
#include "StarFile.hpp"
#include "StarFileSizeLimit.hpp"
#include "StarLogging.hpp"
#include "StarPlayerStorage.hpp"
#include "StarRandom.hpp"
#include "StarRoot.hpp"
#include "StarServerClientContext.hpp"
#include "StarThread.hpp"
#include "StarWorldFileRecovery.hpp"
#include "StarWorldGenerationTestDirectory.hpp"
#include "StarWorldStorage.hpp"

#include "gtest/gtest.h"

#ifdef STAR_SYSTEM_FAMILY_UNIX
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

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

// Same steps and error handling as WorldServerThread::readChunks.
WorldChunks protectedRead(WorldStorage& storage) {
  try {
    storage.setWorldMetadata(fixtureMetadata());
    return storage.readChunks();
  } catch (std::exception const&) {
    return {};
  }
}

// A real world storage without a WorldServer. It never loads a sector.
struct FailingWorld {
  Star::Test::GenerationTestDirectory directory;
  shared_ptr<FailingFile> file = make_shared<FailingFile>(File::relativeTo(directory.path(), "live.world"));
  WorldStorage storage{Vec2U(64, 64), file, nullptr};
  WorldChunks healthyChunks = storage.readChunks();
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

  explicit FixtureRoot(Maybe<String> runtimeConfigFile = {}) {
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
    settings.runtimeConfigFile = std::move(runtimeConfigFile);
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

  // Opens the stored ship as the server does and builds a new one if it fails.
  Maybe<String> openShip(ServerClientContext& server, WorldChunks const& newShip, function<void()> open) {
    auto keptAs = openWorldOrKeepChunks(serverShipFile(), server.shipChunks(), std::move(open));
    if (keptAs)
      server.updateShipChunks(newShip);
    return keptAs;
  }

  String serverShipFile() const {
    return File::relativeTo(directory.path(), "uuid.shipworld");
  }
  WorldChunks readCopy(String const& name) const {
    return WorldStorage::getWorldChunksFromFile(File::relativeTo(directory.path(), name));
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
  auto read = protectedRead(world.storage);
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
  auto read = protectedRead(world.storage);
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

// A ship is loaded into a temporary file and nothing is committed until its
// first sync. A failure before that rolls everything back, but the storage used
// to stay readable and return only what was written afterwards.
TEST_F(ClientWorldChunksTest, ReadAfterAStorageFailureKeepsTheShipFile) {
  auto complete = withSectors(world.healthyChunks, 0, 168);
  ASSERT_EQ(complete.size(), 169u);
  auto server = makeServer(complete);
  WorldStorage::applyWorldChunksUpdateToFile(shipFile(), complete);

  WorldStorage ship(complete, nullptr);
  EXPECT_EQ(ship.readChunks(), complete);
  ship.queueSectorActivation({0, 0});
  ship.queueSectorActivation({1, 0});
  EXPECT_THROW(ship.generateQueue({}, 1.0, [](auto, auto) -> bool { throw StarException("fixture failure"); }),
      WorldStorageException);

  EXPECT_TRUE(protectedRead(ship).empty());
  server.updateShipChunks(protectedRead(ship));

  // The failure is over, but the entries it rolled back are still missing.
  EXPECT_NO_THROW(ship.sync());
  EXPECT_THROW(ship.readChunks(), WorldStorageException);
  EXPECT_NO_THROW(ship.unloadAll(true));
  server.updateShipChunks(protectedRead(ship));
  sendUpdate(server);

  EXPECT_EQ(server.shipChunks(), complete);
  EXPECT_EQ(WorldStorage::getWorldChunksFromFile(shipFile()), complete);

  // The server opens the ship again from the kept entries.
  WorldStorage reopened(server.shipChunks(), nullptr);
  EXPECT_EQ(reopened.readChunks(), complete);
}

// Closing a database with enough free space also compacts it. If that failed,
// the database stayed open and the next read was not refused.
TEST_F(ClientWorldChunksTest, ReadAfterAFailedCompactionIsRefused) {
  auto complete = withSectors(world.healthyChunks, 0, 168);
  auto file = make_shared<FailingFile>(File::relativeTo(directory.path(), "fragmented.world"));
  auto bytes = WorldStorage::worldChunksToBytes(complete);
  file->writeFull(bytes.ptr(), bytes.size());

  auto storage = make_unique<WorldStorage>(file, nullptr);
  storage->setWorldMetadata(VersionedJson{"WorldMetadata", 1, JsonObject{{"fixture", hexEncode(Random::randBytes(400000))}}});
  storage->sync();
  storage->setWorldMetadata(fixtureMetadata());
  storage->sync();
  auto committed = storage->readChunks();
  ASSERT_EQ(committed.size(), complete.size());

  storage->setWorldMetadata(fixtureMetadata());
  file->failing = true;
  EXPECT_THROW(storage->sync(), WorldStorageException);
  file->failing = false;
  EXPECT_THROW(storage->readChunks(), WorldStorageException);

  // What was committed before the failure is still in the file.
  file->failing = true;
  storage.reset();
  file->failing = false;
  file->seek(0);
  WorldStorage reopened(file, nullptr);
  EXPECT_EQ(reopened.readChunks(), committed);
}

// A server must not stop because one world cannot be written while it closes.
TEST_F(ClientWorldChunksTest, FailedWriteWhileClosingDoesNotEndTheProcess) {
  auto committed = world.storage.readChunks();
  auto file = make_shared<FailingFile>(File::relativeTo(directory.path(), "closing.world"));
  auto storage = make_unique<WorldStorage>(Vec2U(64, 64), file, nullptr);
  storage->setWorldMetadata(fixtureMetadata());
  file->failing = true;
  storage.reset();
  file->failing = false;
  file->seek(0);
  EXPECT_EQ(WorldStorage(file, nullptr).readChunks(), committed);
}

#ifdef STAR_SYSTEM_FAMILY_UNIX
TEST_F(ClientWorldChunksTest, FailuresWhileClosingWithAFullLogDiskDoNotEndTheProcess) {
  auto logFile = File::relativeTo(directory.path(), "full.log");
  auto log = make_shared<FileLogSink>(logFile, LogLevel::Error, true);
  Logger::addSink(log);
  auto file = make_shared<FailingFile>(File::relativeTo(directory.path(), "closing.world"));
  auto storage = make_unique<WorldStorage>(Vec2U(64, 64), file, nullptr);
  auto players = make_unique<PlayerStorage>(File::relativeTo(directory.path(), "players"));
  storage->setWorldMetadata(fixtureMetadata());
  file->failing = true;
  {
    Star::Test::FileSizeLimit limit(0);
    ASSERT_TRUE(limit.active());
    storage.reset();
    players.reset();
  }
  EXPECT_EQ(File::fileSize(logFile), 0);
  Logger::removeSink(log);
}

// The first write of the settings blocks here until the test reads it, like on a
// slow disk or while another program holds the file.
TEST(RootConfigurationTest, SettingsCanBeUsedWhileTheyAreSaved) {
  FixtureRoot fixture(String("fixture.config"));
  auto pipe = File::relativeTo(fixture.storage.path(), "fixture.config.new");
  ASSERT_EQ(mkfifo(pipe.utf8Ptr(), 0600), 0);
  fixture.root->configuration()->set("marker", 1);

  std::atomic<bool> used{false};
  auto user = Thread::invoke("fixtureUser", [&]() {
    // Longer than the time between two rounds of the maintenance thread.
    for (unsigned i = 0; i < 70; ++i) {
      Thread::sleep(100);
      fixture.root->configuration()->set("marker", i + 2);
    }
    used = true;
  });
  for (unsigned i = 0; i < 100 && !used; ++i)
    Thread::sleep(100);
  EXPECT_TRUE(used);

  int reader = ::open(pipe.utf8Ptr(), O_RDONLY);
  ASSERT_GE(reader, 0);
  std::string text;
  char buffer[1024];
  for (ssize_t size; (size = ::read(reader, buffer, sizeof(buffer))) > 0;)
    text.append(buffer, size);
  ::close(reader);
  user.finish();
  EXPECT_LT(Json::parseJson(text).getInt("marker"), 71);

  // The later settings are saved after the ones that were on their way.
  fixture.root.reset();
  auto saved = File::readFileString(File::relativeTo(fixture.storage.path(), "fixture.config"));
  EXPECT_EQ(Json::parseJson(saved).getInt("marker"), 71);
}

// The maintenance thread saves changed settings every few seconds.
TEST(RootConfigurationTest, SettingsThatCannotBeSavedAreTriedAgainAndDoNotEndTheProcess) {
  class SaveErrors : public LogSink {
  public:
    void log(char const* message, LogLevel level) override {
      if (level == LogLevel::Error && String(message).contains("Could not save the configuration"))
        ++count;
    }
    std::atomic<unsigned> count{0};
  };
  auto errors = make_shared<SaveErrors>();
  Logger::addSink(errors);
  auto waitFor = [](function<bool()> condition) {
    for (unsigned i = 0; i < 600 && !condition(); ++i)
      Thread::sleep(50);
    return condition();
  };

  {
    FixtureRoot fixture(String("fixture.config"));
    auto file = File::relativeTo(fixture.storage.path(), "fixture.config");
    auto saved = [&]() -> Json {
      return File::isFile(file) ? Json::parseJson(File::readFileString(file)).get("marker", {}) : Json();
    };
    {
      Star::Test::FileSizeLimit limit(0);
      ASSERT_TRUE(limit.active());
      fixture.root->configuration()->set("marker", 1);
      EXPECT_TRUE(waitFor([&]() { return errors->count > 0; }));
      fixture.root->reload();
      EXPECT_EQ(fixture.root->configuration()->get("marker", {}), Json(1));
    }
    EXPECT_TRUE(waitFor([&]() { return saved() == Json(1); }));

    Star::Test::FileSizeLimit limit(0);
    ASSERT_TRUE(limit.active());
    fixture.root->configuration()->set("marker", 2);
    auto before = errors->count.load();
    fixture.root.reset();
    EXPECT_GT(errors->count, before);
  }
  Logger::removeSink(errors);
}
#endif

TEST_F(ClientWorldChunksTest, ShipThatOpensOnTheSecondTryIsNotReplaced) {
  auto server = makeServer(stored);
  WorldStorage::applyWorldChunksUpdateToFile(shipFile(), stored);
  unsigned attempts = 0;
  auto keptAs = openShip(server, world.healthyChunks, [&]() {
    if (++attempts == 1)
      throw IOException("fixture disk is busy");
  });
  sendUpdate(server);

  EXPECT_FALSE(keptAs);
  EXPECT_EQ(attempts, 2u);
  EXPECT_TRUE(failedWorldCopies(serverShipFile()).empty());
  EXPECT_EQ(WorldStorage::getWorldChunksFromFile(shipFile()), stored);
}

// The new ship removes the entries of the old one from the client's file.
TEST_F(ClientWorldChunksTest, ShipThatDoesNotOpenIsKeptBeforeItIsReplaced) {
  auto complete = withSectors(world.healthyChunks, 0, 168);
  ASSERT_EQ(complete.size(), 169u);
  auto server = makeServer(complete);
  WorldStorage::applyWorldChunksUpdateToFile(shipFile(), complete);

  auto keptAs = openShip(server, world.healthyChunks, [] { throw StarException("fixture failure"); });
  sendUpdate(server);

  ASSERT_TRUE(keptAs);
  EXPECT_TRUE(keptAs->beginsWith("uuid.shipworld.") && keptAs->endsWith(".fail"));
  EXPECT_EQ(WorldStorage::getWorldChunksFromFile(shipFile()).size(), 1u);
  EXPECT_EQ(readCopy(*keptAs), complete);
  WorldStorage reopened(readCopy(*keptAs), nullptr);
  EXPECT_EQ(reopened.readChunks(), complete);
}

TEST_F(ClientWorldChunksTest, ShipThatCannotBeKeptIsNotReplaced) {
  auto missing = File::relativeTo(File::relativeTo(directory.path(), "missing"), "uuid.shipworld");
  EXPECT_THROW(openWorldOrKeepChunks(missing, stored, [] { throw StarException("fixture failure"); }), WorldStorageException);
}

// A mod can make every session fail. The first ship is the one worth having.
TEST_F(ClientWorldChunksTest, RepeatedFailuresKeepTheFirstShip) {
  auto played = withSectors(world.healthyChunks, 0, 168);
  auto server = makeServer(played);
  auto first = openShip(server, withSectors(world.healthyChunks, 0, 1), [] { throw StarException("fixture failure"); });
  ASSERT_TRUE(first);

  // Later this player owns a second large ship, which also fails once.
  auto second = withSectors(world.healthyChunks, 60, 120);
  Maybe<String> secondCopy, last;
  for (uint8_t i = 0; i < 20; ++i) {
    if (i == 5)
      server.updateShipChunks(second);
    last = keepFailedWorldChunks(serverShipFile(), server.shipChunks());
    server.updateShipChunks(withSectors(world.healthyChunks, i + 1, 2));
    if (i == 5)
      secondCopy = last;
  }

  auto copies = failedWorldCopies(serverShipFile());
  EXPECT_EQ(copies.size(), MaxFailedWorldCopies);
  EXPECT_EQ(copies.first(), *first);
  EXPECT_EQ(copies.last(), *last);
  EXPECT_TRUE(copies.contains(*secondCopy));
  EXPECT_EQ(readCopy(*first), played);
  EXPECT_EQ(readCopy(*secondCopy), second);
}

// The new ship may fail too, so nothing reaches the client and the next session
// starts with the same ship.
TEST_F(ClientWorldChunksTest, TheSameShipIsKeptOnlyOnce) {
  auto first = keepFailedWorldChunks(serverShipFile(), stored);
  for (unsigned session = 0; session < 10; ++session)
    EXPECT_EQ(keepFailedWorldChunks(serverShipFile(), stored), first);
  EXPECT_EQ(failedWorldCopies(serverShipFile()), StringList{first});
}

// An entity that fails to start does so when its sector loads. By then the ship
// is open, so the owner is disconnected but nothing is replaced.
TEST_F(ClientWorldChunksTest, FailureAfterOpeningInEverySessionKeepsTheShipFile) {
  WorldStorage::applyWorldChunksUpdateToFile(shipFile(), stored);
  for (unsigned session = 0; session < 5; ++session) {
    auto server = makeServer(loadWorldFileOrKeep(shipFile()).chunks);
    unique_ptr<WorldStorage> ship;
    EXPECT_FALSE(openShip(server, world.healthyChunks, [&]() { ship = make_unique<WorldStorage>(server.shipChunks(), nullptr); }));
    server.updateShipChunks(ship->readChunks());
    ship->queueSectorActivation({0, 0});
    ship->queueSectorActivation({1, 0});
    EXPECT_THROW(ship->generateQueue({}, 1.0, [](auto, auto) -> bool { throw StarException("fixture failure"); }),
        WorldStorageException);
    server.updateShipChunks(protectedRead(*ship));
    sendUpdate(server);
  }
  EXPECT_TRUE(failedWorldCopies(shipFile()).empty());
  EXPECT_TRUE(failedWorldCopies(serverShipFile()).empty());
  EXPECT_EQ(WorldStorage::getWorldChunksFromFile(shipFile()), stored);
}

TEST_F(ClientWorldChunksTest, UnreadableFileIsRenamedAndNotDeleted) {
  WorldStorage::applyWorldChunksUpdateToFile(shipFile(), stored);
  auto damaged = File::readFile(shipFile());
  damaged[0] = 'X';
  File::writeFile(damaged, shipFile());

  auto loaded = loadWorldFileOrKeep(shipFile());
  EXPECT_TRUE(loaded.chunks.empty());
  ASSERT_TRUE(loaded.keptAs);
  EXPECT_FALSE(File::exists(shipFile()));

  // Neither a new ship nor the backup rotation of the player files touches it.
  for (unsigned i = 0; i < 5; ++i) {
    WorldStorage::applyWorldChunksUpdateToFile(shipFile(), withSectors(world.healthyChunks, i, 2));
    File::backupFileInSequence(shipFile(), 3, ".bak");
  }
  EXPECT_EQ(File::readFile(File::relativeTo(directory.path(), *loaded.keptAs)), damaged);
  EXPECT_EQ(failedWorldCopies(shipFile()), StringList{*loaded.keptAs});
}

TEST_F(ClientWorldChunksTest, FileThatBecomesReadableIsNotRenamed) {
  File::writeFile(String("another program is writing this file"), shipFile());
  auto complete = File::relativeTo(directory.path(), "complete");
  WorldStorage::applyWorldChunksUpdateToFile(complete, stored);
  auto writer = Thread::invoke("fixtureWriter", [&]() {
    Thread::sleep(50);
    File::rename(complete, shipFile());
  });

  auto loaded = loadWorldFileOrKeep(shipFile());
  writer.finish();
  EXPECT_FALSE(loaded.keptAs);
  EXPECT_EQ(loaded.chunks, stored);
}

TEST_F(ClientWorldChunksTest, FileThatCannotBeRenamedIsReportedAndLeftAlone) {
  // The file can be created, but there is no room for the suffix of a copy.
#ifdef STAR_SYSTEM_WINDOWS
  // The whole path is limited to 259 characters, and the suffix takes 19.
  size_t const limit = 250;
  size_t used = File::relativeTo(directory.path(), ".world").size();
  ASSERT_LT(used, limit);
  String name('a', limit - used);
#else
  String name('a', 240);
#endif
  auto file = File::relativeTo(directory.path(), name + ".world");
  String const damaged = "not a world";
  File::writeFile(damaged, file);
  EXPECT_THROW(loadWorldFileOrKeep(file), WorldStorageException);
  EXPECT_EQ(File::readFileString(file), damaged);
}

TEST_F(ClientWorldChunksTest, MissingAndEmptyFilesAreNotKept) {
  EXPECT_TRUE(loadWorldFileOrKeep(shipFile()).chunks.empty());
  File::writeFile(String(), shipFile());
  auto loaded = loadWorldFileOrKeep(shipFile());
  EXPECT_TRUE(loaded.chunks.empty());
  EXPECT_FALSE(loaded.keptAs);
  EXPECT_TRUE(failedWorldCopies(shipFile()).empty());
  WorldStorage::applyWorldChunksUpdateToFile(shipFile(), stored);
  EXPECT_EQ(WorldStorage::getWorldChunksFromFile(shipFile()), stored);
}

TEST_F(ClientWorldChunksTest, OtherFilesAreNotTreatedAsCopies) {
  for (auto name : {"uuid.shipworld.fail", "uuid.shipworld..fail", "uuid.shipworld.old.fail", "uuid.shipworld.12.fail.new",
           "uuid.shipworld.bak1", "other.shipworld.12.fail", "uuid.shipworld.12.fail"})
    File::writeFile(String("fixture"), File::relativeTo(directory.path(), name));
  EXPECT_EQ(failedWorldCopies(serverShipFile()), StringList{"uuid.shipworld.12.fail"});
}
