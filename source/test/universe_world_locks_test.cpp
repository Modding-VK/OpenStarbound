#include "StarDataStreamDevices.hpp"
#include "StarJsonRpc.hpp"
#include "StarLogging.hpp"
#include "StarLogicalWindowTestWorld.hpp"
#include "StarNetPackets.hpp"
#include "StarServerClientContext.hpp"
#include "StarUniverseSettings.hpp"

#include <atomic>
#include <thread>

using namespace Star;

namespace {

InstanceWorldId const FirstInstance("first");
InstanceWorldId const SecondInstance("second");
CelestialCoordinate const Planet(Vec3I(0, 0, 1), 1);

// A running UniverseServer with local clients. World scripts stop where the
// test asks, so each test can choose what happens while a world is busy.
//
// Configuration keys shared with the scripts:
//   gate        where a script must stop, as "<function> <world>"
//   reached     the gate where a script is stopped now
//   call        universe function that the script calls after the gate opens
//   gateOnWarp  gate to close from the overrideWarp script, which runs just
//               before the universe asks the worlds about the warp
class UniverseWorldLocksTest : public Star::Test::LogicalWindowTestWorld, public testing::WithParamInterface<bool> {
protected:
  struct Client {
    ConnectionId id;
    Uuid uuid;
    std::shared_ptr<UniverseConnection> connection;

    WorldId ship() const { return ClientShipWorldId(uuid); }
  };

  List<Client> clients;

  String worldScript() const override {
    return R"(
      local clients = {}
      local updates = 0

      local function kind()
        if world.getProperty("ship.level") then return "ship" end
        return world.getProperty("ephemeral") ~= nil and "instance" or "planet"
      end

      local function stopAt(where)
        if root.getConfiguration("gate") ~= where then return end
        root.setConfiguration("reached", where)
        while root.getConfiguration("gate") == where do end
        root.setConfiguration("reached", nil)
        local call = root.getConfiguration("call")
        if call then universe[call]() end
        local broadcast = root.getConfiguration("broadcast")
        if broadcast then
          -- A text that starts with '/' re-enters the command handler and
          -- must run that command as the server.
          universe.adminBroadcast(broadcast)
          root.setConfiguration("broadcastDone", true)
        end
      end

      function init()
        if kind() == "instance" then world.setExpiryTime(3600) end
        message.setHandler("clients", function()
          local ids = jarray()
          for id in pairs(clients) do ids[#ids + 1] = id end
          return ids
        end)
        message.setHandler("updates", function() return updates end)
        stopAt("init " .. kind())
        universe.activeWorlds()
      end

      function update()
        updates = updates + 1
        stopAt("update " .. world.id())
      end

      function addClient(id)
        clients[id] = true
        stopAt("addClient " .. world.id())
      end

      function removeClient(id)
        clients[id] = nil
        stopAt("removeClient " .. world.id())
      end
    )";
  }

  String stagehandScript() const override {
    return R"(
      function init()
        script.setUpdateDelta(0)
        if root.getConfiguration("stagehandCalls") then
          universe.activeWorlds()
          root.setConfiguration("stagehandCalls", false)
        end
      end
    )";
  }

