#include "StarFile.hpp"
#include "StarNetPackets.hpp"
#include "StarRoot.hpp"
#include "StarServerClientContext.hpp"
#include "StarStatistics.hpp"
#include "StarTestLockedFile.hpp"
#include "StarThread.hpp"
#include "StarTime.hpp"
#include "StarUniverseClient.hpp"
#include "StarUniverseServer.hpp"
#include "StarVersioningDatabase.hpp"
#include "StarWorldGenerationTestDirectory.hpp"

#include "gtest/gtest.h"

using namespace Star;
using Star::Test::LockedFile;

// A state file that another program has open for a moment must not be replaced
// by a new one. A damaged one must not stop the player. These tests run a real
// server and client with first-party assets, and only use what exists since
// before this rule, so they can also run on older code.

namespace {

Vec3I const ShipSystem = {1, 2, 3};
double const StoredTime = 5000.0;

class StateFileTest : public testing::Test {
protected:
  Star::Test::GenerationTestDirectory assets;
  Star::Test::GenerationTestDirectory storage;
  Star::Test::GenerationTestDirectory universe;
  std::unique_ptr<Root> root;
  Uuid playerUuid;

  StateFileTest() {
    writeAsset("_metadata", R"({"name":"state-file-fixture"})");
    writeAsset("preload.config", "[]");
    writeAsset("client.config", R"({"defaultFootstepSound":"","playerWarpDelay":1,"playerReviveTime":1,"serverDisconnectTimeout":100})");
    writeAsset("metamaterials.config", "[]");
    writeAsset("universeflags.config", "{}");
    writeAsset("instance_worlds.config", "{}");
    writeAsset("versioning.config", R"({"UniverseSettings":1,"UniverseClientSettings":1,"TempWorldIndex":1,"ClientContext":1,"System":1,"CelestialChunk":1})");
    writeAsset("versioning/subVersioning.config", "{}");
    writeAsset("universe_server.config", R"({
        "mainWakeupInterval":5, "maxPendingConnections":5, "clientWaitLimit":5000, "connectionTimeout":5000,
        "serverAssetsMismatchMessage":"", "clientAssetsMismatchMessage":"", "passwordSaltLength":8,
        "clockUpdatePacketInterval":500, "queuedFlightWaitTime":1, "clearBrokenWorldsInterval":10000,
        "universeStorageInterval":60000, "defaultWorldCoordinate":"", "introInstance":{},
        "luaGcPause":1.2, "luaGcStepMultiplier":1.2, "workerPoolThreads":2, "speciesShips":{},
        "commandProcessorScripts":[], "scriptContexts":{}})");
    writeAsset("celestial.config", R"({
        "planetOrbitalLevels":1, "satelliteOrbitalLevels":1, "chunkSize":10, "xyCoordRange":[-100,100], "zCoordRange":[3,4],
        "systemProbability":1, "constellationProbability":0, "constellationLineCountRange":[1,1], "constellationMaxTries":1,
        "maximumConstellationLineLength":1, "minimumConstellationLineLength":1, "minimumConstellationMagnitude":1,
        "minimumConstellationLineCloseness":1, "systemTypes":{"fixture":{"baseParameters":{"magnitude":0}}}, "systemTypePerlin":{"type":"perlin","seed":1}, "systemTypeBins":[[-1000,"fixture"]],
        "planetaryTypes":{}, "satelliteTypes":{}, "commitInterval":60})");
    writeAsset("celestial/names.config", R"({"planetarySuffixes":[],"satelliteSuffixes":[],"systemPrefixNames":[[1,"a"]],"systemNames":[[1,"b"]],"systemSuffixNames":[[1,"c"]]})");
    writeAsset("systemworld.config", R"({
        "starGravitationalConstant":1, "planetGravitationalConstant":1, "planetSizes":[], "emptyOrbitSize":1, "unvisitablePlanetSize":1,
        "floatingDungeonWorldSizes":{}, "starSize":1, "planetaryOrbitPadding":[1,1], "satelliteOrbitPadding":[1,1], "arrivalRange":[1,2],
        "objectSpawnPadding":1, "clientObjectSpawnPadding":1, "objectSpawnInterval":[1000000,1000001], "objectSpawnCycle":1,
        "minObjectOrbitTime":1, "asteroidBeamDistance":1, "emptySkyParameters":null, "clientShip":{"speed":1,"orbitDistance":1,"departTime":1,"spaceDepartTime":1},
        "initialObjectPools":[[1,[0,[]]]], "objectSpawnPool":[]})");

    Root::Settings settings{};
    settings.assetsSettings.assetTimeToLive = 60.0f;
    settings.assetsSettings.workerPoolSize = 0;
    settings.assetSources = {assets.path()};
    settings.storageDirectory = storage.path();
    settings.defaultConfiguration = JsonObject{{"configurationVersion", 1}, {"safe", JsonObject{{"allowRemoteAssets", false}}},
        {"clearUniverseFiles", false}, {"maxPlayers", 8}, {"maxTeamSize", 4}, {"connectionSettings", JsonObject{}}, {"serverOverrideAssetsDigest", {}}};
    settings.logLevel = LogLevel::Error;
    settings.quiet = true;
    settings.includeUGC = false;
    root = std::make_unique<Root>(settings);
  }

  void writeAsset(String const& name, String const& data) const {
    String path = File::relativeTo(assets.path(), name);
    if (!File::isDirectory(File::dirName(path)))
      File::makeDirectory(File::dirName(path));
    File::writeFile(data, path);
  }

  String file(String const& name) const {
    return File::relativeTo(universe.path(), name);
  }
  void store(String const& name, String const& identifier, Json const& content) const {
    VersionedJson::writeFile(root->versioningDatabase()->makeCurrentVersionedJson(identifier, content), file(name));
  }
  Json stored(String const& name) const {
    return VersionedJson::readFile(file(name)).content;
  }
  void damage(String const& name) const {
    File::writeFile(String("not a versioned json"), file(name));
  }
  // The names of the copies that were kept of this file.
  StringList keptCopies(String const& name) const {
    StringList copies;
    for (auto const& entry : File::dirList(universe.path())) {
      if (entry.first.beginsWith(name + ".") && entry.first.endsWith(".fail"))
        copies.append(entry.first);
    }
    return copies;
  }

  unique_ptr<UniverseServer> makeServer() const {
    return make_unique<UniverseServer>(universe.path(), true);
  }
  void runServer() const {
    auto server = makeServer();
    server->start();
    Thread::sleep(50);
    server->stop();
    server->join();
  }

  String contextFile() const {
    return strf("{}.clientcontext", playerUuid.hex());
  }
  void storeShipPosition(WarpToWorld reviveWarp = {}) const {
    ServerClientContext context(1, {}, NetCompatibilityRules(), playerUuid, "player", "human", true, {}, "");
    context.setShipCoordinate(CelestialCoordinate(ShipSystem));
    context.setPlayerReviveWarp(reviveWarp);
    store(contextFile(), "ClientContext", context.storeServerData());
  }
  void storeSystem() const {
    store("1_2_3.system", "System", JsonObject{{"location", JsonArray{1, 2, 3}}, {"objects", JsonArray()}, {"lastSpawn", 0.0},
        {"objectSpawnTime", 1000000.0}});
  }

  struct JoinResult {
    // Empty after joining
    String failure;
    ConnectionId clientId = 0;
    StringList chat;
    shared_ptr<UniverseConnection> connection;
  };

  JoinResult join(UniverseServer& server) const {
    JoinResult result;
    result.connection = make_shared<UniverseConnection>(server.addLocalClient());
    auto protocolRequest = make_shared<ProtocolRequestPacket>(StarProtocolVersion);
    protocolRequest->setCompressionMode(PacketCompressionMode::Enabled);
    result.connection->pushSingle(protocolRequest);
    result.connection->sendAll(5000);
    if (!result.connection->receiveAny(5000) || !as<ProtocolResponsePacket>(result.connection->pullSingle())) {
      result.failure = "no protocol response";
      return result;
    }

    result.connection->pushSingle(make_shared<ClientConnectPacket>(ByteArray(), true, playerUuid, "player", "human", WorldChunks(),
        ShipUpgrades(), true, "", JsonObject{{"openProtocolVersion", OpenProtocolVersion}}));
    result.connection->sendAll(5000);

    // What the server sends right after the answer is also of interest.
    bool answered = false;
    int64_t deadline = Time::monotonicMilliseconds() + 10000;
    while (Time::monotonicMilliseconds() < deadline) {
      result.connection->receiveAny(100);
      for (auto const& packet : result.connection->pull()) {
        if (auto success = as<ConnectSuccessPacket>(packet)) {
          result.clientId = success->clientId;
          answered = true;
          deadline = Time::monotonicMilliseconds() + 200;
        } else if (auto failure = as<ConnectFailurePacket>(packet)) {
          result.failure = failure->reason;
          return result;
        } else if (auto chat = as<ChatReceivePacket>(packet)) {
          result.chat.append(chat->receivedMessage.text);
        }
      }
    }
    if (!answered)
      result.failure = "no answer";
    return result;
  }

  // Reads until the server disconnects this client, and returns the reason.
  String waitForDisconnect(JoinResult& client) const {
    int64_t deadline = Time::monotonicMilliseconds() + 10000;
    while (Time::monotonicMilliseconds() < deadline) {
      client.connection->receiveAny(100);
      for (auto const& packet : client.connection->pull()) {
        if (auto disconnect = as<ServerDisconnectPacket>(packet))
          return disconnect->reason;
        if (auto chat = as<ChatReceivePacket>(packet))
          client.chat.append(chat->receivedMessage.text);
      }
    }
    return "still connected";
  }

  void expectNamed(String const& message, String const& name) const {
    EXPECT_TRUE(message.contains(name)) << message.utf8();
    EXPECT_TRUE(message.contains("Nothing in it was lost")) << message.utf8();
    EXPECT_FALSE(message.contains(universe.path())) << message.utf8();
    EXPECT_FALSE(message.contains("Exception")) << message.utf8();
  }
};

}