  void writeAssets() override {
    LogicalWindowTestWorld::writeAssets();
    source.write("commands.lua", R"(
      function command(name, connectionId, arguments)
        if name == "fixturebroadcast" then
          -- Same-thread re-entry while this command still holds the processor.
          universe.adminBroadcast("/fixturerecordserver")
          return "broadcast"
        end
        if name == "fixturerecordserver" then
          -- ServerConnectionId is 0. A player origin must not count as success.
          if connectionId ~= 0 then
            root.setConfiguration("serverSlashCommand", "wrong-origin")
            return "wrong-origin"
          end
          root.setConfiguration("serverSlashCommand", "ran")
          return "ran"
        end
      end
    )");
    source.write("universe.lua", R"(
      function overrideWarp(action, clientId)
        local gate = root.getConfiguration("gateOnWarp")
        if gate then
          root.setConfiguration("gateOnWarp", nil)
          root.setConfiguration("gate", gate)
          if gate == "overrideWarp" then
            root.setConfiguration("reached", gate)
            while root.getConfiguration("gate") == gate do end
            root.setConfiguration("reached", nil)
            universe.isAdmin(clientId)
            universe.activeWorlds()
          else
            while root.getConfiguration("reached") ~= gate do end
          end
        end
      end

      function acceptConnection(clientId)
        if root.getConfiguration("acceptGate") ~= "acceptConnection" then return end
        root.setConfiguration("reachedAccept", "acceptConnection")
        while root.getConfiguration("acceptGate") == "acceptConnection" do end
        root.setConfiguration("reachedAccept", nil)
        -- Scripts run with the Lua lock. This call takes the main lock.
        universe.activeWorlds()
        root.setConfiguration("acceptCalledMain", true)
      end

      function chatMessage(clientId, message, sendMode, data)
        return nil
      end
    )");
    source.write("universe_server.config", R"({
      "updateMeasureWindow": 0.5, "fidelityDecrementScore": -5, "fidelityIncrementScore": 5,
      "worldStorageInterval": 60000,
      "luaGcPause": 1.5, "luaGcStepMultiplier": 1.0,
      "scriptContexts": {"fixture": ["/universe.lua"]}, "commandProcessorScripts": ["/commands.lua"],
      "speciesShips": {"fixture": ["/ship0.structure", "/ship1.structure"]},
      "workerPoolThreads": 3, "networkWorkerThreads": 1,
      "mainWakeupInterval": 5, "clientWaitLimit": 30000, "connectionTimeout": 60000,
      "serverAssetsMismatchMessage": "", "clientAssetsMismatchMessage": "",
      "clockUpdatePacketInterval": 1000, "queuedFlightWaitTime": 0,
      "clearBrokenWorldsInterval": 1000, "universeStorageInterval": 3600000,
      "maxPendingConnections": 4, "introInstance": {}, "defaultWorldCoordinate": "0:0:1:1"
    })");
    source.write("instance_worlds.config", R"({
      "first": {"type": "FloatingDungeon", "dungeonWorld": "fixture"},
      "second": {"type": "FloatingDungeon", "dungeonWorld": "fixture"}
    })");
    source.write("versioning.config", R"({
      "WorldMetadata": 1, "StagehandEntity": 1, "ClientContext": 1, "System": 1,
      "UniverseSettings": 1, "TempWorldIndex": 1, "CelestialChunk": 1
    })");
    source.write("celestial.config", R"({
      "planetOrbitalLevels": 1, "satelliteOrbitalLevels": 1, "chunkSize": 1,
      "xyCoordRange": [0, 1], "zCoordRange": [1, 2],
      "systemProbability": 1, "constellationProbability": 0,
      "constellationLineCountRange": [0, 0], "constellationMaxTries": 0,
      "maximumConstellationLineLength": 0, "minimumConstellationLineLength": 0,
      "minimumConstellationMagnitude": 1, "minimumConstellationLineCloseness": 0,
      "systemTypePerlin": {"type": "perlin"}, "systemTypeBins": [[-1000, "fixture"]],
      "systemTypes": {"fixture": {
        "baseParameters": {"typeName": "fixture", "magnitude": 0}, "variationParameters": [{}],
        "orbitRegions": [{
          "regionName": "fixture", "orbitRange": [1, 1], "bodyProbability": 1,
          "planetaryTypes": [[1, "fixture"]], "satelliteTypes": []
        }]
      }},
      "planetaryTypes": {"fixture": {
        "satelliteProbability": 0, "maxSatelliteCount": 0, "variationParameters": [{}],
        "baseParameters": {"worldType": "FloatingDungeon", "dungeonWorld": "fixture"}
      }},
      "satelliteTypes": {}, "commitInterval": 60, "floatingDungeonHorizons": {}
    })");
    File::writeFile(String(R"({
      "planetarySuffixes": ["I"], "satelliteSuffixes": ["a"],
      "systemPrefixNames": [[1, ""]], "systemNames": [[1, "Fixture"]], "systemSuffixNames": [[1, ""]]
    })"), File::relativeTo(File::relativeTo(source.path(), "celestial"), "names.config"));
    source.write("systemworld.config", R"({
      "starGravitationalConstant": 1, "planetGravitationalConstant": 1,
      "planetSizes": [], "emptyOrbitSize": 1, "unvisitablePlanetSize": 1,
      "floatingDungeonWorldSizes": {"fixture": 1}, "starSize": 1,
      "planetaryOrbitPadding": [1, 1], "satelliteOrbitPadding": [1, 1], "arrivalRange": [1, 1],
      "objectSpawnPadding": 1, "clientObjectSpawnPadding": 1, "objectSpawnInterval": [1000000, 1000000],
      "objectSpawnCycle": 0, "minObjectOrbitTime": 1, "asteroidBeamDistance": 1,
      "emptySkyParameters": {"seed": 1}, "initialObjectPools": [[1, [0, []]]], "objectSpawnPool": [],
      "clientShip": {"orbitDistance": 1, "departTime": 0, "spaceDepartTime": 0}
    })");
    // Ships fly to the planet as soon as their client connects.
    source.write("sky.config", R"({
      "stars": {"frames": 1, "list": [], "hyperlist": []}, "dayTransitionTime": 1, "skyLevelExponent": 1,
      "flyMaxVelocity": 1, "starVelocityFactor": 1, "correctionPower": 1, "flashTimer": 0, "flyingTimer": 0,
      "speedupTime": 1, "slowdownTime": 1, "hyperspaceSpeedupTime": 1, "hyperspaceSlowdownTime": 1,
      "enterHyperspaceAudioLeadIn": 0, "exitHyperspaceAudioLeadIn": 0, "arrivalAudio": "", "engineAudio": "",
      "enterHyperspaceAudio": "", "exitHyperspaceAudio": "", "hyperspaceAudio": "",
      "arrivalOrigin": {"offset": [0, 0], "rotation": 0}, "arrivalPath": [{"offset": [0, 0], "rotation": 0, "time": 1}],
      "disembarkOrigin": {"offset": [0, 0], "rotation": 0}, "disembarkPath": [{"offset": [0, 0], "rotation": 0, "time": 1}],
      "spaceArrivalOrigin": {"offset": [0, 0], "rotation": 0}, "spaceArrivalPath": [{"offset": [0, 0], "rotation": 0, "time": 1}],
      "spaceDisembarkOrigin": {"offset": [0, 0], "rotation": 0}, "spaceDisembarkPath": [{"offset": [0, 0], "rotation": 0, "time": 1}]
    })");
    auto ships = File::relativeTo(source.path(), "ships");
    File::makeDirectory(ships);
    File::writeFile(String("{}"), File::relativeTo(ships, "shipupgrades.config"));
    // The second level adds one block, far from the part that is already loaded.
    for (int level : {0, 1}) {
      source.write(strf("ship{}.structure", level), strf(R"({{
        "config": {{"worldSize": [2048, 256], "shipUpgrades": {{"shipLevel": {}}}}},
        "blockImage": "ship{}.png",
        "blockKey": [
          {{"value": [255, 255, 255, 255], "anchor": true, "foregroundBlock": true, "flags": ["playerSpawn"]}},
          {{"value": [255, 0, 0, 255], "foregroundBlock": true}}
        ]
      }})", level, level));
      auto image = Image::filled({level ? 400u : 1u, 1}, Vec4B(0, 0, 0, 0), PixelFormat::RGBA32);
      image.set(0, 0, Vec4B::filled(255));
      if (level)
        image.set(399, 0, Vec4B(255, 0, 0, 255));
      image.writePng(File::open(File::relativeTo(source.path(), strf("ship{}.png", level)), IOMode::Write | IOMode::Truncate));
    }
  }

  void SetUp() override {
    LogicalWindowTestWorld::SetUp();
    root->configuration()->set("connectionSettings", JsonObject());
    // The fixture Root does not load sbinit. Admin commands read these keys.
    root->configuration()->set("allowAdminCommands", true);
    root->configuration()->set("allowAdminCommandsFromAnyone", false);
    setPreview(GetParam());
    // A script that waits at a gate must not be stopped for running too long.
    root->configuration()->set("scriptInstructionLimit", 0);
    createUniverse();
  }

  void TearDown() override {
    open();
    openAccept();
    LogicalWindowTestWorld::TearDown();
    clients.clear();
  }

  void set(String const& key, Json const& value) {
    root->configuration()->set(key, value);
  }

  // Returns once the script has left, so that the same gate can close again.
  void open() {
    set("gate", {});
    EXPECT_TRUE(waitFor([&] { return !root->configuration()->get("reached"); }));
  }

  bool reached(String const& where) {
    return waitFor([&] { return root->configuration()->get("reached") == Json(where); });
  }

  void openAccept() {
    set("acceptGate", {});
    EXPECT_TRUE(waitFor([&] { return !root->configuration()->get("reachedAccept"); }));
  }

  bool reachedAccept() {
    return waitFor([&] { return root->configuration()->get("reachedAccept") == Json("acceptConnection"); });
  }

  // Long enough for another thread to block on what the stopped script holds.
  static void letThreadsBlock() {
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
  }

  static String updateOf(WorldId const& world) { return "update " + printWorldId(world); }

  // Returns once the server only has to add the client.
  Client requestConnection(Uuid const& uuid = Uuid(), unsigned shipLevel = 0, WorldChunks const& shipChunks = {}) {
    Client client{0, uuid, std::make_shared<UniverseConnection>(universe->addLocalClient())};
    auto protocolRequest = make_shared<ProtocolRequestPacket>(StarProtocolVersion);
    protocolRequest->setCompressionMode(PacketCompressionMode::Enabled);
    client.connection->pushSingle(protocolRequest);
    client.connection->sendAll(10000);
    client.connection->receiveAny(30000);
    auto response = as<ProtocolResponsePacket>(client.connection->pullSingle());
    EXPECT_TRUE(response && response->allowed);
    ShipUpgrades upgrades;
    upgrades.shipLevel = shipLevel;
    client.connection->pushSingle(make_shared<ClientConnectPacket>(ByteArray(), true, uuid, "Fixture", "fixture",
        shipChunks, upgrades, true, ""));
    client.connection->sendAll(10000);
    return client;
  }

  Client finishConnection(Client client) {
    EXPECT_TRUE(waitFor([&] {
      client.connection->receive();
      while (auto packet = client.connection->pullSingle()) {
        if (auto success = as<ConnectSuccessPacket>(packet)) {
          client.id = success->clientId;
          return true;
        }
      }
      return false;
    }));
    clients.append(client);
    return client;
  }

  Client connect(Uuid const& uuid = Uuid(), unsigned shipLevel = 0, WorldChunks const& shipChunks = {}) {
    Client client;
    requireReturns("Connecting a client", [&] {
      client = finishConnection(requestConnection(uuid, shipLevel, shipChunks));
      EXPECT_TRUE(waitFor([&] { return universe->clientWorld(client.id) == client.ship(); }));
    });
    return client;
  }

  // A world that closes before its next update never answers, so ask again.
  Maybe<Json> ask(WorldId const& world, String const& message) {
    Maybe<Json> result;
    requireReturns("Asking a world", [&] {
      auto answer = universe->sendWorldMessage(world, message);
      auto asked = std::chrono::steady_clock::now();
      waitFor([&] {
        if (!answer.finished() && std::chrono::steady_clock::now() - asked > std::chrono::seconds(5)) {
          answer = universe->sendWorldMessage(world, message);
          asked = std::chrono::steady_clock::now();
        }
        return answer.finished();
      });
      EXPECT_FALSE(answer.failed()) << answer.error().value().utf8();
      result = answer.result();
    });
    return result;
  }

  // A new world can close until the end of its first update, whatever its
  // expiry time is.
  void openInstance(WorldId const& world) {
    requireReturns("Opening an instance world", [&] {
      EXPECT_TRUE(waitFor([&] { return ask(world, "updates").value(0).toInt() > 1; }));
    });
  }

  // As the world scripts see it.
  bool worldHas(WorldId const& world, ConnectionId clientId) {
    auto ids = ask(world, "clients");
    return ids && ids->toArray().contains(Json(clientId));
  }

  void warp(Client const& client, WarpAction const& action) {
    universe->clientWarpPlayer(client.id, action);
  }

  void warpAndArrive(Client const& client, WorldId const& world) {
    requireReturns("Warping a client", [&] {
      warp(client, WarpToWorld(world));
      EXPECT_TRUE(waitFor([&] { return universe->clientWorld(client.id) == world; }));
    });
  }

  // Closing an idle world also runs overrideWarp for the pending warps, and
  // that would use up gateOnWarp. Wait for the first flight and close the
  // worlds that it leaves behind. Flights also wait for the ship with the
  // clients lock, which these tests do not cover.
  void waitForIdleWorldsToClose() {
    requireReturns("Closing idle worlds", [&] {
      EXPECT_TRUE(waitFor([&] {
        for (auto const& client : clients) {
          if (!universe->isConnectedClient(client.id))
            continue;
          if (universe->clientShipCoordinate(client.id) != Planet)
            return false;
          if (universe->clientWorld(client.id) != client.ship() && universe->isWorldActive(client.ship()))
            return false;
        }
        return !universe->isWorldActive(CelestialWorldId(Planet));
      }));
    });
  }

  void warpAndStopAt(Client const& client, WarpAction const& action, String const& gate) {
    waitForIdleWorldsToClose();
    set("gateOnWarp", gate);
    warp(client, action);
    EXPECT_TRUE(reached(gate));
  }

  Maybe<bool> takeWarpResult(Client const& client) {
    client.connection->receive();
    while (auto packet = client.connection->pullSingle()) {
      if (auto result = as<PlayerWarpResultPacket>(packet))
        return result->success;
    }
    return {};
  }

  void sendCommand(Client& client, String const& text) {
    client.connection->pushSingle(make_shared<ChatSendPacket>(text, ChatSendMode::Broadcast));
    client.connection->sendAll(10000);
  }

  Maybe<String> takeCommandResult(Client& client) {
    client.connection->receive();
    while (auto packet = client.connection->pullSingle()) {
      if (auto chat = as<ChatReceivePacket>(packet)) {
        if (chat->receivedMessage.context.mode == MessageContext::CommandResult)
          return chat->receivedMessage.text;
      }
    }
    return {};
  }

  bool sawBroadcast(Client& client, String const& text) {
    client.connection->receive();
    while (auto packet = client.connection->pullSingle()) {
      if (auto chat = as<ChatReceivePacket>(packet)) {
        if (chat->receivedMessage.context.mode == MessageContext::Broadcast
            && chat->receivedMessage.text == text)
          return true;
      }
    }
    return false;
  }

  bool sawWhisper(Client& client, String const& text) {
    client.connection->receive();
    while (auto packet = client.connection->pullSingle()) {
      if (auto chat = as<ChatReceivePacket>(packet)) {
        if (chat->receivedMessage.context.mode == MessageContext::Whisper
            && chat->receivedMessage.text == text)
          return true;
      }
    }
    return false;
  }

  bool sawCommandResult(Client& client, String const& text) {
    client.connection->receive();
    while (auto packet = client.connection->pullSingle()) {
      if (auto chat = as<ChatReceivePacket>(packet)) {
        if (chat->receivedMessage.context.mode == MessageContext::CommandResult
            && chat->receivedMessage.text == text)
          return true;
      }
    }
    return false;
  }

  static void deliverRpc(ServerClientContext& context, JsonRpc& clientRpc) {
    ByteArray update = context.writeUpdate();
    ASSERT_FALSE(update.empty());
    DataStreamBuffer ds(std::move(update));
    clientRpc.receive(ds.read<ByteArray>());
  }
};