#define LOCK_OR_SKIP(NAME)                                        \
  auto lock = make_unique<LockedFile>(file(NAME));                \
  if (!lock->active())                                            \
    GTEST_SKIP() << "this user can open every file"

TEST_F(StateFileTest, LockedUniverseSettingsStopTheServerFromStarting) {
  Uuid uuid;
  store("universe.dat", "UniverseSettings", JsonObject{{"uuid", uuid.hex()}, {"flags", JsonArray{"fixture"}}, {"time", StoredTime}});
  auto bytes = File::readFile(file("universe.dat"));
  {
    LOCK_OR_SKIP("universe.dat");
    String error;
    try {
      makeServer();
    } catch (std::exception const& e) {
      error = e.what();
    }
    EXPECT_TRUE(error.contains("universe.dat")) << error.utf8();
    EXPECT_TRUE(error.contains("Nothing in it was lost")) << error.utf8();
  }
  EXPECT_TRUE(keptCopies("universe.dat").empty());
  ASSERT_EQ(File::readFile(file("universe.dat")), bytes);

  // The player can try again without restarting the game.
  auto server = makeServer();
  EXPECT_EQ(server->universeSettings()->uuid(), uuid);
  EXPECT_TRUE(server->universeSettings()->flags().contains("fixture"));
  EXPECT_GE(server->universeClock()->time(), StoredTime);
}