INSTANTIATE_TEST_SUITE_P(Preview, UniverseWorldLocksTest, testing::Bool(),
    [](testing::TestParamInfo<bool> const& info) { return info.param ? "On" : "Off"; });

}

TEST_P(UniverseWorldLocksTest, ClientsConnectWarpAndLeave) {
  universe->start();
  auto client = connect();
  warpAndArrive(client, FirstInstance);
  EXPECT_TRUE(worldHas(FirstInstance, client.id));
  EXPECT_TRUE(waitFor([&] { return takeWarpResult(client).isValid(); }));
  requireReturns("Leaving", [&] {
    universe->disconnectClient(client.id, "");
    EXPECT_TRUE(waitFor([&] { return universe->numberOfClients() == 0; }));
    EXPECT_FALSE(worldHas(FirstInstance, client.id));
  });
}

// The world script waits for the main lock while the universe waits for the
// world. One player is enough, because a player can warp to itself.
TEST_P(UniverseWorldLocksTest, WarpToPlayerWaitsForAWorldWithoutTheMainLock) {
  universe->start();
  auto client = connect();
  warpAndArrive(client, FirstInstance);
  // Otherwise the request is denied, because the client has no team.
  universe->setAdmin(client.id, true);
  // The ship and the instance.
  for (unsigned i = 0; i < 2; ++i)
    EXPECT_TRUE(waitFor([&] { return takeWarpResult(client).isValid(); }));
  requireReturns("Warping to a player in a busy world", [&] {
    set("call", "activeWorlds");
    warpAndStopAt(client, WarpToPlayer(client.uuid), updateOf(FirstInstance));
    letThreadsBlock();
    open();
    // Without a player entity there is no position to warp to.
    Maybe<bool> result;
    EXPECT_TRUE(waitFor([&] { return (result = takeWarpResult(client)).isValid(); }));
    EXPECT_EQ(result, Maybe<bool>(false));
    EXPECT_TRUE(worldHas(FirstInstance, client.id));
  });
}

// A client that joins waits to write the client list. From then on nobody can
// start reading it, so a script in the world would wait for the warp to end.
TEST_P(UniverseWorldLocksTest, WarpWaitsForAWorldWithoutTheClientsLock) {
  universe->start();
  auto client = connect();
  openInstance(FirstInstance);
  requireReturns("Warping to a busy world while a client joins", [&] {
    set("call", "numberOfClients");
    warpAndStopAt(client, WarpToWorld(FirstInstance), updateOf(FirstInstance));
    auto joining = requestConnection();
    letThreadsBlock();
    open();
    joining = finishConnection(joining);
    EXPECT_TRUE(waitFor([&] { return universe->clientWorld(client.id) == WorldId(FirstInstance); }));
    EXPECT_TRUE(waitFor([&] { return universe->clientWorld(joining.id) == joining.ship(); }));
  });
}

TEST_P(UniverseWorldLocksTest, OverrideWarpScriptsCanReadTheClientsWhileAClientJoins) {
  universe->start();
  auto client = connect();
  requireReturns("Running overrideWarp while a client joins", [&] {
    warpAndStopAt(client, WarpToWorld(FirstInstance), "overrideWarp");
    auto joining = requestConnection();
    letThreadsBlock();
    open();
    joining = finishConnection(joining);
    EXPECT_TRUE(waitFor([&] { return universe->clientWorld(client.id) == WorldId(FirstInstance); }));
  });
}

// The joining thread disconnects the first client, which also runs scripts.
TEST_P(UniverseWorldLocksTest, OverrideWarpScriptsCanUseTheMainLockWhileTheirClientIsReplaced) {
  universe->start();
  auto client = connect();
  requireReturns("Running overrideWarp while its client is replaced", [&] {
    warpAndStopAt(client, WarpToWorld(FirstInstance), "overrideWarp");
    auto joining = requestConnection(client.uuid);
    letThreadsBlock();
    open();
    joining = finishConnection(joining);
    EXPECT_TRUE(waitFor([&] { return universe->clientWorld(joining.id) == joining.ship(); }));
    EXPECT_FALSE(universe->isConnectedClient(client.id));
    EXPECT_FALSE(worldHas(FirstInstance, client.id));
  });
}