TEST_F(StateFileTest, DamagedUniverseSettingsAreKeptAndReplaced) {
  damage("universe.dat");
  runServer();
  EXPECT_EQ(keptCopies("universe.dat").size(), 1u);
  EXPECT_FALSE(stored("universe.dat").getString("uuid").empty());
}

TEST_F(StateFileTest, LockedTempWorldIndexKeepsEveryTempWorld) {
  store("tempworlds.index", "TempWorldIndex", JsonObject{{printWorldId(InstanceWorldId("fixture")), JsonArray{0, 1000000000000}}});
  File::writeFile(String("world"), file("fixture.tempworld"));
  auto bytes = File::readFile(file("tempworlds.index"));
  {
    LOCK_OR_SKIP("tempworlds.index");
    runServer();

    auto server = makeServer();
    auto result = join(*server);
    EXPECT_EQ(result.failure, "");
    ASSERT_EQ(result.chat.size(), 1u);
    expectNamed(result.chat[0], "tempworlds.index");
  }
  EXPECT_TRUE(keptCopies("tempworlds.index").empty());
  ASSERT_TRUE(File::isFile(file("tempworlds.index")));
  EXPECT_EQ(File::readFile(file("tempworlds.index")), bytes);
  EXPECT_TRUE(File::isFile(file("fixture.tempworld")));

  runServer();
  EXPECT_TRUE(File::isFile(file("fixture.tempworld")));
}

TEST_F(StateFileTest, TempWorldIndexThatIsUnlockedLaterIsUsedAgain) {
  String key = printWorldId(InstanceWorldId("fixture"));
  store("tempworlds.index", "TempWorldIndex", JsonObject{{key, JsonArray{0, 1000000000000}}});
  File::writeFile(String("world"), file("fixture.tempworld"));
  unique_ptr<UniverseServer> server;
  {
    LOCK_OR_SKIP("tempworlds.index");
    server = makeServer();
  }
  server->start();
  Thread::sleep(50);
  server->stop();
  server->join();
  EXPECT_TRUE(stored("tempworlds.index").contains(key));
  EXPECT_TRUE(join(*server).chat.empty());
}

TEST_F(StateFileTest, DamagedTempWorldIndexKeepsCopiesOfTempWorlds) {
  damage("tempworlds.index");
  File::writeFile(String("world"), file("fixture.tempworld"));
  runServer();
  EXPECT_EQ(keptCopies("tempworlds.index").size(), 1u);
  auto worlds = keptCopies("fixture.tempworld");
  ASSERT_EQ(worlds.size(), 1u);
  EXPECT_EQ(File::readFileString(file(worlds[0])), "world");
  EXPECT_EQ(stored("tempworlds.index"), JsonObject());
}

TEST_F(StateFileTest, TempWorldThatIsNotInTheIndexIsRemoved) {
  store("tempworlds.index", "TempWorldIndex", JsonObject());
  File::writeFile(String("world"), file("fixture.tempworld"));
  runServer();
  EXPECT_FALSE(File::isFile(file("fixture.tempworld")));
  EXPECT_TRUE(keptCopies("fixture.tempworld").empty());
}

TEST_F(StateFileTest, LockedSystemStopsThePlayerFromJoining) {
  storeShipPosition();
  storeSystem();
  auto bytes = File::readFile(file("1_2_3.system"));
  {
    LOCK_OR_SKIP("1_2_3.system");
    auto server = makeServer();
    server->start();
    expectNamed(join(*server).failure, "1_2_3.system");
    EXPECT_EQ(server->numberOfClients(), 0u);
    server->stop();
    server->join();
  }
  EXPECT_TRUE(keptCopies("1_2_3.system").empty());
  ASSERT_TRUE(File::isFile(file("1_2_3.system")));
  EXPECT_EQ(File::readFile(file("1_2_3.system")), bytes);

  auto server = makeServer();
  auto result = join(*server);
  EXPECT_EQ(result.failure, "");
  EXPECT_EQ(server->clientShipCoordinate(result.clientId), CelestialCoordinate(ShipSystem));
}

TEST_F(StateFileTest, DamagedSystemIsKeptAndReplaced) {
  storeShipPosition();
  damage("1_2_3.system");
  auto server = makeServer();
  auto result = join(*server);
  EXPECT_EQ(result.failure, "");
  EXPECT_EQ(server->clientShipCoordinate(result.clientId), CelestialCoordinate(ShipSystem));
  EXPECT_EQ(keptCopies("1_2_3.system").size(), 1u);
}

TEST_F(StateFileTest, LockedClientContextStopsThePlayerFromJoining) {
  storeShipPosition();
  storeSystem();
  auto bytes = File::readFile(file(contextFile()));
  {
    LOCK_OR_SKIP(contextFile());
    auto server = makeServer();
    server->start();
    expectNamed(join(*server).failure, contextFile());
    EXPECT_EQ(server->numberOfClients(), 0u);
    server->stop();
    server->join();
  }
  EXPECT_TRUE(keptCopies(contextFile()).empty());
  ASSERT_TRUE(File::isFile(file(contextFile())));
  EXPECT_EQ(File::readFile(file(contextFile())), bytes);

  auto server = makeServer();
  auto result = join(*server);
  EXPECT_EQ(result.failure, "");
  EXPECT_EQ(server->clientShipCoordinate(result.clientId), CelestialCoordinate(ShipSystem));
}

TEST_F(StateFileTest, DamagedClientContextIsKeptAndReplaced) {
  damage(contextFile());
  auto server = makeServer();
  auto result = join(*server);
  EXPECT_EQ(result.failure, "");
  EXPECT_TRUE(server->clientShipCoordinate(result.clientId).isNull());
  EXPECT_EQ(keptCopies(contextFile()).size(), 1u);
}