TEST_P(UniverseWorldLocksTest, ShipUpdatesWaitForTheShipWithoutTheClientsLock) {
  universe->start();
  auto client = connect();
  waitForIdleWorldsToClose();
  requireReturns("Updating a busy ship while clients join", [&] {
    set("call", "numberOfClients");
    for (unsigned i = 0; i < 3; ++i) {
      set("gate", updateOf(client.ship()));
      EXPECT_TRUE(reached(updateOf(client.ship())));
      letThreadsBlock();
      auto joining = requestConnection();
      letThreadsBlock();
      open();
      finishConnection(joining);
    }
  });
}

// With the preview on, a sector thread loads the stagehand and runs its init
// script while the upgrade waits for that sector.
TEST_P(UniverseWorldLocksTest, ShipUpgradesWaitForSectorsWithoutTheMainLock) {
  WorldChunks ship;
  requireReturns("Preparing a ship", [&] {
    server = make_shared<WorldServer>(Vec2U(2048, 256), File::ephemeralFile());
    server->setCentralStructure(WorldStructure(String("/ship0.structure")));
    server->setProperty("ship.level", 0);
    server->setProperty("ship.species", "fixture");
    auto stagehand = Root::singleton().stagehandDatabase()->createStagehand("fixture");
    Vec2I position(1024 + 399, 130);
    stagehand->setPosition(Vec2F(position));
    server->generateRegion(RectI::withSize(position, {1, 1}));
    server->addEntity(stagehand);
    thread = std::make_unique<WorldServerThread>(server, InstanceWorldId("ship"));
    thread->unloadAll(true);
    ship = thread->readChunks();
    thread.reset();
    server.reset();
  });
  ASSERT_FALSE(ship.empty());
  set("stagehandCalls", true);
  universe->start();
  auto client = connect(Uuid(), 1, ship);
  requireReturns("Upgrading the ship", [&] {
    EXPECT_TRUE(waitFor([&] { return root->configuration()->get("stagehandCalls") == Json(false); }));
    EXPECT_TRUE(universe->isWorldActive(client.ship()));
    EXPECT_TRUE(worldHas(client.ship(), client.id));
  });
}

// Every world script here calls universe.activeWorlds() in init.
TEST_P(UniverseWorldLocksTest, WeatherCommandsWaitForANewWorldWithoutTheMainLock) {
  universe->start();
  requireReturns("Creating a world to list its weather", [&] { universe->weatherList(Planet); });
  EXPECT_TRUE(waitFor([&] { return !universe->isWorldActive(CelestialWorldId(Planet)); }));
  requireReturns("Creating a world to set its weather", [&] { EXPECT_TRUE(universe->setWeather(Planet, "clear")); });
}

TEST_P(UniverseWorldLocksTest, ShipsArriveWhenTheirWorldMustBeCreatedAgain) {
  universe->start();
  openInstance(FirstInstance);
  set("gate", "init planet");
  auto client = connect();
  requireReturns("Arriving with the ship closed", [&] {
    EXPECT_TRUE(reached("init planet"));
    warp(client, WarpToWorld(FirstInstance));
    EXPECT_TRUE(waitFor([&] { return universe->clientWorld(client.id) == WorldId(FirstInstance); }));
    EXPECT_TRUE(waitFor([&] { return !universe->isWorldActive(client.ship()); }));
    EXPECT_NE(universe->clientShipCoordinate(client.id), Planet);
    open();
    EXPECT_TRUE(waitFor([&] { return universe->clientShipCoordinate(client.id) == Planet; }));
    EXPECT_TRUE(worldHas(FirstInstance, client.id));
  });
}

// An administrator that joins with the same UUID disconnects the first client
// from another thread.
TEST_P(UniverseWorldLocksTest, ClientsThatLeaveDuringAWarpAreNotLeftInTheWorld) {
  universe->start();
  openInstance(FirstInstance);
  auto client = connect();
  for (String const& gate : {updateOf(FirstInstance), "addClient " + printWorldId(FirstInstance), "removeClient " + printWorldId(client.ship())}) {
    SCOPED_TRACE(gate.utf8());
    waitForIdleWorldsToClose();
    requireReturns("Leaving during a warp", [&] {
      if (gate.beginsWith("update")) {
        warpAndStopAt(client, WarpToWorld(FirstInstance), gate);
      } else {
        set("gate", gate);
        warp(client, WarpToWorld(FirstInstance));
        EXPECT_TRUE(reached(gate));
      }
      auto joining = requestConnection(client.uuid);
      letThreadsBlock();
      open();
      auto leaving = client.id;
      client = finishConnection(joining);
      EXPECT_FALSE(universe->isConnectedClient(leaving));
      EXPECT_TRUE(waitFor([&] { return universe->clientWorld(client.id) == client.ship(); }));
      EXPECT_FALSE(worldHas(FirstInstance, leaving));
      EXPECT_EQ(universe->numberOfClients(), 1u);
    });
  }
}