// A player whose files take several tries must not stop everyone else.
TEST_F(StateFileTest, WaitingForAPlayerHoldsNoServerLock) {
  storeShipPosition();
  storeSystem();
  auto server = makeServer();
  server->start();
  for (String const& name : {contextFile(), String("1_2_3.system")}) {
    LOCK_OR_SKIP(name);
    atomic<bool> finished{false};
    auto other = Thread::invoke("fixtureJoin", [&]() {
      join(*server);
      finished = true;
    });
    int64_t longest = 0;
    while (!finished) {
      int64_t start = Time::monotonicMilliseconds();
      server->activeWorlds();
      server->clientIds();
      longest = max(longest, Time::monotonicMilliseconds() - start);
      Thread::sleep(1);
    }
    other.finish();
    EXPECT_LT(longest, 200) << name.utf8();
  }
}

// The player was on a planet that cannot be opened now. The next stop is the
// ship, but this fixture has none, so that fails too and must end the attempts.
TEST_F(StateFileTest, PlayerWithoutAWorldIsSentToTheShipOnce) {
  storeShipPosition(WarpToWorld(CelestialWorldId(CelestialCoordinate(ShipSystem, 1))));
  storeSystem();
  String planet = "1_2_3_1.world";
  File::writeFile(String("world"), file(planet));
  LOCK_OR_SKIP(planet);
  auto server = makeServer();
  server->start();
  auto client = join(*server);
  EXPECT_EQ(client.failure, "");
  EXPECT_EQ(waitForDisconnect(client), "Your ship could not be opened. Nothing in it was lost.");
  ASSERT_EQ(client.chat.size(), 1u);
  expectNamed(client.chat[0], planet);
  EXPECT_TRUE(client.chat[0].endsWith("You were sent to your ship.")) << client.chat[0].utf8();
  EXPECT_TRUE(keptCopies(planet).empty());
  EXPECT_TRUE(File::isFile(file(planet)));
  server->stop();
  server->join();
  EXPECT_EQ(stored(contextFile()).get("shipCoordinate"), CelestialCoordinate(ShipSystem).toJson());
}

// Two connections of the same player read the files at the same time.
TEST_F(StateFileTest, OnlyOneConnectionOfAPlayerStays) {
  storeShipPosition();
  storeSystem();
  auto server = makeServer();
  server->start();
  List<ThreadFunction<void>> others;
  for (unsigned i = 0; i < 4; ++i)
    others.append(Thread::invoke("fixtureJoin", [&]() { join(*server); }));
  for (auto& other : others)
    other.finish();
  EXPECT_LE(server->numberOfClients(), 1u);
  server->stop();
  server->join();
  EXPECT_EQ(stored(contextFile()).get("shipCoordinate"), CelestialCoordinate(ShipSystem).toJson());
}

TEST_F(StateFileTest, LockedClientSettingsAreNotReplaced) {
  String uuid = Uuid().hex();
  store("universeclient.dat", "UniverseClientSettings", JsonObject{{"uuid", uuid}});
  auto bytes = File::readFile(file("universeclient.dat"));
  {
    LOCK_OR_SKIP("universeclient.dat");
    UniverseClient client({}, {}, universe.path());
  }
  EXPECT_TRUE(keptCopies("universeclient.dat").empty());
  ASSERT_TRUE(File::isFile(file("universeclient.dat")));
  EXPECT_EQ(File::readFile(file("universeclient.dat")), bytes);

  // Also if it can be opened again before the client is closed.
  {
    unique_ptr<UniverseClient> client;
    LOCK_OR_SKIP("universeclient.dat");
    client = make_unique<UniverseClient>(PlayerStoragePtr(), StatisticsPtr(), universe.path());
    lock.reset();
  }
  EXPECT_EQ(stored("universeclient.dat").getString("uuid"), uuid);
}

TEST_F(StateFileTest, DamagedClientSettingsAreKeptAndReplaced) {
  damage("universeclient.dat");
  {
    UniverseClient client({}, {}, universe.path());
  }
  EXPECT_EQ(keptCopies("universeclient.dat").size(), 1u);
  EXPECT_FALSE(stored("universeclient.dat").getString("uuid").empty());
}