TEST_P(UniverseWorldLocksTest, ANewerWarpRequestIsKept) {
  universe->start();
  openInstance(FirstInstance);
  openInstance(SecondInstance);
  auto client = connect();
  requireReturns("Asking for another warp during a warp", [&] {
    warpAndStopAt(client, WarpToWorld(FirstInstance), updateOf(FirstInstance));
    letThreadsBlock();
    warp(client, WarpToWorld(SecondInstance));
    open();
    EXPECT_TRUE(waitFor([&] { return universe->clientWorld(client.id) != client.ship(); }));
  });
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (universe->clientWorld(client.id) != WorldId(SecondInstance) && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  EXPECT_EQ(universe->clientWorld(client.id), WorldId(SecondInstance));
  EXPECT_FALSE(worldHas(FirstInstance, client.id));
}

// A value of the wrong type here makes WorldServer::addClient throw in worlds
// with a dungeon, after the client has already left its previous world.
TEST_P(UniverseWorldLocksTest, AFailedWarpSendsTheClientToItsShip) {
  universe->start();
  openInstance(FirstInstance);
  auto client = connect();
  set("compatibility", JsonObject{{"customDungeonWorld", "fixture"}});
  requireReturns("Failing to warp", [&] {
    warp(client, WarpToWorld(FirstInstance));
    EXPECT_TRUE(waitFor([&] { return !universe->isWorldActive(FirstInstance); }));
    EXPECT_TRUE(waitFor([&] { return worldHas(client.ship(), client.id); }));
    EXPECT_EQ(universe->clientWorld(client.id), client.ship());
  });
}

// The owner of a ship leaves, which closes the ship, while a guest warps to it.
TEST_P(UniverseWorldLocksTest, AWorldThatClosesDuringAWarpSendsTheClientBack) {
  universe->start();
  auto owner = connect();
  auto guest = connect();
  requireReturns("Closing the target of a warp", [&] {
    warpAndStopAt(guest, WarpToWorld(owner.ship()), updateOf(owner.ship()));
    auto joining = requestConnection(owner.uuid);
    letThreadsBlock();
    open();
    joining = finishConnection(joining);
    auto settled = [&](Client const& client) {
      auto world = universe->clientWorld(client.id);
      return world && worldHas(world, client.id);
    };
    EXPECT_TRUE(waitFor([&] { return settled(guest) && settled(joining); }));
  });
}

TEST_P(UniverseWorldLocksTest, SubWorldsOpenWhileAClientJoinsAndCloseWhenTheirClientLeaves) {
  universe->start();
  openInstance(FirstInstance);
  auto client = connect();
  auto subWorldClient = mainToSubWorldConnectionId(client.id);
  String const gate = "addClient " + printWorldId(FirstInstance);
  requireReturns("Opening a subworld while a client joins", [&] {
    set("call", "numberOfClients");
    set("gate", gate);
    client.connection->pushSingle(make_shared<ClientSubWorldRequest>(ClientSubWorldId(1), FirstInstance));
    client.connection->sendAll(10000);
    EXPECT_TRUE(reached(gate));
    auto joining = requestConnection();
    letThreadsBlock();
    open();
    finishConnection(joining);
    EXPECT_TRUE(worldHas(FirstInstance, subWorldClient));
  });
  waitForIdleWorldsToClose();
  requireReturns("Leaving while a subworld opens", [&] {
    set("gate", gate);
    client.connection->pushSingle(make_shared<ClientSubWorldRequest>(ClientSubWorldId(1), FirstInstance));
    client.connection->sendAll(10000);
    EXPECT_TRUE(reached(gate));
    auto joining = requestConnection(client.uuid);
    letThreadsBlock();
    open();
    finishConnection(joining);
    EXPECT_TRUE(waitFor([&] { return !worldHas(FirstInstance, subWorldClient); }));
  });
}

// A Lua command holds the processor mutex and its LuaEngine mutex. Broadcasting
// a slash command re-enters handleCommand on the same thread. The nested
// command must run as the server, not throw and be swallowed.
TEST_P(UniverseWorldLocksTest, CommandScriptCanBroadcastASlashCommand) {
  universe->start();
  auto client = connect();
  requireReturns("Broadcasting a slash command from a command script", [&] {
    sendCommand(client, "/fixturebroadcast");
    Maybe<String> result;
    EXPECT_TRUE(waitFor([&] { return (result = takeCommandResult(client)).isValid(); }));
    EXPECT_EQ(result, Maybe<String>("broadcast"));
    EXPECT_EQ(root->configuration()->get("serverSlashCommand"), Json("ran"));
  });
}

TEST_P(UniverseWorldLocksTest, AdminBroadcastRunsASlashCommand) {
  universe->start();
  connect();
  requireReturns("Running a slash command from adminBroadcast", [&] {
    universe->adminBroadcast("/fixturerecordserver");
    EXPECT_TRUE(waitFor([&] { return root->configuration()->get("serverSlashCommand") == Json("ran"); }));
  });
}

// /setweather with a coordinate waits for that world. The fixture client never
// creates a player entity, so a command that needs executeForClient cannot
// succeed. Connecting starts the planet, so the init gate is set first. That
// init broadcasts a slash command while the weather command is still waiting.
// The nested command must run; throwing and catching it would hide the residual.
TEST_P(UniverseWorldLocksTest, WorldScriptCanBroadcastASlashCommandWhileACommandWaits) {
  universe->start();
  set("broadcast", "/fixturerecordserver");
  set("gate", "init planet");
  auto client = connect();
  universe->setAdmin(client.id, true);
  requireReturns("Running a command while the planet broadcasts a slash command", [&] {
    sendCommand(client, strf("/setweather clear {}", Planet.id()));
    EXPECT_TRUE(reached("init planet"));
    letThreadsBlock();
    EXPECT_FALSE(takeCommandResult(client).isValid());
    EXPECT_NE(root->configuration()->get("broadcastDone"), Json(true));
    EXPECT_NE(root->configuration()->get("serverSlashCommand"), Json("ran"));
    open();
    EXPECT_TRUE(waitFor([&] { return root->configuration()->get("broadcastDone") == Json(true); }));
    EXPECT_TRUE(waitFor([&] { return root->configuration()->get("serverSlashCommand") == Json("ran"); }));
    Maybe<String> result;
    EXPECT_TRUE(waitFor([&] { return (result = takeCommandResult(client)).isValid(); }));
    EXPECT_EQ(result, Maybe<String>(strf("set weather for {} to clear", Planet)));
  });
}

// processChat must not take the Lua lock while it holds the main lock. A
// joining client runs acceptConnection with the Lua lock and then takes the
// main lock. The warp keeps the universe thread past updateLua, so chat is
// processed on the same tick after the world gate opens.
TEST_P(UniverseWorldLocksTest, ChatScriptsDoNotTakeTheLuaLockWhileHoldingTheMainLock) {
  universe->start();
  auto client = connect();
  openInstance(FirstInstance);
  requireReturns("Processing chat while a joining client holds the Lua lock", [&] {
    warpAndStopAt(client, WarpToWorld(FirstInstance), updateOf(FirstInstance));
    set("acceptGate", "acceptConnection");
    sendCommand(client, "lock-order");
    auto joining = requestConnection();
    EXPECT_TRUE(reachedAccept());
    letThreadsBlock();
    EXPECT_FALSE(sawBroadcast(client, "lock-order"));
    open();
    EXPECT_TRUE(waitFor([&] { return universe->clientWorld(client.id) == WorldId(FirstInstance); }));
    // Give processChat time to wait for the Lua lock the joining client holds.
    letThreadsBlock();
    EXPECT_FALSE(sawBroadcast(client, "lock-order"));
    openAccept();
    joining = finishConnection(joining);
    EXPECT_TRUE(waitFor([&] { return root->configuration()->get("acceptCalledMain") == Json(true); }));
    EXPECT_TRUE(waitFor([&] { return sawBroadcast(client, "lock-order"); }));
    EXPECT_TRUE(waitFor([&] { return universe->clientWorld(joining.id) == joining.ship(); }));
  });
}

// The RPC copies the world and waits without the client mutex. If the player
// leaves that world during the wait, the copied world must not keep the action
// and containerPutItems must return the items that were not placed.
TEST_P(UniverseWorldLocksTest, RpcDoesNotApplyOnAWorldThePlayerAlreadyLeft) {
  WorldServerPtr worldServer;
  WorldServerThreadPtr worldThread;
  requireReturns("Preparing a world for the client RPC", [&] {
    worldServer = make_shared<WorldServer>(Vec2U(2048, 256), File::ephemeralFile());
    worldThread = make_shared<WorldServerThread>(worldServer, InstanceWorldId("rpc-world"));
  });

  ServerClientContext context(1, {}, NetCompatibilityRules(), Uuid(), "player", "fixture", false, {}, "");
  context.setPlayerWorld(worldThread);

  auto holdWorld = [&](std::atomic<bool>& holding, std::atomic<bool>& release) {
    return std::thread([&] {
      worldThread->executeAction([&](WorldServerThread*, WorldServer*) {
        holding = true;
        while (!release.load())
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
      });
    });
  };
  struct ReleaseAndJoin {
    std::atomic<bool>& release;
    std::thread holder;
    std::thread caller;
    ReleaseAndJoin(std::atomic<bool>& release, std::thread holder)
      : release(release), holder(std::move(holder)) {}
    ~ReleaseAndJoin() {
      release = true;
      if (caller.joinable())
        caller.join();
      if (holder.joinable())
        holder.join();
    }
  };

  requireReturns("Leaving the world while universe.setFlag waits", [&] {
    JsonRpc setFlagRpc;
    auto setFlagPromise = setFlagRpc.invokeRemote("universe.setFlag", "rpc-left-world");
    ByteArray setFlagRequest = setFlagRpc.send();

    std::atomic<bool> holding{false};
    std::atomic<bool> release{false};
    std::atomic<bool> setFlagDone{false};
    ReleaseAndJoin threads(release, holdWorld(holding, release));
    ASSERT_TRUE(waitFor([&] { return holding.load(); }));

    threads.caller = std::thread([&] {
      context.readUpdate(setFlagRequest);
      setFlagDone = true;
    });
    letThreadsBlock();
    EXPECT_FALSE(setFlagDone.load());
    EXPECT_FALSE(context.isAdmin());
    context.writeUpdate();
    context.clearPlayerWorld();
    EXPECT_FALSE(worldServer->universeSettings()->flags().contains("rpc-left-world"));
    release = true;
    threads.caller.join();
    threads.holder.join();
    EXPECT_TRUE(setFlagDone.load());
    EXPECT_FALSE(worldServer->universeSettings()->flags().contains("rpc-left-world"));
    deliverRpc(context, setFlagRpc);
    EXPECT_TRUE(setFlagPromise.finished());
  });

  context.setPlayerWorld(worldThread);
  Json items = JsonArray{JsonObject{{"name", "rpcfixture"}, {"count", 1}}};
  requireReturns("Leaving the world while world.containerPutItems waits", [&] {
    JsonRpc putRpc;
    auto putPromise = putRpc.invokeRemote("world.containerPutItems", JsonObject{{"entityId", 1}, {"items", items}});
    ByteArray putRequest = putRpc.send();

    std::atomic<bool> holding{false};
    std::atomic<bool> release{false};
    std::atomic<bool> putDone{false};
    ReleaseAndJoin threads(release, holdWorld(holding, release));
    ASSERT_TRUE(waitFor([&] { return holding.load(); }));

    threads.caller = std::thread([&] {
      context.readUpdate(putRequest);
      putDone = true;
    });
    letThreadsBlock();
    EXPECT_FALSE(putDone.load());
    context.clearPlayerWorld();
    release = true;
    threads.caller.join();
    threads.holder.join();
    EXPECT_TRUE(putDone.load());
    deliverRpc(context, putRpc);
    ASSERT_TRUE(putPromise.finished());
    ASSERT_TRUE(putPromise.succeeded());
    EXPECT_EQ(putPromise.result()->toArray().size(), 1u);
    EXPECT_EQ(putPromise.result()->toArray()[0].getString("name"), "rpcfixture");
  });

  context.setPlayerWorld(worldThread);
  JsonRpc stayRpc;
  auto stayPromise = stayRpc.invokeRemote("universe.setFlag", "rpc-stayed-world");
  context.readUpdate(stayRpc.send());
  EXPECT_TRUE(worldServer->universeSettings()->flags().contains("rpc-stayed-world"));
  deliverRpc(context, stayRpc);
  EXPECT_TRUE(stayPromise.finished());
}

// /nick stays in ChatProcessor and does not go through userCommand. A server
// origin is not in m_clients, so renick used to throw MapException.
TEST_P(UniverseWorldLocksTest, ServerOriginNickDoesNotThrowOrRenameAClient) {
  universe->start();
  auto client = connect();
  auto before = universe->clientNick(client.id);
  requireReturns("Broadcasting /nick from the server", [&] {
    universe->adminBroadcast("/nick ServerAlias");
  });
  EXPECT_EQ(universe->clientNick(client.id), before);
  EXPECT_EQ(universe->clientNick(ServerConnectionId), String("server"));
  EXPECT_FALSE(universe->findNick("ServerAlias").isValid());
  EXPECT_TRUE(universe->isConnectedClient(client.id));
  letThreadsBlock();
  EXPECT_FALSE(sawBroadcast(client, "/nick ServerAlias"));

  requireReturns("Renaming the connected client", [&] {
    sendCommand(client, "/nick RenamedFixture");
    EXPECT_TRUE(waitFor([&] { return universe->clientNick(client.id) == "RenamedFixture"; }));
  });
}

// whisper and adminWhisper used to call m_clients.get on a destination that is
// not a chat client. ServerConnectionId is not in m_clients. /w server stays a
// command reply and must not start throwing.
TEST_P(UniverseWorldLocksTest, WhisperDoesNotThrowWhenAChatClientIsMissing) {
  universe->start();
  auto client = connect();
  auto other = connect();
  auto otherNick = universe->clientNick(other.id);
  auto before = universe->clientNick(client.id);

  requireReturns("Whispering a destination that is not a chat client", [&] {
    universe->adminWhisper(ServerConnectionId, "hello server");
    auto serverId = universe->findNick("server");
    EXPECT_TRUE(serverId.isValid());
    if (serverId.isValid()) {
      EXPECT_EQ(*serverId, ServerConnectionId);
      universe->adminWhisper(*serverId, "hello findNick");
    }
  });

  EXPECT_EQ(universe->clientNick(client.id), before);
  EXPECT_EQ(universe->clientNick(ServerConnectionId), String("server"));
  EXPECT_FALSE(universe->isConnectedClient(ServerConnectionId));
  EXPECT_TRUE(universe->isConnectedClient(client.id));
  EXPECT_TRUE(universe->isConnectedClient(other.id));
  EXPECT_EQ(universe->numberOfClients(), 2u);
  letThreadsBlock();
  EXPECT_FALSE(sawWhisper(client, "hello server"));
  EXPECT_FALSE(sawWhisper(other, "hello findNick"));

  requireReturns("Answering /w server without throwing", [&] {
    sendCommand(client, "/w server hello");
    Maybe<String> result;
    EXPECT_TRUE(waitFor([&] { return (result = takeCommandResult(client)).isValid(); }));
    EXPECT_EQ(result, Maybe<String>("No such nick server"));
  });

  requireReturns("Whispering a connected player from the server", [&] {
    universe->adminWhisper(client.id, "admin hello");
    EXPECT_TRUE(waitFor([&] { return sawWhisper(client, "admin hello"); }));
  });

  requireReturns("Whispering a connected player from another player", [&] {
    sendCommand(client, strf("/w {} player hello", otherNick));
    bool otherSaw = false;
    bool clientSaw = false;
    EXPECT_TRUE(waitFor([&] {
      otherSaw = otherSaw || sawWhisper(other, "player hello");
      clientSaw = clientSaw || sawWhisper(client, "player hello");
      return otherSaw && clientSaw;
    }));
  });

  requireReturns("Renaming the connected client after the whisper checks", [&] {
    sendCommand(client, "/nick StillRenamed");
    EXPECT_TRUE(waitFor([&] { return universe->clientNick(client.id) == "StillRenamed"; }));
  });
}

// A server-origin slash command runs, but ServerConnectionId is not in
// m_clients. The reply used to be dropped because there was no destination
// client. The destination is the server log. Inventing a player or sending
// that reply to a connected client would change chat.
TEST_P(UniverseWorldLocksTest, ServerOriginCommandReplyGoesToTheLogAndNotToAClient) {
  class CommandLog : public LogSink {
  public:
    void log(char const* message, LogLevel) override {
      MutexLocker locker(mutex);
      lines.append(String(message));
    }

    bool saw(String const& text) {
      MutexLocker locker(mutex);
      for (auto const& line : lines) {
        if (line.contains(text))
          return true;
      }
      return false;
    }

    Mutex mutex;
    StringList lines;
  };

  auto log = make_shared<CommandLog>();
  Logger::addSink(log);
  struct RemoveSink {
    LogSinkPtr sink;
    ~RemoveSink() { Logger::removeSink(sink); }
  } removeSink{log};

  universe->start();
  auto client = connect();
  auto other = connect();
  auto before = universe->clientNick(client.id);

  requireReturns("Running a server-origin command that returns a result", [&] {
    universe->adminBroadcast("/fixturerecordserver");
    EXPECT_TRUE(waitFor([&] { return root->configuration()->get("serverSlashCommand") == Json("ran"); }));
    EXPECT_TRUE(waitFor([&] { return log->saw("Server command: ran"); }));
  });

  requireReturns("Answering a server-origin /w server without a chat client", [&] {
    universe->adminBroadcast("/w server hello");
    EXPECT_TRUE(waitFor([&] { return log->saw("Server command: No such nick server"); }));
  });

  EXPECT_EQ(universe->clientNick(client.id), before);
  EXPECT_EQ(universe->clientNick(ServerConnectionId), String("server"));
  EXPECT_FALSE(universe->isConnectedClient(ServerConnectionId));
  EXPECT_TRUE(universe->isConnectedClient(client.id));
  EXPECT_TRUE(universe->isConnectedClient(other.id));
  EXPECT_EQ(universe->numberOfClients(), 2u);
  letThreadsBlock();
  EXPECT_FALSE(sawCommandResult(client, "ran"));
  EXPECT_FALSE(sawCommandResult(other, "ran"));
  EXPECT_FALSE(sawCommandResult(client, "No such nick server"));
  EXPECT_FALSE(sawCommandResult(other, "No such nick server"));

  requireReturns("Keeping /nick, whisper and /w server on the tip", [&] {
    universe->adminBroadcast("/nick ServerAlias");
    EXPECT_EQ(universe->clientNick(client.id), before);
    EXPECT_FALSE(universe->findNick("ServerAlias").isValid());

    universe->adminWhisper(client.id, "admin hello");
    EXPECT_TRUE(waitFor([&] { return sawWhisper(client, "admin hello"); }));

    sendCommand(client, "/w server hello");
    Maybe<String> result;
    EXPECT_TRUE(waitFor([&] { return (result = takeCommandResult(client)).isValid(); }));
    EXPECT_EQ(result, Maybe<String>("No such nick server"));

    sendCommand(client, "/nick StillRenamed");
    EXPECT_TRUE(waitFor([&] { return universe->clientNick(client.id) == "StillRenamed"; }));
  });
}
