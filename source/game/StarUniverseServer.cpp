#include "StarUniverseServer.hpp"
#include "StarWorkerPool.hpp"
#include "StarTime.hpp"
#include "StarAiDatabase.hpp"
#include "StarAssets.hpp"
#include "StarBiomeDatabase.hpp"
#include "StarCelestialDatabase.hpp"
#include "StarChatProcessor.hpp"
#include "StarCommandProcessor.hpp"
#include "StarConfiguration.hpp"
#include "StarEncode.hpp"
#include "StarFile.hpp"
#include "StarJsonExtra.hpp"
#include "StarLogging.hpp"
#include "StarRoot.hpp"
#include "StarSecureRandom.hpp"
#include "StarSha256.hpp"
#include "StarSky.hpp"
#include "StarStateFile.hpp"
#include "StarTcp.hpp"
#include "StarTeamManager.hpp"
#include "StarUniverseServerLuaBindings.hpp"
#include "StarCelestialLuaBindings.hpp"
#include "StarVersioningDatabase.hpp"
#include "StarWorldFileRecovery.hpp"
#include "StarExplorationProfile.hpp"
#include "StarTrace.hpp"
#include "StarStoryTrace.hpp"

namespace Star {

namespace {

  int64_t const PendingSystemWorldTimeout = 10000;
  String const ShipFailedMessage = "Your ship could not be opened. Nothing in it was lost.";

  Map<InstanceWorldId, pair<int64_t, int64_t>> parseTempWorldIndex(Json const& store) {
    Map<InstanceWorldId, pair<int64_t, int64_t>> index;
    for (auto const& p : store.iterateObject())
      index.insert(parseWorldId(p.first).get<InstanceWorldId>(), {(int64_t)p.second.get(0).toUInt(), (int64_t)p.second.get(1).toUInt()});
    return index;
  }

}

UniverseServer::UniverseServer(String const& storageDir, bool const& isLocal)
    : Thread("UniverseServer"),
      m_workerPool("UniverseServerWorkerPool"),
      m_systemWorldPool("UniverseServerSystemWorldPool"),
      m_clients(MinClientConnectionId, MaxClientConnectionId) {
  m_isLocal = isLocal;
  
  String const LockFile = "universe.lock";
  
  m_storageDirectory = storageDir;
  if (!File::isDirectory(m_storageDirectory)) {
    Logger::info("UniverseServer: Creating universe storage directory");
    File::makeDirectory(m_storageDirectory);
  }

  auto& root = Root::singleton();
  auto assets = root.assets();
  auto configuration = root.configuration();

  if (auto assetsDigestOverride = configuration->get("serverOverrideAssetsDigest").optString()) {
    m_assetsDigest = hexDecode(*assetsDigestOverride);
    Logger::info("UniverseServer: Overriding assets digest as '{}'", *assetsDigestOverride);
  } else {
    m_assetsDigest = assets->digest();
  }

  startLuaScripts();
  m_storyProfile = ExplorationProfile::create("universeScripts");

  Logger::info("UniverseServer: Acquiring universe lock file");

  m_storageDirectoryLock = LockFile::acquireLock(File::relativeTo(m_storageDirectory, LockFile));
  if (!m_storageDirectoryLock)
    throw UniverseServerException("Could not acquire lock for the universe directory");

  if (configuration->get("clearUniverseFiles").toBool()) {
    Logger::info("UniverseServer: Clearing all universe files");
    for (auto file : File::dirList(storageDir)) {
      if (!file.second && file.first != LockFile)
        File::remove(File::relativeTo(storageDir, file.first));
    }
  }

  m_celestialDatabase = make_shared<CelestialMasterDatabase>(File::relativeTo(m_storageDirectory, "universe.chunks"));

  Logger::info("UniverseServer: Loading settings");
  loadSettings();
  loadTempWorldIndex();
  m_lastClockUpdateSent = 0.0;
  m_stop = false;
  m_tcpState = TcpState::No;
  m_storageTriggerDeadline = 0;
  m_clearBrokenWorldsDeadline = 0;

  m_maxPlayers = configuration->get("maxPlayers").toUInt();

  auto universeConfig = assets->json("/universe_server.config");

  for (auto const& pair : universeConfig.get("speciesShips").iterateObject())
    m_speciesShips[pair.first] = jsonToStringList(pair.second);

  m_teamManager = make_shared<TeamManager>();
  m_workerPool.start(universeConfig.getUInt("workerPoolThreads"));
  m_systemWorldPool.start(1);

  m_commandProcessor = make_shared<CommandProcessor>(this);
  m_chatProcessor = make_shared<ChatProcessor>();
  m_chatProcessor->setCommandHandler(bind(&CommandProcessor::userCommand, m_commandProcessor.get(), _1, _2, _3));

  size_t networkWorkerThreads = universeConfig.optUInt("networkWorkerThreads").value(0);
  m_connectionServer = make_shared<UniverseConnectionServer>(
    bind(&UniverseServer::packetsReceived, this, _1, _2, _3),
    networkWorkerThreads);

  m_pause = make_shared<atomic<bool>>(false);

  m_secureWarps = Root::singleton().configuration()->getPath("security.secureWarps").optBool().value(true);
}

UniverseServer::~UniverseServer() {
  stop();
  stopLua();
  join();
  RecursiveMutexLocker storyProfileLocker(m_luaLock);
  if (m_storyProfile)
    m_storyProfile->report(true);
  storyProfileLocker.unlock();
  m_workerPool.stop();
  m_systemWorldPool.stop();

  RecursiveMutexLocker locker(m_mainLock);
  WriteLocker clientsLocker(m_clientsLock);

  m_connectionServer->removeAllConnections();
  m_deadConnections.clear();

  // Make sure that all world threads and net sockets (and associated threads)
  // are shutdown before other member destruction.
  m_clients.clear();
  m_worlds.clear();
}

void UniverseServer::setListeningTcp(bool listenTcp) {
  if (!listenTcp || m_tcpState != TcpState::Fuck)
    m_tcpState = listenTcp ? TcpState::Yes : TcpState::No;
}

void UniverseServer::addClient(UniverseConnection remoteConnection) {
  RecursiveMutexLocker acceptThreadsLocker(m_connectionAcceptThreadsMutex);
  // Binding requires us to make the given lambda copy constructible, so the
  // make_shared is requried here.
  m_connectionAcceptThreads.append(Thread::invoke("UniverseServer::acceptConnection", [this, conn = make_shared<UniverseConnection>(std::move(remoteConnection))]() {
    acceptConnection(std::move(*conn), {});
  }));
}

UniverseConnection UniverseServer::addLocalClient() {
  auto pair = LocalPacketSocket::openPair();
  addClient(UniverseConnection(std::move(pair.first)));
  return UniverseConnection(std::move(pair.second));
}

void UniverseServer::stop() {
  m_stop = true;
}

void UniverseServer::setPause(bool pause) {
  auto applyPause = [this](bool pause) {
    *m_pause = pause;
    if (pause)
      m_universeClock->stop();
    else
      m_universeClock->start();

    List<WorldId> worldIds;
    {
      RecursiveMutexLocker locker(m_mainLock);
      worldIds = m_worlds.keys();
    }
    // World scripts can call the universe, so these waits must not hold its locks.
    for (auto const& worldId : worldIds) {
      WorldServerThreadPtr world;
      {
        RecursiveMutexLocker locker(m_mainLock);
        world = getWorld(worldId);
      }
      if (world)
        world->executeAction([pause](WorldServerThread*, WorldServer* world) { world->setPause(pause); });
    }
  };

  {
    ReadLocker clientsLocker(m_clientsLock);
    // Pausing is disabled for multiplayer
    if (m_clients.size() > 1)
      pause = false;

    if (pause == *m_pause)
      return;
  }

  applyPause(pause);

  List<ConnectionId> clientIds;
  bool multiplayerJoined = false;
  {
    ReadLocker clientsLocker(m_clientsLock);
    // A second client can join while the worlds are paused without the locks.
    multiplayerJoined = pause && m_clients.size() > 1;
    if (!multiplayerJoined)
      clientIds = m_clients.keys();
  }
  if (multiplayerJoined) {
    applyPause(false);
    ReadLocker clientsLocker(m_clientsLock);
    clientIds = m_clients.keys();
  }

  bool paused = *m_pause;
  for (auto clientId : clientIds)
    m_connectionServer->sendPackets(clientId, {make_shared<PausePacket>(paused, GlobalTimescale)});
}

void UniverseServer::setTimescale(float timescale) {
  ReadLocker clientsLocker(m_clientsLock);
  GlobalTimescale = timescale;
  for (auto& p : m_clients)
    m_connectionServer->sendPackets(p.first, {make_shared<PausePacket>(*m_pause, GlobalTimescale)});
}

void UniverseServer::setTickRate(float tickRate) {
  ServerGlobalTimestep = 1.0f / tickRate;
}

List<WorldId> UniverseServer::activeWorlds() const {
  RecursiveMutexLocker locker(m_mainLock);
  return m_worlds.keys();
}

bool UniverseServer::isWorldActive(WorldId const& worldId) const {
  RecursiveMutexLocker locker(m_mainLock);
  return m_worlds.contains(worldId);
}

List<ConnectionId> UniverseServer::clientIds() const {
  ReadLocker clientsLocker(m_clientsLock);
  return m_clients.keys();
}

List<pair<ConnectionId, int64_t>> UniverseServer::clientIdsAndCreationTime() const {
  List<pair<ConnectionId, int64_t>> result;
  ReadLocker clientsLocker(m_clientsLock);
  result.reserve(m_clients.size());
  for (auto& pair : m_clients)
    result.emplaceAppend(pair.first, pair.second->creationTime());
  return result;
}

size_t UniverseServer::numberOfClients() const {
  ReadLocker clientsLocker(m_clientsLock);
  return m_clients.size();
}

uint32_t UniverseServer::maxClients() const {
  return m_maxPlayers;
}

bool UniverseServer::isConnectedClient(ConnectionId clientId) const {
  ReadLocker clientsLocker(m_clientsLock);
  return m_clients.contains(clientId);
}

String UniverseServer::clientDescriptor(ConnectionId clientId) const {
  ReadLocker clientsLocker(m_clientsLock);
  if (auto clientContext = m_clients.value(clientId))
    return clientContext->descriptiveName();
  else
    return "disconnected_client";
}

unsigned UniverseServer::clientConnectionVersion(ConnectionId clientId) const {
  ReadLocker clientsLocker(m_clientsLock);
  if (auto clientContext = m_clients.value(clientId))
    return clientContext->netRules().version();
  else
    return 0;
}

String UniverseServer::clientNick(ConnectionId clientId) const {
  return m_chatProcessor->connectionNick(clientId);
}

Maybe<ConnectionId> UniverseServer::findNick(String const& nick) const {
  return m_chatProcessor->findNick(nick);
}

String UniverseServer::clientAccount(ConnectionId clientId) const {
  ReadLocker clientsLocker(m_clientsLock);
  if (auto clientContext = m_clients.value(clientId)) {
    if (!clientContext->account().empty())
      return clientContext->account();
  }
  return "<anonymous>";
}


Maybe<Uuid> UniverseServer::uuidForClient(ConnectionId clientId) const {
  ReadLocker clientsLocker(m_clientsLock);
  if (auto clientContext = m_clients.value(clientId))
    return clientContext->playerUuid();
  return {};
}

Maybe<ConnectionId> UniverseServer::clientForUuid(Uuid const& uuid) const {
  ReadLocker clientsLocker(m_clientsLock);
  return getClientForUuid(uuid);
}

void UniverseServer::adminBroadcast(String const& text) {
  m_chatProcessor->adminBroadcast(text);
}

void UniverseServer::adminWhisper(ConnectionId clientId, String const& text) {
  m_chatProcessor->adminWhisper(clientId, text);
}

ServerCommandResult UniverseServer::adminCommand(String text) {
  String command = text.extract();
  return m_commandProcessor->adminCommand(command, text);
}

bool UniverseServer::isAdmin(ConnectionId clientId) const {
  ReadLocker clientsLocker(m_clientsLock);
  if (auto clientContext = m_clients.value(clientId))
    return clientContext->isAdmin();
  return false;
}

bool UniverseServer::canBecomeAdmin(ConnectionId clientId) const {
  ReadLocker clientsLocker(m_clientsLock);
  if (auto clientContext = m_clients.value(clientId))
    return clientContext->canBecomeAdmin();
  return false;
}

void UniverseServer::setAdmin(ConnectionId clientId, bool admin) {
  ReadLocker clientsLocker(m_clientsLock);
  if (auto clientContext = m_clients.value(clientId))
    clientContext->setAdmin(admin);
}

bool UniverseServer::serverDebug(ConnectionId clientId) const {
  ReadLocker clientsLocker(m_clientsLock);
  if (auto clientContext = m_clients.value(clientId))
    return clientContext->serverDebug();
  return false;
}

void UniverseServer::setServerDebug(ConnectionId clientId, bool serverDebug) {
  ReadLocker clientsLocker(m_clientsLock);
  if (auto clientContext = m_clients.value(clientId))
    clientContext->setServerDebug(serverDebug);
}

bool UniverseServer::isLocal(ConnectionId clientId) const {
  ReadLocker clientsLocker(m_clientsLock);
  if (auto clientContext = m_clients.value(clientId))
    return !clientContext->remoteAddress();
  return false;
}

bool UniverseServer::isPvp(ConnectionId clientId) const {
  ReadLocker clientsLocker(m_clientsLock);
  if (auto clientContext = m_clients.value(clientId))
    return clientContext->team().type == TeamType::PVP;
  return false;
}

void UniverseServer::setPvp(ConnectionId clientId, bool pvp) {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);
  if (auto clientContext = m_clients.value(clientId)) {
    if (pvp) {
      TeamNumber pvpTeam = m_teamManager->getPvpTeam(clientContext->playerUuid());
      if (pvpTeam == 0)
        pvpTeam = soloPvpTeam(clientId);
      clientContext->setTeam(EntityDamageTeam(TeamType::PVP, pvpTeam));
    } else
      clientContext->setTeam(EntityDamageTeam(TeamType::Friendly));
  }
}

RpcPromise<Json> UniverseServer::sendWorldMessage(WorldId const& worldId, String const& message, JsonArray const& args) {
  auto pair = RpcPromise<Json>::createPair();
  RecursiveMutexLocker locker(m_mainLock);
  WorldServerThread::Message queued{message, args, pair.second};
  if (m_storyProfile) {
    queued.traceId = StoryTrace::currentOrNext();
    queued.queuedAtMicroseconds = Time::monotonicMicroseconds();
  }
  m_pendingWorldMessages[worldId].push_back(std::move(queued));
  return pair.first;
}

void UniverseServer::clientWarpPlayer(ConnectionId clientId, WarpAction action, bool deploy) {
  RecursiveMutexLocker locker(m_mainLock);
  m_pendingPlayerWarps[clientId] = pair<WarpAction, bool>(std::move(action), std::move(deploy));
}

void UniverseServer::clientFlyShip(ConnectionId clientId, Vec3I const& system, SystemLocation const& location, Json const& settings) {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);

  if (m_pendingFlights.contains(clientId) || m_queuedFlights.contains(clientId))
    return;

  auto clientContext = m_clients.get(clientId);
  if (!clientContext)
    return;

  if (system == Vec3I()) {
    m_pendingFlights.set(clientId, make_tuple(Vec3I(), SystemLocation(), settings));// find starter world
    return;
  }

  auto clientSystem = clientContext->systemWorld();
  bool sameSystem = clientSystem && clientSystem->location() == system;
  bool sameLocation = clientSystem && clientSystem->clientShipLocation(clientId) == location;
  if (m_pendingArrivals.contains(clientId) && sameSystem && location && !sameLocation) {
    // for continuing flight within a system, set the new destination immediately
    clientSystem->setClientDestination(clientId, location);
    return;
  }

  // don't switch systems while already flying
  if (!m_pendingArrivals.contains(clientId) || sameSystem)
    m_pendingFlights.set(clientId, make_tuple(system, location, settings));
}

WorldId UniverseServer::clientWorld(ConnectionId clientId) const {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);
  if (auto clientContext = m_clients.value(clientId))
    return clientContext->playerWorldId();
  return WorldId();
}

CelestialCoordinate UniverseServer::clientShipCoordinate(ConnectionId clientId) const {
  ReadLocker clientsLocker(m_clientsLock);
  if (auto clientContext = m_clients.value(clientId))
    return clientContext->shipCoordinate();
  return CelestialCoordinate();
}

ClockPtr UniverseServer::universeClock() const {
  return m_universeClock;
}

UniverseSettingsPtr UniverseServer::universeSettings() const {
  return m_universeSettings;
}

CelestialDatabasePtr UniverseServer::celestialDatabase() {
  return m_celestialDatabase;
}

bool UniverseServer::executeForClient(ConnectionId clientId, function<void(WorldServer*, PlayerPtr)> action) {
  WorldServerThreadPtr currentWorld;
  {
    RecursiveMutexLocker locker(m_mainLock);
    ReadLocker clientsLocker(m_clientsLock);
    if (auto clientContext = m_clients.value(clientId))
      currentWorld = clientContext->playerWorld();
  }
  if (!currentWorld)
    return false;

  // The command and any script it runs can call the universe. Do not hold its
  // locks while waiting for the world, and do not take them inside the action.
  bool success = false;
  currentWorld->executeAction([clientId, action, &success](WorldServerThread*, WorldServer* worldServer) {
    if (auto player = worldServer->clientPlayer(clientId)) {
      action(worldServer, player);
      success = true;
    }
  });
  return success;
}

void UniverseServer::disconnectClient(ConnectionId clientId, String const& reason) {
  RecursiveMutexLocker locker(m_mainLock);
  m_pendingDisconnections.add(clientId, reason);
}

void UniverseServer::banUser(ConnectionId clientId, String const& reason, pair<bool, bool> banType, Maybe<int> timeout) {
  RecursiveMutexLocker locker(m_mainLock);

  if (timeout)
    doTempBan(clientId, reason, banType, *timeout);
  else
    doPermBan(clientId, reason, banType);

  m_pendingDisconnections.add(clientId, reason);
}

bool UniverseServer::unbanUuid(String const& uuidString) {
  RecursiveMutexLocker locker(m_mainLock);

  bool entryFound = false;

  auto config = Root::singleton().configuration();
  auto bannedUuids = config->get("bannedUuids").toArray();

  eraseWhere(bannedUuids, [&](Json const& entry) {
    if (entry.getString("uuid") == uuidString) {
      entryFound = true;
      return true;
    }
    return false;
  });
  config->set("bannedUuids", bannedUuids);

  eraseWhere(m_tempBans, [&](TimeoutBan const& b) {
    if (b.uuid && b.uuid->hex() == uuidString) {
      entryFound = true;
      return true;
    }
    return false;
  });

  return entryFound;
}

bool UniverseServer::unbanIp(String const& addressString) {
  RecursiveMutexLocker locker(m_mainLock);

  auto addressLookup = HostAddress::lookup(addressString);
  if (addressLookup.isLeft()) {
    return false;
  } else {
    HostAddress address = std::move(addressLookup.right());
    String cleanAddressString = toString(address);

    bool entryFound = false;

    auto config = Root::singleton().configuration();
    auto bannedIPs = config->get("bannedIPs").toArray();
    eraseWhere(bannedIPs, [&](Json const& entry) {
      if (entry.getString("ip") == cleanAddressString) {
        entryFound = true;
        return true;
      }
      return false;
    });
    config->set("bannedIPs", bannedIPs);

    eraseWhere(m_tempBans, [&](TimeoutBan const& b) {
      if (b.ip && b.ip.value() == address) {
        entryFound = true;
        return true;
      }
      return false;
    });

    return entryFound;
  }
}

bool UniverseServer::updatePlanetType(CelestialCoordinate const& coordinate, String const& newType, String const& weatherBiome) {
  RecursiveMutexLocker locker(m_mainLock);

  if (!coordinate.isNull() && m_celestialDatabase->coordinateValid(coordinate)) {
    if (auto celestialParameters = m_celestialDatabase->parameters(coordinate)) {
      if (auto terrestrialParameters = as<TerrestrialWorldParameters>(celestialParameters->visitableParameters())) {
        auto newTerrestrialParameters = make_shared<TerrestrialWorldParameters>(*terrestrialParameters);
        newTerrestrialParameters->typeName = newType;

        auto biomeDatabase = Root::singleton().biomeDatabase();
        auto newWeatherPool = biomeDatabase->biomeWeathers(weatherBiome, celestialParameters->seed(), terrestrialParameters->threatLevel);
        newTerrestrialParameters->weatherPool = newWeatherPool;

        newTerrestrialParameters->terraformed = true;

        celestialParameters->setVisitableParameters(newTerrestrialParameters);

        m_celestialDatabase->updateParameters(coordinate, *celestialParameters);

        ReadLocker clientsLocker(m_clientsLock);

        for (auto clientId : m_clients.keys())
          m_connectionServer->sendPackets(clientId, {make_shared<PlanetTypeUpdatePacket>(coordinate)});

        return true;
      }
    }
  }

  return false;
}

bool UniverseServer::setWeather(CelestialCoordinate const& coordinate, String const& weatherName, bool force) {
  if (!coordinate.isNull() && m_celestialDatabase->coordinateValid(coordinate)) {
    if (auto world = createWorld(CelestialWorldId(coordinate))) {
      world->executeAction([weatherName, force](WorldServerThread*, WorldServer* ws) { ws->setWeather(weatherName, force); });
      return true;
    }
  }

  return false;
}

StringList UniverseServer::weatherList(CelestialCoordinate const& coordinate) {
  StringList result;
  if (!coordinate.isNull() && m_celestialDatabase->coordinateValid(coordinate)) {
    if (auto world = createWorld(CelestialWorldId(coordinate))) {
      world->executeAction([&result](WorldServerThread*, WorldServer* ws) { result = ws->weatherList(); });
    }
  }

  return result;
}

bool UniverseServer::sendPacket(ConnectionId clientId, PacketPtr packet) {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);
  if (m_clients.contains(clientId)) {
    clientsLocker.unlock();
    m_connectionServer->sendPackets(clientId, {packet});
    return true;
  }
  return false;
}

void UniverseServer::run() {
  Logger::info("UniverseServer: Starting UniverseServer with UUID: {}", m_universeSettings->uuid().hex());

  int mainWakeupInterval = Root::singleton().assets()->json("/universe_server.config:mainWakeupInterval").toInt();

  TcpServerPtr tcpServer;

  while (!m_stop) {
    if (m_tcpState == TcpState::Yes && !tcpServer) {
      auto& root = Root::singleton();
      auto configuration = root.configuration();
      auto assets = root.assets();
      HostAddressWithPort bindAddress(configuration->get("gameServerBind").toString(), configuration->get("gameServerPort").toUInt());
      unsigned maxPendingConnections = assets->json("/universe_server.config:maxPendingConnections").toInt();

      Logger::info("UniverseServer: listening for incoming TCP connections on {}", bindAddress);

      try {
        tcpServer = make_shared<TcpServer>(bindAddress);
        tcpServer->setAcceptCallback([this, maxPendingConnections](TcpSocketPtr socket) {
          RecursiveMutexLocker acceptThreadsLocker(m_connectionAcceptThreadsMutex);
          if (m_connectionAcceptThreads.size() < maxPendingConnections) {
            Logger::info("UniverseServer: Connection received from: {}", socket->remoteAddress());
            m_connectionAcceptThreads.append(Thread::invoke("UniverseServer::acceptConnection", [this, socket]() {
              acceptConnection(UniverseConnection(TcpPacketSocket::open(socket)), socket->remoteAddress().address());
            }));
          } else {
            Logger::warn("UniverseServer: maximum pending connections, dropping connection from: {}", socket->remoteAddress().address());
          }
        });
      } catch (StarException const& e) {
        Logger::error("UniverseServer: Error setting up TCP, cannot accept connections: {}", e.what());
        m_tcpState = TcpState::Fuck;
        tcpServer.reset();
      }
    } else if (m_tcpState == TcpState::No && tcpServer) {
      Logger::info("UniverseServer: Not listening for incoming TCP connections");
      tcpServer.reset();
    }

    LogMap::set("universe_time", m_universeClock->time());

    int64_t workStart = WorkerPool::monitoring() ? Time::monotonicMicroseconds() : 0;
    try {
      updateLua();
      processUniverseFlags();
      removeTimedBan();
      sendPendingChat();
      updateTeams();
      updateShips();
      sendClockUpdates();
      kickErroredPlayers();
      reapConnections();
      processPlanetTypeChanges();
      warpPlayers();
      flyShips();
      arriveShips();
      processChat();
      sendClientContextUpdates();
      respondToCelestialRequests();
      clearBrokenWorlds();
      handleWorldMessages();
      handleUniverseMessages();
      shutdownInactiveWorlds();
      doTriggeredStorage();
    } catch (std::exception const& e) {
      Logger::error("UniverseServer: exception caught: {}", outputException(e, true));
    }

    if (workStart)
      WorkerPool::recordDedicatedWork("Universe server", Time::monotonicMicroseconds() - workStart);

    Thread::sleep(mainWakeupInterval);
  }

  Logger::info("UniverseServer: Stopping UniverseServer");

  try {
    m_workerPool.stop();
    m_systemWorldPool.stop();

    if (tcpServer) {
      Logger::info("UniverseServer: Stopping TCP Server");
      tcpServer.reset();
    }

    ReadLocker clientsLocker(m_clientsLock);
    auto clients = m_clients.keys();
    clientsLocker.unlock();
    for (auto clientId : clients)
      doDisconnection(clientId, "ServerShutdown");

    RecursiveMutexLocker locker(m_mainLock);
    auto leftoverWorlds = take(m_worlds);
    saveSettings();
    saveTempWorldIndex();
    locker.unlock();
  } catch (std::exception const& e) {
    Logger::error("UniverseServer: exception caught cleaning up: {}", outputException(e, true));
  }
}

UniverseServer::WorldServerPromise::WorldServerPromise(function<WorkerPoolPromise<WorldServerThreadPtr>(WorldChunks)> producer, RpcPromise<WorldChunks> promise)
  : currentPromise(promise), producer(producer) {}
  
UniverseServer::WorldServerPromise::WorldServerPromise(WorkerPoolPromise<WorldServerThreadPtr> promise)
  : currentPromise(promise) {}
  
bool UniverseServer::WorldServerPromise::done() const {
  if (auto wpp = currentPromise.ptr<WorkerPoolPromise<WorldServerThreadPtr>>()) {
    return wpp->done();
  } else if (auto rpcp = currentPromise.ptr<RpcPromise<WorldChunks>>()) {
    return rpcp->finished();
  }
  return false;
}
bool UniverseServer::WorldServerPromise::poll() {
  if (auto wpp = currentPromise.ptr<WorkerPoolPromise<WorldServerThreadPtr>>()) {
    return wpp->poll();
  } else if (auto rpcp = currentPromise.ptr<RpcPromise<WorldChunks>>()) {
    if (rpcp->finished()) {
      if (rpcp->succeeded()) {
        currentPromise = (*producer)(*rpcp->result());
      } else {
        throw UniverseServerException(strf("UniverseServer: World server promise failed! {}", rpcp->error()));
      }
    }
    return false;
  }
  return false;
}
WorldServerThreadPtr UniverseServer::WorldServerPromise::get() {
  if (auto wpp = currentPromise.ptr<WorkerPoolPromise<WorldServerThreadPtr>>()) {
    return wpp->get();
  }
  return nullptr;
}

void UniverseServer::processUniverseFlags() {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);

  if (auto actions = m_universeSettings->pullPendingFlagActions()) {
    for (auto action : *actions) {
      if (action.is<PlaceDungeonFlagAction>()) {
        auto placeDungeonAction = action.get<PlaceDungeonFlagAction>();
        if (instanceWorldStoredOrActive(placeDungeonAction.targetInstance)) {
          auto worldId = InstanceWorldId(placeDungeonAction.targetInstance);
          m_pendingFlagActions.append(pair<WorldId, UniverseFlagAction>{worldId, placeDungeonAction});
        }
      }
    }
  }

  size_t index = 0;
  while (index < m_pendingFlagActions.size()) {
    auto pending = m_pendingFlagActions[index];
    if (pending.first.is<InstanceWorldId>() && instanceWorldStoredOrActive(pending.first.get<InstanceWorldId>())) {
      // world is stored or active; perform flag actions once it loads
      if (auto maybeTargetWorld = triggerWorldCreation(pending.first)) {
        if (auto targetWorld = maybeTargetWorld.value()) {
          clientsLocker.unlock();
          locker.unlock();
          if (pending.second.is<PlaceDungeonFlagAction>()) {
            auto placeDungeonAction = pending.second.get<PlaceDungeonFlagAction>();
            // Placing the dungeon waits for the world. Its scripts can call the universe.
            targetWorld->executeAction([&](WorldServerThread*, WorldServer* worldServer) {
              worldServer->placeDungeon(placeDungeonAction.dungeonId, placeDungeonAction.targetPosition, 0);
            });
          }
          locker.lock();
          clientsLocker.lock();
          // This list only changes on the server thread, so the entry is still here.
          m_pendingFlagActions.eraseAt(index);
          continue;
        }
      }
      ++index;
    } else {
      // world hasn't yet been created; flag actions will be handled by normal creation
      m_pendingFlagActions.eraseAt(index);
    }
  }
}

void UniverseServer::sendPendingChat() {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);
  for (auto const& p : m_clients) {
    auto messages = m_chatProcessor->pullPendingMessages(p.first);
    if (!messages.empty()) {
      List<PacketPtr> chatPackets;
      chatPackets.reserve(messages.size());
      for (auto const& message : messages)
        chatPackets.append(make_shared<ChatReceivePacket>(message));
      m_connectionServer->sendPackets(p.first, std::move(chatPackets));
    }
  }

  // ServerConnectionId is not a connected client, so sendPendingChat never
  // pulled its command replies. The destination is the server log. Player
  // chat packets stay unchanged, and no player is created for the server.
  for (auto const& message : m_chatProcessor->pullPendingMessages(ServerConnectionId))
    Logger::info("Server command: {}", message.text);
}

void UniverseServer::updateTeams() {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);

  StringMap<List<Uuid>> connectedPlayers;
  auto teams = m_teamManager->getPvpTeams();
  for (auto const& p : m_clients) {
    connectedPlayers[p.second->playerName()].append(p.second->playerUuid());

    if (p.second->team().type == TeamType::PVP)
      p.second->setTeam(EntityDamageTeam(TeamType::PVP, teams.value(p.second->playerUuid(), soloPvpTeam(p.second->clientId()))));
    else
      p.second->setTeam(EntityDamageTeam(TeamType::Friendly));

    auto channels = m_chatProcessor->clientChannels(p.first);
    auto team = m_teamManager->getTeam(p.second->playerUuid());
    for (auto const& channel : channels) {
      if (channel != printWorldId(p.second->playerWorldId()) && (!team || channel != team.value().hex()))
        m_chatProcessor->leaveChannel(p.first, channel);
    }
    if (team && !channels.contains(team.value().hex()))
      m_chatProcessor->joinChannel(p.first, team.value().hex());
  }

  m_teamManager->setConnectedPlayers(connectedPlayers);
}

void UniverseServer::updateShips() {
  RecursiveMutexLocker locker(m_mainLock, false);
  ReadLocker clientsLocker(m_clientsLock);
  auto clients = m_clients.values();
  clientsLocker.unlock();

  for (auto const& clientContext : clients) {
    auto newShipUpgrades = clientContext->shipUpgrades();
    locker.lock();
    clientsLocker.lock();
    auto shipWorld = getWorld(ClientShipWorldId(clientContext->playerUuid()));
    clientsLocker.unlock();
    locker.unlock();

    if (shipWorld) {
      // An upgrade waits for the sectors it generates, and their scripts can
      // call the universe. Do not hold its locks here.
      shipWorld->executeAction([&](WorldServerThread* shipWorldThread, WorldServer* shipWorld) {
        String species;
        Json jSpecies = shipWorld->getProperty("ship.species");
        if (jSpecies.isType(Json::Type::String))
          species = jSpecies.toString();
        else
          shipWorld->setProperty("ship.species", species = clientContext->shipSpecies());

        clientContext->setShipSpecies(species);
        auto const& speciesShips = m_speciesShips.get(species);
        Json jOldShipLevel = shipWorld->getProperty("ship.level");
        unsigned newShipLevel = min<unsigned>(speciesShips.size() - 1, newShipUpgrades.shipLevel);

        if (jOldShipLevel.isType(Json::Type::Int)) {
          auto oldShipLevel = jOldShipLevel.toUInt();
          if (oldShipLevel < newShipLevel) {
            for (unsigned i = oldShipLevel + 1; i <= newShipLevel; ++i) {
              auto shipStructure = WorldStructure(speciesShips[i]);
              shipWorld->setCentralStructure(shipStructure);
              newShipUpgrades.apply(shipStructure.configValue("shipUpgrades"));
            }

            clientContext->setShipUpgrades(newShipUpgrades);
            // WorldServerThread::readChunks returns nothing if the read fails. A
            // ship always has chunks, and an empty update would erase them all.
            auto shipChunks = shipWorldThread->readChunks();
            if (!shipChunks.empty())
              clientContext->updateShipChunks(std::move(shipChunks));
          }
        }
        shipWorld->setProperty("ship.level", newShipUpgrades.shipLevel);
        shipWorld->setProperty("ship.maxFuel", newShipUpgrades.maxFuel);
        shipWorld->setProperty("ship.crewSize", newShipUpgrades.crewSize);
        shipWorld->setProperty("ship.fuelEfficiency", newShipUpgrades.fuelEfficiency);
      });
    }

    if (auto systemWorld = clientContext->systemWorld()) {
      float speed = newShipUpgrades.shipSpeed;
      systemWorld->executeClientShipAction(clientContext->clientId(), [speed](SystemClientShip* ship) {
        if (ship)
          ship->setSpeed(speed);
      });
    }
  }
}

void UniverseServer::sendClockUpdates() {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);

  int64_t currentTime = Time::monotonicMilliseconds();
  if (currentTime > m_lastClockUpdateSent + Root::singleton().assets()->json("/universe_server.config:clockUpdatePacketInterval").toInt()) {
    auto timePacket = make_shared<UniverseTimeUpdatePacket>(m_universeClock->time());
    for (auto clientId : m_clients.keys())
      m_connectionServer->sendPackets(clientId, {timePacket});
    m_lastClockUpdateSent = currentTime;
  }
}

void UniverseServer::sendClientContextUpdate(ServerClientContextPtr clientContext) {
  auto clientContextData = clientContext->writeUpdate();
  if (!clientContextData.empty())
    m_connectionServer->sendPackets(clientContext->clientId(), {make_shared<ClientContextUpdatePacket>(clientContextData)});
}

void UniverseServer::sendClientContextUpdates() {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);

  HashMap<ConnectionId, ByteArray> contextUpdates;
  for (auto const& p : m_clients) {
    auto clientContextData = p.second->writeUpdate();
    if (!clientContextData.empty())
      contextUpdates[p.first] = std::move(clientContextData);
    
    if (p.second->serverDebug() && p.second->netRules().version() >= 17)
      m_connectionServer->sendPackets(p.first, {make_shared<LogMapUpdate>(LogMap::getValues())});
  }
  if (!m_isLocal)
    LogMap::clear();

  for (auto& update : contextUpdates)
    m_connectionServer->sendPackets(update.first, {make_shared<ClientContextUpdatePacket>(std::move(update.second))});
}

void UniverseServer::kickErroredPlayers() {
  RecursiveMutexLocker locker(m_mainLock);
  for (auto const& worldId : m_worlds.keys()) {
    if (auto world = getWorld(worldId)) {
      locker.unlock();
      auto erroredClients = world->erroredClients();
      locker.lock();
      for (auto clientId : erroredClients)
        m_pendingDisconnections[clientId] = "Incoming client packet has caused exception";
    }
  }
}

void UniverseServer::reapConnections() {
  int64_t startTime = Time::monotonicMilliseconds();
  int64_t timeout = Root::singleton().assets()->json("/universe_server.config:connectionTimeout").toInt();
  {
    RecursiveMutexLocker acceptThreadsLocker(m_connectionAcceptThreadsMutex);
    eraseWhere(m_connectionAcceptThreads, [&](ThreadFunction<void>& function) {
      if (!function.isRunning()) {
        try {
          function.finish();
        } catch (std::exception const& e) {
          Logger::error("UniverseServer: Exception caught accepting new connection: {}", outputException(e, true));
        }
      }
      return function.isFinished();
    });
  }

  RecursiveMutexLocker locker(m_mainLock);
  auto pendingConnections = take(m_pendingDisconnections);
  locker.unlock();
  for (auto p : pendingConnections)
    doDisconnection(p.first, p.second);

  ReadLocker clientsLocker(m_clientsLock);
  auto clients = m_clients.keys();
  for (auto clientId : clients) {
    auto clientContext = m_clients.value(clientId);
    if (!m_connectionServer->connectionIsOpen(clientId)) {
      Logger::info("UniverseServer: Client {} connection lost", clientContext->descriptiveName());
      clientsLocker.unlock();
      doDisconnection(clientId, String("Disconnected due to connection lost"));
      clientsLocker.lock();
    } else {
      if (clientContext->remoteAddress() && startTime - m_connectionServer->lastActivityTime(clientId) > timeout) {
        Logger::info("UniverseServer: Kicking client {} due to inactivity", clientContext->descriptiveName());
        clientsLocker.unlock();
        doDisconnection(clientId, String("Disconnected due to inactivity"));
        clientsLocker.lock();
      }
    }
  }
  clientsLocker.unlock();

  locker.lock();
  // Once connections are waiting to close, send any pending data and wait up
  // to the connection timeout for the client to do the closing to ensure the
  // client has all the data.
  size_t previousDeadConnections = m_deadConnections.size();
  m_deadConnections.filter([startTime, timeout](auto& pair) {
    if (pair.first.send())
      pair.second = startTime;
    return pair.first.isOpen() && startTime - pair.second < timeout;
  });
  if (previousDeadConnections > m_deadConnections.size())
    Logger::info("UniverseServer: Reaped {} dead connections", previousDeadConnections);
}

void UniverseServer::processPlanetTypeChanges() {
  RecursiveMutexLocker locker(m_mainLock);

  for (auto const& worldId : m_worlds.keys()) {
    if (auto celestialWorldId = worldId.ptr<CelestialWorldId>()) {
      if (auto world = getWorld(worldId)) {
        locker.unlock();
        auto newPlanetType = world->pullNewPlanetType();
        locker.lock();
        if (newPlanetType)
          updatePlanetType(*celestialWorldId, newPlanetType->first, newPlanetType->second);
      }
    }
  }
}

void UniverseServer::warpPlayers() {
  RecursiveMutexLocker locker(m_mainLock);
  auto warpClients = m_pendingPlayerWarps.keys();
  auto subWorldClients = m_pendingSubWorlds.keys();
  locker.unlock();

  for (auto clientId : warpClients)
    warpPlayer(clientId);
  for (auto clientId : subWorldClients)
    openSubWorlds(clientId);
}

ServerClientContextPtr UniverseServer::beginWarp(ConnectionId clientId) {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);
  if (m_disconnectingClients.contains(clientId))
    return {};
  auto clientContext = m_clients.value(clientId);
  if (clientContext)
    m_warpingClient = clientId;
  return clientContext;
}

void UniverseServer::endWarp() {
  RecursiveMutexLocker locker(m_mainLock);
  m_warpingClient.reset();
}

void UniverseServer::warpPlayer(ConnectionId clientId) {
  auto clientContext = beginWarp(clientId);
  if (!clientContext)
    return;
  auto warpGuard = finally([this]() { endWarp(); });

  // The request leaves the map here, so that one that arrives during this
  // attempt, or the way back after a failure, is not removed with it.
  RecursiveMutexLocker locker(m_mainLock);
  auto request = m_pendingPlayerWarps.maybeTake(clientId);
  locker.unlock();
  if (!request)
    return;
  WarpAction warpAction = request->first;
  bool deploy = request->second;

  if (auto toPlayerUuid = warpAction.ptr<WarpToPlayer>()) {
    bool authorized = clientContext->isAdmin() || !m_secureWarps;
    if (!authorized) {
      auto requesterTeam = m_teamManager->getTeam(clientContext->playerUuid());
      auto targetTeam = m_teamManager->getTeam(*toPlayerUuid);
      if (requesterTeam && targetTeam && *requesterTeam == *targetTeam)
        authorized = true;
    }
    if (!authorized) {
      Logger::warn("UniverseServer: Denied WarpToPlayer from client {} ({}) to UUID {}",
                   clientId, clientContext->descriptiveName(), toPlayerUuid->hex());
      m_connectionServer->sendPackets(clientId, {make_shared<PlayerWarpResultPacket>(false, warpAction, true)});
      // This request may have replaced the way back after a failed warp.
      locker.lock();
      ReadLocker clientsLocker(m_clientsLock);
      warpFailed(clientId, warpAction, {}, false);
      return;
    }
  }

  WarpToWorld warpToWorld = resolveWarpAction(warpAction, clientId, deploy);

  ReadLocker clientsLocker(m_clientsLock, false);
  locker.lock();
  clientsLocker.lock();
  auto maybeToWorld = triggerWorldCreation(warpToWorld.world);
  if (!maybeToWorld) {
    // If the world is not created yet, try again on the next update.
    m_pendingPlayerWarps.insert({clientId, request.take()});
    return;
  }
  clientsLocker.unlock();
  locker.unlock();

  auto toWorld = maybeToWorld.take();
  if (!toWorld) {
    Logger::info("UniverseServer: Warping player {} failed, invalid world '{}' or world failed to load", clientId, printWorldId(warpToWorld.world));
    locker.lock();
    clientsLocker.lock();
    m_connectionServer->sendPackets(clientId, {make_shared<PlayerWarpResultPacket>(false, warpAction, false)});
    warpFailed(clientId, warpAction, warpToWorld.world, false);
    return;
  }

  // World scripts can call the universe, so these calls must not hold its
  // locks. The client stays connected until endWarp. The world can stop, and
  // then shutdownInactiveWorlds sends its clients to their ships.
  if (toWorld->spawnTargetPending(warpToWorld.target)) {
    // The unique entity is still loading. Ask again on the next update.
    locker.lock();
    m_pendingPlayerWarps.insert({clientId, request.take()});
    return;
  }

  Logger::info("UniverseServer: Warping player {} to {}", clientId, printWarpAction(warpToWorld));

  if (!toWorld->spawnTargetValid(warpToWorld.target)) {
    Logger::info("UniverseServer: Warping player {} failed, invalid spawn target '{}'", clientId, printSpawnTarget(warpToWorld.target));
    locker.lock();
    clientsLocker.lock();
    m_connectionServer->sendPackets(clientId, {make_shared<PlayerWarpResultPacket>(false, warpAction, true)});
    warpFailed(clientId, warpAction, warpToWorld.world, true);
    return;
  }

  if (auto currentWorld = clientContext->playerWorld()) {
    if (auto playerRevivePosition = currentWorld->playerRevivePosition(clientId))
      clientContext->setPlayerReturnWarp(WarpToWorld{currentWorld->worldId(), SpawnTargetPosition(*playerRevivePosition)});
    clientContext->clearPlayerWorld();
    m_connectionServer->sendPackets(clientId, currentWorld->removeClient(clientId));
    m_chatProcessor->leaveChannel(clientId, printWorldId(currentWorld->worldId()));
  }
  clientContext->setOrbitWarpAction({});

  // having stale world ids in the client context is bad,
  // make sure it's at least null until the next client context update
  sendClientContextUpdate(clientContext);

  // Checking the spawn target validity then adding the client is not
  // perfect, it can still become invalid in between, if we fail at
  // adding the client we need to warp them back.
  bool clientAdded = toWorld->addClient(clientId, warpToWorld.target, !clientContext->remoteAddress(), clientContext->canBecomeAdmin(), clientContext->netRules());

  locker.lock();
  clientsLocker.lock();
  if (clientAdded) {
    clientContext->setPlayerWorld(toWorld);
    m_chatProcessor->joinChannel(clientId, printWorldId(warpToWorld.world));

    if (warpToWorld.world.is<ClientShipWorldId>()) {
      if (auto ownerId = getClientForUuid(warpToWorld.world.get<ClientShipWorldId>())) {
        if (auto systemWorld = m_clients.get(*ownerId)->systemWorld())
          clientContext->setOrbitWarpAction(systemWorld->clientWarpAction(*ownerId));
      }
    }
  }
  m_connectionServer->sendPackets(clientId, {make_shared<PlayerWarpResultPacket>(true, warpAction, false)});
  if (!clientAdded) {
    Logger::info("UniverseServer: Warping player {} failed, could not be added to world '{}'", clientId, printWorldId(warpToWorld.world));
    warpFailed(clientId, warpAction, warpToWorld.world, true);
  }
}

void UniverseServer::openSubWorlds(ConnectionId clientId) {
  auto clientContext = beginWarp(clientId);
  if (!clientContext)
    return;
  auto warpGuard = finally([this]() { endWarp(); });

  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);
  for (auto const& request : m_pendingSubWorlds.value(clientId)) {
    auto swid = request.first;
    auto const& worldId = request.second;
    auto maybeToWorld = triggerWorldCreation(worldId);
    if (!maybeToWorld)
      continue; // If the world is not created yet, wait for it to create.

    auto pending = m_pendingSubWorlds.ptr(clientId);
    if (!pending || pending->value(swid) != worldId)
      continue; // Cancelled or replaced during the previous one.
    pending->remove(swid);
    if (pending->empty())
      m_pendingSubWorlds.remove(clientId);

    clientsLocker.unlock();
    locker.unlock();

    Logger::info("UniverseServer: Sending player {} subworld {} to {}", clientId, swid, printWorldId(worldId));
    auto toWorld = maybeToWorld.take();
    if (!toWorld) {
      Logger::info("UniverseServer: Player {} subworld {} failed, invalid world '{}' or world failed to load", clientId, swid, printWorldId(worldId));
      m_connectionServer->sendPackets(clientId, {make_shared<ClientSubWorldReject>(swid)});
    } else if (toWorld->addClient(mainToSubWorldConnectionId(clientId), SpawnTarget(), !clientContext->remoteAddress(), clientContext->canBecomeAdmin(), clientContext->netRules(), swid)) {
      clientContext->setSubWorld(swid, toWorld);
    } else {
      Logger::info("UniverseServer: Player {} subworld {} failed", clientId, swid);
      m_connectionServer->sendPackets(clientId, {make_shared<ClientSubWorldReject>(swid)});
    }

    locker.lock();
    clientsLocker.lock();
  }
}

void UniverseServer::flyShips() {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);

  double queuedFlightWaitTime = Root::singleton().assets()->json("/universe_server.config:queuedFlightWaitTime").toDouble();
  for (auto clientId : m_queuedFlights.keys()) {
    if (!m_pendingFlights.contains(clientId) && !m_pendingArrivals.contains(clientId)) {
      auto& flight = m_queuedFlights.get(clientId);
      if (flight.second.isNothing())
        flight.second = m_universeClock->time() + queuedFlightWaitTime;
      else if (m_universeClock->time() > *flight.second)
        m_pendingFlights.set(clientId, flight.first);

      if (m_pendingFlights.contains(clientId))
        m_queuedFlights.remove(clientId);
    }
  }

  auto flightIds = m_pendingFlights.keys();
  for (auto clientId : flightIds) {
    if (!m_pendingFlights.contains(clientId))
      continue;

    auto flight = m_pendingFlights.get(clientId);
    Vec3I system = get<0>(flight);
    SystemLocation location = get<1>(flight);
    Json settings = get<2>(flight);

    auto clientContext = m_clients.value(clientId);
    if (!clientContext) {
      m_pendingFlights.remove(clientId);
      continue;
    }

    auto clientSystem = clientContext->systemWorld();
    if (!clientSystem)
      system = Vec3I();

    if (system != Vec3I() && clientContext->shipCoordinate().location() == system && clientContext->shipLocation() == location) {
      m_pendingFlights.remove(clientId);
      continue;
    }

    // if the ship is flying to another system do nothing
    // if the ship is flying within the target system, just update the ship destination
    if (m_pendingArrivals.contains(clientId)) {
      m_pendingFlights.remove(clientId);
      continue;
    }

    auto maybeClientShip = triggerWorldCreation(ClientShipWorldId(clientContext->playerUuid()));
    if (!maybeClientShip)
      continue;// ship is not loaded yet
    auto clientShip = *maybeClientShip;
    if (!clientShip) {
      m_pendingFlights.remove(clientId);
      continue;// ship is broken
    }

    CelestialCoordinate destination = location.maybe<CelestialCoordinate>().value(CelestialCoordinate(system));
    bool turnedBack = false;
    bool interstellar = clientSystem ? clientContext->shipCoordinate().location() != system : true;
    if (!interstellar) {
      // don't fly to null locations in the same system
      if (!location) {
        m_pendingFlights.remove(clientId);
        continue;
      }

      clientSystem->setClientDestination(clientId, location);
    } else if (system != Vec3I()) {
      // changing systems, but only once the new one is ready
      String error;
      try {
        if (!triggerSystemWorldCreation(system))
          continue;
      } catch (StateFileException const& e) {
        error = e.message();
      } catch (std::exception const& e) {
        Logger::error("UniverseServer: Could not load system {}: {}", system, outputException(e, true));
        error = "The destination could not be loaded.";
      }

      if (error.empty()) {
        clientSystem->removeClient(clientId);
        clientContext->setSystemWorld({});

        if (location)
          m_queuedFlights.set(clientId, {make_tuple(system, location, settings), {}});

        destination = CelestialCoordinate(system);
      } else {
        // The client waits for the flight to start and has already paid for it,
        // so the ship leaves and arrives where it was.
        turnedBack = true;
        destination = clientContext->shipCoordinate();
        if (destination.location() != clientSystem->location())
          destination = CelestialCoordinate(clientSystem->location());
        notifyClient(clientId, strf("{} The ship went back to where it was.", error));
      }
    }

    if (turnedBack)
      Logger::info("Returning ship for player {} to {}", clientId, destination);
    else if (destination.isNull())
      Logger::info("Flying ship for player {} to new starter world", clientId);
    else
      Logger::info("Flying ship for player {} to {}", clientId, destination);

    bool startInWarp = system == Vec3I();
    clientsLocker.unlock();
    locker.unlock();
    // Starting the flight and reading the ship clients wait for the world.
    // Its scripts can call the universe, so neither lock is held here.
    clientShip->executeAction([&](WorldServerThread*, WorldServer* worldServer) {
      worldServer->startFlyingSky(interstellar, startInWarp, settings);
    });

    auto clients = clientShip->clients();
    locker.lock();
    clientsLocker.lock();

    if (auto currentContext = m_clients.value(clientId)) {
      if (!turnedBack)
        currentContext->setShipCoordinate(CelestialCoordinate(system));
      currentContext->setOrbitWarpAction({});
    }
    for (auto shipClientId : clients) {
      if (auto shipClientContext = m_clients.value(shipClientId))
        shipClientContext->setOrbitWarpAction({});
    }

    if (m_clients.contains(clientId) && m_pendingFlights.contains(clientId)) {
      m_pendingArrivals.set(clientId, destination);
      m_pendingFlights.remove(clientId);
    } else {
      m_pendingFlights.remove(clientId);
    }
  }
}

void UniverseServer::arriveShips() {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);
  auto arrivalIds = m_pendingArrivals.keys();

  for (auto clientId : arrivalIds) {
    if (!m_pendingArrivals.contains(clientId))
      continue;

    auto coordinate = m_pendingArrivals.get(clientId);
    if (!coordinate) {
      clientsLocker.unlock();
      locker.unlock();
      coordinate = nextStarterWorld().value();
      locker.lock();
      clientsLocker.lock();
      if (!m_pendingArrivals.contains(clientId))
        continue;
      if (coordinate)
        m_pendingArrivals[clientId] = coordinate;
    }

    if (!coordinate)
      continue;

    auto clientContext = m_clients.value(clientId);
    if (!clientContext) {
      m_pendingArrivals.remove(clientId);
      continue;
    }

    auto clientSystem = clientContext->systemWorld();
    if (!clientSystem) {
      try {
        clientSystem = triggerSystemWorldCreation(coordinate.location());
      } catch (std::exception const& e) {
        // There is no system to go back to. The next login looks for another one.
        Logger::error("UniverseServer: Could not load system {}: {}", coordinate.location(), outputException(e, true));
        auto stateFileError = as<StateFileException>(&e);
        m_pendingDisconnections[clientId] = stateFileError ? stateFileError->message() : String("The destination of the ship could not be loaded.");
        m_pendingArrivals.remove(clientId);
        continue;
      }
      if (!clientSystem)
        continue;

      if (coordinate.isSystem())
        clientSystem->addClient(clientId, clientContext->playerUuid(), clientContext->shipUpgrades().shipSpeed, {});
      else
        clientSystem->addClient(clientId, clientContext->playerUuid(), clientContext->shipUpgrades().shipSpeed, coordinate);

      clientContext->setSystemWorld(clientSystem);
    }

    auto location = clientSystem->clientShipLocation(clientId);
    if (!location)
      continue;

    // The planet can close again while the ship is created below, so it is
    // only needed once.
    if (!coordinate.isSystem() && clientContext->shipCoordinate() != coordinate && !triggerWorldCreation(CelestialWorldId(coordinate)))
      continue;

    // world is loaded, ship has arrived
    clientContext->setShipCoordinate(coordinate);
    clientContext->setShipLocation(location);

    auto maybeClientShip = triggerWorldCreation(ClientShipWorldId(clientContext->playerUuid()));
    if (!maybeClientShip)
      continue;

    Logger::info("UniverseServer: Arriving ship for player {} at {}", clientId, coordinate);

    if (auto clientShip = maybeClientShip.take()) {
      auto skyParameters = clientSystem->clientSkyParameters(clientId);
      auto warpAction = clientSystem->clientWarpAction(clientId);
      clientsLocker.unlock();
      locker.unlock();
      // Stopping the flight and reading the ship clients wait for the world.
      // Its scripts can call the universe, so neither lock is held here.
      clientShip->executeAction([&](WorldServerThread*, WorldServer* worldServer) {
        worldServer->stopFlyingSkyAt(skyParameters);
      });
      auto clients = clientShip->clients();
      locker.lock();
      clientsLocker.lock();

      for (auto shipClientId : clients) {
        if (auto shipClientContext = m_clients.value(shipClientId))
          shipClientContext->setOrbitWarpAction(warpAction);
      }
    }
    m_pendingArrivals.remove(clientId);
  }
}

void UniverseServer::respondToCelestialRequests() {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);

  for (auto& p : m_pendingCelestialRequests) {
    List<CelestialResponse> responses;
    eraseWhere(p.second, [&responses](WorkerPoolPromise<CelestialResponse> const& request) {
      if (request.poll()) {
        responses.append(request.get());
        return true;
      }
      return false;
    });
    if (m_clients.contains(p.first))
      m_connectionServer->sendPackets(p.first, {make_shared<CelestialResponsePacket>(std::move(responses))});
  }
  eraseWhere(m_pendingCelestialRequests, [](auto const& p) {
    return p.second.empty();
  });
}

void UniverseServer::processChat() {
  // Chat scripts run with the Lua lock and can take the main lock. A client
  // that is joining already does that in acceptConnection. Do not hold the
  // main lock while taking the Lua lock. The main lock stays released while
  // broadcast or message waits for a world, as before. The LuaEngine mutex
  // stays held for the whole chatMessage call.
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock, false);
  RecursiveMutexLocker luaLocker(m_luaLock, false);

  for (auto const& p : take(m_pendingChat)) {
    clientsLocker.lock();
    if (auto clientContext = m_clients.get(p.first)) {
      clientsLocker.unlock();
      for (auto const& chat : p.second) {
        auto message = get<0>(chat);
        auto sendMode = get<1>(chat);
        auto data = get<2>(chat);

        bool discard = false;
        // Same order as doDisconnection: the Lua lock after the main lock is free.
        locker.unlock();
        luaLocker.lock();
        for (auto& sc : m_scriptContexts) {
          auto out = sc.second->invoke<Json>("chatMessage", p.first, message, ChatSendModeNames.getRight(sendMode), data);
          if (out && *out) {
            // chat message is being overridden.
            auto& jout = *out;
            if (jout.getBool("discard",false)) {
              // discard message entirely.
              discard = true;
              break;
            } else {
              if (jout.contains("message")) {
                message = jout.getString("message");
              }
              if (jout.contains("sendMode")) {
                sendMode = ChatSendModeNames.getLeft(jout.getString("sendMode"));
              }
              if (jout.contains("data")) {
                data = jout.getObject("data");
              }
            }
          }
        }
        luaLocker.unlock();
        locker.lock();
        if (discard)
          continue;

        if (clientContext->remoteAddress())
          Logger::info("Chat: <{}> {}", clientContext->playerName(), message);

        auto team = m_teamManager->getTeam(clientContext->playerUuid());
        WorldId localWorld = clientContext->playerWorldId();

        locker.unlock();
        if (sendMode == ChatSendMode::Broadcast)
          m_chatProcessor->broadcast(p.first, message, std::move(data));
        else if (sendMode == ChatSendMode::Party && team.isValid())
          m_chatProcessor->message(p.first, MessageContext::Mode::Party, team.value().hex(), message, std::move(data));
        else
          m_chatProcessor->message(p.first, MessageContext::Mode::Local, printWorldId(localWorld), message, std::move(data));
        locker.lock();
      }
    }
  }

  m_chatProcessor->updatePromises();
}

void UniverseServer::clearBrokenWorlds() {
  RecursiveMutexLocker locker(m_mainLock);

  if (Time::monotonicMilliseconds() >= m_clearBrokenWorldsDeadline) {
    // Clear out all broken worlds
    eraseWhere(m_worlds, [](auto const& p) {
      if (!p.second.isValid()) {
        Logger::info("UniverseServer: Clearing broken world {}", p.first);
        return true;
      } else {
        return false;
      }
    });

    int clearBrokenWorldsInterval = Root::singleton().assets()->json("/universe_server.config:clearBrokenWorldsInterval").toInt();
    m_clearBrokenWorldsDeadline = Time::monotonicMilliseconds() + clearBrokenWorldsInterval;
  }
}

void UniverseServer::handleWorldMessages() {
  STAR_TRACE_ZONE("UniverseServer forward world messages");
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);

  auto it = m_pendingWorldMessages.begin();
  while (it != m_pendingWorldMessages.end()) {
    auto& worldId = it->first;
    if (auto worldResult = triggerWorldCreation(worldId)) {
      auto& world = *worldResult;

      if (world) {
        if (world->isRunning()) {
          world->passMessages(std::move(it->second));
          it = m_pendingWorldMessages.erase(it);
        }
      } else {
        for (auto& message : it->second)
          message.promise.fail("Error creating world");
        it = m_pendingWorldMessages.erase(it);
      }
    } else
      ++it;
  }
}

void UniverseServer::handleUniverseMessages() {
  STAR_TRACE_ZONE("UniverseServer handle universe messages");
  
  ReadLocker clientsLocker(m_clientsLock, false);
  for (auto const& uuid : m_universeMessagePromises.keys()) {
    auto clientId = m_universeMessagePromises[uuid].first;
    clientsLocker.lock();
    if (auto clientContext = m_clients.value(clientId)) {
      clientsLocker.unlock();
      if (m_universeMessagePromises[uuid].second.finished()) {
        if (m_universeMessagePromises[uuid].second.succeeded()) {
          m_connectionServer->sendPackets(clientId, {make_shared<UniverseMessageResponse>(makeRight(*m_universeMessagePromises[uuid].second.result()), uuid)});
        } else {
          m_connectionServer->sendPackets(clientId, {make_shared<UniverseMessageResponse>(makeLeft(*m_universeMessagePromises[uuid].second.error()), uuid)});
        }
        m_universeMessagePromises.remove(uuid);
      }
    } else {
      clientsLocker.unlock();
      m_universeMessagePromises.remove(uuid);
    }
  }
  
  RecursiveMutexLocker locker(m_messageLock);
  List<Message> messages = std::move(m_universeMessages);
  locker.unlock();
  
  for (auto& message : messages) {
    StoryTrace storyTrace(message.traceId);
    if (m_storyProfile && message.traceId) {
      RecursiveMutexLocker luaLocker(m_luaLock);
      m_storyProfile->recordStoryHop(message.traceId, "universe.messageDequeued",
          message.queuedAtMicroseconds > 0
              ? (Time::monotonicMicroseconds() - message.queuedAtMicroseconds) / 1000000.0 : 0.0);
    }
    if (message.keeper.is<pair<Uuid,ConnectionId>>()) {
      auto p = message.keeper.get<pair<Uuid,ConnectionId>>();
      auto uuid = p.first;
      auto clientId = p.second;
      if (auto resp = receiveMessage(message.message, false, message.args))
        if (resp->is<RpcPromise<Json>>()) {
          m_universeMessagePromises[uuid] = make_pair(clientId, resp->get<RpcPromise<Json>>());
        } else
          m_connectionServer->sendPackets(clientId, {make_shared<UniverseMessageResponse>(makeRight(resp->get<Json>()), uuid)});
      else
        m_connectionServer->sendPackets(clientId, {make_shared<UniverseMessageResponse>(makeLeft("Message not handled by universe"), uuid)});
    } else {
      auto keeper = message.keeper.get<RpcPromiseKeeper<Json>>();
      if (auto resp = receiveMessage(message.message, true, message.args))
        if (resp->is<RpcPromise<Json>>())
          keeper.chain(resp->get<RpcPromise<Json>>());
        else
          keeper.fulfill(resp->get<Json>());
      else
        keeper.fail("Message not handled by universe");
    }
  }
  
  List<UniverseAction> actions;
  {
    MutexLocker locker(m_actionsMutex);
    actions = take(m_actions);
  }
  for (auto action : actions) {
    action(this);
  }
}

void UniverseServer::shutdownInactiveWorlds() {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);

  // Shutdown idle and errored worlds.
  for (auto const& worldId : m_worlds.keys()) {
    if (auto world = getWorld(worldId)) {
      clientsLocker.unlock();
      locker.unlock();
      if (world->serverErrorOccurred()) {
        world->stop();
        Logger::error("UniverseServer: World {} has stopped due to an error", worldId);
        worldDiedWithError(world->worldId());
      } else if (world->noClients() && world->shouldExpire()) {
        locker.lock();
        auto pendingPlayerWarps = m_pendingPlayerWarps;
        auto pendingSubWorlds = m_pendingSubWorlds;
        locker.unlock();

        bool anyPendingWarps = false;
        for (auto const& p : pendingPlayerWarps) {
          if (resolveWarpAction(p.second.first, p.first, p.second.second).world == world->worldId()) {
            anyPendingWarps = true;
            break;
          }
        }
        if (!anyPendingWarps) {
          for (auto const& p : pendingSubWorlds) {
            for (auto const& ps : p.second) {
              if (ps.second == world->worldId()) {
                // not really a warp, but close enough.
                anyPendingWarps = true;
                break;
              } 
            }
            if (anyPendingWarps) {
              break;
            }
          }
        }

        if (!anyPendingWarps) {
          Logger::info("UniverseServer: Stopping idle world {}", worldId);
          world->stop();
        }
      }
      locker.lock();
      clientsLocker.lock();
      if (world->isJoined()) {
        auto kickClients = world->clients();
        if (!kickClients.empty()) {
          Logger::info("UniverseServer: World {} shutdown, kicking/removing {} players/subworlds", worldId, world->clients().size());
          for (auto clientId : world->clients()) {
            if (clientId >= MinClientSubWorldConnectionId) {
              // subworlds are immediately removed
              auto swid = world->clientSubWorld(clientId);
              auto cid = subWorldToMainConnectionId(clientId);
              m_connectionServer->sendPackets(cid, world->removeClient(clientId));
              m_clients.get(cid)->clearSubWorld(swid);
            } else {
              clientWarpPlayer(clientId, WarpAlias::OwnShip);
            }
          }
        }

        if (worldId.is<ClientShipWorldId>()) {
          world->unloadAll(true);
          if (auto clientId = getClientForUuid(worldId.get<ClientShipWorldId>()))
            m_clients.get(*clientId)->updateShipChunks(world->readChunks());
        } else if (worldId.is<ClientCustomWorldId>()) {
          world->unloadAll(true);
          auto ccwId = worldId.get<ClientCustomWorldId>();
          if (auto clientId = getClientForUuid(ccwId.uuid)) {
            m_clients.get(*clientId)->updateCustomWorldChunks(ccwId.name, world->readChunks());
            m_clients.get(*clientId)->setCustomWorldActive(ccwId.name, false);
          }
        }

        m_worlds.remove(worldId);
        // Once a world is shutdown, mark its shutdown time in m_tempWorldIndex
        if (auto instanceWorldId = worldId.maybe<InstanceWorldId>()) {
          if (m_tempWorldIndex.contains(*instanceWorldId))
            m_tempWorldIndex[*instanceWorldId].first = m_universeClock->milliseconds();
        }
      }
      clientsLocker.unlock();
    }
  }

  // Clear out all temporary worlds shut down more than tempWorldDeleteTime time ago.
  // Keep around worlds that are currently running or are active in system worlds
  Set<InstanceWorldId> systemLocationWorlds;
  for (auto p : m_systemWorlds) {
    for (auto instanceWorldId : p.second->activeInstanceWorlds()) {
      if (m_tempWorldIndex.contains(instanceWorldId))
        systemLocationWorlds.add(instanceWorldId);
    }
  }
  eraseWhere(m_tempWorldIndex, [this, systemLocationWorlds](pair<InstanceWorldId, pair<uint64_t, uint64_t>> const& p) {
    String storageFile = tempWorldFile(p.first);
    if (!m_worlds.contains(WorldId(p.first)) && !systemLocationWorlds.contains(p.first) && m_universeClock->milliseconds() > int64_t(p.second.first + p.second.second)) {
      Logger::info("UniverseServer: Expiring temporary world {}", printWorldId(p.first));
      if (File::isFile(storageFile))
        File::remove(storageFile);
      return true;
    }
    return false;
  });

  // Clear out empty system worlds
  eraseWhere(m_systemWorlds, [](pair<Vec3I, SystemWorldServerThreadPtr> w) {
    return w.second->clients().empty();
  });
  // Also the ones whose client left before they were ready
  int64_t now = Time::monotonicMilliseconds();
  eraseWhere(m_pendingSystemWorlds, [now](auto const& p) {
    return p.second.promise.done() && now - p.second.lastRequest > PendingSystemWorldTimeout;
  });
}

void UniverseServer::doTriggeredStorage() {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);

  if (Time::monotonicMilliseconds() >= m_storageTriggerDeadline) {
    Logger::debug("UniverseServer: periodic sync to disk");
    saveSettings();
    saveTempWorldIndex();

    clientsLocker.unlock();
    locker.unlock();
    for (auto const& p : m_clients) {
      if (auto shipWorld = getWorld(ClientShipWorldId(p.second->playerUuid())))
        p.second->updateShipChunks(shipWorld->readChunks());
      
      for (auto worldName : p.second->customWorlds()) {
        if (auto world = getWorld(ClientCustomWorldId(p.second->playerUuid(),worldName))) {
          p.second->updateCustomWorldChunks(worldName,world->readChunks());
        }
      }
      
      p.second->cleanInactiveCustomWorlds();

      auto versioningDatabase = Root::singleton().versioningDatabase();
      String clientContextFile = File::relativeTo(m_storageDirectory, strf("{}.clientcontext", p.second->playerUuid().hex()));
      VersionedJson::tryWriteFile(versioningDatabase->makeCurrentVersionedJson("ClientContext", p.second->storeServerData()), clientContextFile);
    }

    locker.lock();
    clientsLocker.lock();
    int storageTriggerInterval = Root::singleton().assets()->json("/universe_server.config:universeStorageInterval").toInt();
    m_storageTriggerDeadline = Time::monotonicMilliseconds() + storageTriggerInterval;

    m_celestialDatabase->cleanupAndCommit();
  }
}

void UniverseServer::saveSettings() {
  RecursiveMutexLocker locker(m_mainLock);
  auto versioningDatabase = Root::singleton().versioningDatabase();
  auto versionedSettings = versioningDatabase->makeCurrentVersionedJson("UniverseSettings",
                                                                        m_universeSettings->toJson().set("time", m_universeClock->time()));
  VersionedJson::tryWriteFile(versionedSettings, File::relativeTo(m_storageDirectory, "universe.dat"));
}

void UniverseServer::loadSettings() {
  auto universeClock = make_shared<Clock>();
  auto universeSettings = make_shared<UniverseSettings>();
  // Without this file the universe would start again with a new uuid, no flags
  // and time zero, and save that. So the server does not start if it throws.
  loadStateFile(File::relativeTo(m_storageDirectory, "universe.dat"), "UniverseSettings", [&](Json const& store) {
      auto storedSettings = make_shared<UniverseSettings>(store);
      universeClock->setTime(store.getDouble("time"));
      universeSettings = std::move(storedSettings);
    });

  RecursiveMutexLocker locker(m_mainLock);
  m_universeClock = std::move(universeClock);
  m_universeSettings = std::move(universeSettings);
  m_universeClock->start();
}

Maybe<CelestialCoordinate> UniverseServer::nextStarterWorld() {
  RecursiveMutexLocker locker(m_mainLock);

  auto assets = Root::singleton().assets();
  String defaultWorldCoordinate = assets->json("/universe_server.config:defaultWorldCoordinate").toString();
  if (!defaultWorldCoordinate.empty())
    return CelestialCoordinate(defaultWorldCoordinate);

  if (m_nextRandomizedStarterWorld && m_nextRandomizedStarterWorld->done()) {
    CelestialCoordinate nextWorld = m_nextRandomizedStarterWorld->get();
    m_nextRandomizedStarterWorld.reset();
    return nextWorld;
  }

  if (!m_nextRandomizedStarterWorld) {
    m_nextRandomizedStarterWorld = m_workerPool.addProducer<CelestialCoordinate>([assets, celestialDatabase = m_celestialDatabase]() {
      Logger::info("Searching for new randomized starter world");
      auto filterWorld = [celestialDatabase](CelestialCoordinate const& coordinate, Json const& filter) {
        auto parameters = celestialDatabase->parameters(coordinate);
        auto visitableParameters = parameters->visitableParameters();
        if (!visitableParameters)
          return false;

        if (auto biome = filter.optString("terrestrialBiome")) {
          auto terrestrialParameters = as<TerrestrialWorldParameters>(visitableParameters);
          if (!terrestrialParameters || *biome != terrestrialParameters->primaryBiome)
            return false;
        }

        if (auto size = filter.optString("terrestrialSize")) {
          auto terrestrialParameters = as<TerrestrialWorldParameters>(visitableParameters);
          if (!terrestrialParameters || *size != terrestrialParameters->sizeName)
            return false;
        }

        if (auto dungeon = filter.optString("floatingDungeon")) {
          auto dungeonParameters = as<FloatingDungeonWorldParameters>(visitableParameters);
          if (!dungeonParameters || *dungeon != dungeonParameters->primaryDungeon)
            return false;
        }

        return true;
      };

      auto findParameters = assets->json("/universe_server.config:findStarterWorldParameters");
      auto randomWorld = celestialDatabase->findRandomWorld(findParameters.getUInt("tries"), findParameters.getUInt("range"), [&](CelestialCoordinate const& coordinate) {
        if (!filterWorld(coordinate, findParameters.get("starterWorld")))
          return false;

        List<CelestialCoordinate> allChildren;
        for (auto const& planet : celestialDatabase->children(coordinate.system())) {
          allChildren.append(planet);
          for (auto const& satellite : celestialDatabase->children(planet))
            allChildren.append(satellite);
        }

        for (auto const& requiredSystemWorld : findParameters.getArray("requiredSystemWorlds", {})) {
          bool worldFound = false;
          for (auto const& world : allChildren) {
            if (filterWorld(world, requiredSystemWorld)) {
              worldFound = true;
              break;
            }
          }

          if (!worldFound)
            return false;
        }

        return true;
      });

      if (randomWorld)
        Logger::info("UniverseServer: Found randomized starter world at {}", *randomWorld);
      else
        Logger::error("UniverseServer: Could not find randomized starter world!");

      return randomWorld.value();
    });
  }

  return {};
}

void UniverseServer::loadTempWorldIndex() {
  bool indexDamaged = false;
  try {
    auto status = loadStateFile(File::relativeTo(m_storageDirectory, "tempworlds.index"), "TempWorldIndex", [this](Json const& store) {
        m_tempWorldIndex = parseTempWorldIndex(store);
      });
    indexDamaged = status == StateFileStatus::Damaged;
  } catch (StateFileException const& e) {
    Logger::error("UniverseServer: Keeping all temporary worlds: {}", e.message());
    m_unreadTempWorldIndex = String(strf("{} No temporary world was deleted.", e.message()));
    m_keepUnindexedTempWorlds = true;
    return;
  }
  m_keepUnindexedTempWorlds = indexDamaged;

  // delete temporary instance worlds not found in the index on load
  auto tempWorldFiles = m_tempWorldIndex.keys().transformed([this](InstanceWorldId const& worldId) { return tempWorldFile(worldId); });
  for (auto p : File::dirList(m_storageDirectory)) {
    if (p.second == false && p.first.endsWith(".tempworld")) {
      String storageFile = File::relativeTo(m_storageDirectory, p.first);
      if (!tempWorldFiles.contains(storageFile)) {
        try {
          if (indexDamaged) {
            Logger::info("UniverseServer: Setting aside temporary world {}, because the index was damaged", p.first);
            File::rename(storageFile, strf("{}.{}.fail", storageFile, Time::millisecondsSinceEpoch()));
          } else {
            Logger::info("UniverseServer: Removing unindexed temporary world {}", p.first);
            File::remove(storageFile);
          }
        } catch (std::exception const& e) {
          Logger::error("UniverseServer: Could not move or remove temporary world {}: {}", p.first, outputException(e, false));
        }
      }
    }
  }
}

void UniverseServer::saveTempWorldIndex() {
  auto storageFile = File::relativeTo(m_storageDirectory, "tempworlds.index");
  if (m_unreadTempWorldIndex) {
    // The main lock is held here, so this does not wait. The next save tries
    // again.
    Map<InstanceWorldId, pair<int64_t, int64_t>> storedIndex;
    auto status = readStateFile(storageFile, "TempWorldIndex", [&](Json const& store) {
        storedIndex = parseTempWorldIndex(store);
      });
    if (status == StateFileStatus::Inaccessible || status == StateFileStatus::Damaged)
      return;
    Logger::info("UniverseServer: The temp world index can be read again");
    for (auto const& p : storedIndex)
      m_tempWorldIndex.insert(p.first, p.second);
    m_unreadTempWorldIndex.reset();
  }

  JsonObject worldIndex = JsonObject();
  for (auto p : m_tempWorldIndex) {
    worldIndex.set(printWorldId(p.first), JsonArray{p.second.first, p.second.second});
  }

  auto versioningDatabase = Root::singleton().versioningDatabase();
  auto versionedJson = versioningDatabase->makeCurrentVersionedJson("TempWorldIndex", worldIndex);
  VersionedJson::tryWriteFile(versionedJson, storageFile);
}

String UniverseServer::tempWorldFile(InstanceWorldId const& worldId) const {
  String identifier = worldId.instance;
  if (worldId.uuid)
    identifier = strf("{}-{}", identifier, worldId.uuid->hex());
  if (worldId.level)
    identifier = strf("{}-{}", identifier, worldId.level.value());
  return File::relativeTo(m_storageDirectory, strf("{}.tempworld", identifier));
}

Maybe<String> UniverseServer::isBannedUser(Maybe<HostAddress> hostAddress, Uuid playerUuid) const {
  RecursiveMutexLocker locker(m_mainLock);
  auto config = Root::singleton().configuration();

  if (hostAddress) {
    for (auto const& ban : m_tempBans) {
      if (ban.ip) {
        if (*ban.ip == *hostAddress) {
          return ban.reason;
        }
      }
    }

    for (auto banEntry : config->get("bannedIPs").iterateArray()) {
      if (HostAddress(banEntry.getString("ip")) == *hostAddress) {
        return banEntry.getString("reason");
      }
    }
  }

  for (auto const& ban : m_tempBans) {
    if (ban.uuid) {
      if (*ban.uuid == playerUuid)
        return ban.reason;
    }
  }

  for (auto banEntry : config->get("bannedUuids").iterateArray()) {
    if (Uuid(banEntry.getString("uuid")) == playerUuid)
      return banEntry.getString("reason");
  }

  return {};
}

void UniverseServer::doTempBan(ConnectionId clientId, String const& reason, pair<bool, bool> banType, int timeout) {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);

  if (auto clientContext = m_clients.value(clientId)) {
    if (!clientContext->remoteAddress())
      return;

    auto banExpiry = Time::monotonicMilliseconds() + timeout * 1000;// current time is in millis, conversion factor
    Maybe<HostAddress> ip;
    if (banType.first)
      ip = clientContext->remoteAddress();

    Maybe<Uuid> uuid;

    if (banType.second)
      uuid = clientContext->playerUuid();

    m_tempBans.append({banExpiry, reason, ip, uuid});
  }
}

void UniverseServer::doPermBan(ConnectionId clientId, String const& reason, pair<bool, bool> banType) {
  RecursiveMutexLocker locker(m_mainLock);
  ReadLocker clientsLocker(m_clientsLock);

  if (auto clientContext = m_clients.value(clientId)) {
    if (!clientContext->remoteAddress())
      return;

    auto config = Root::singleton().configuration();
    if (banType.first) {
      auto bannedIPs = config->get("bannedIPs").toArray();

      bannedIPs.append(JsonObject{
        {"ip", toString(*clientContext->remoteAddress())},
        {"reason", reason},
      });

      config->set("bannedIPs", bannedIPs);
    }

    if (banType.second) {
      auto bannedUuids = config->get("bannedUuids").toArray();

      bannedUuids.append(JsonObject{
        {"uuid", clientContext->playerUuid().hex()},
        {"reason", reason},
      });

      config->set("bannedUuids", bannedUuids);
    }
  }
}

void UniverseServer::removeTimedBan() {
  RecursiveMutexLocker locker(m_mainLock);
  auto currentTime = Time::monotonicMilliseconds();
  eraseWhere(m_tempBans, [currentTime](TimeoutBan const& b) {
    return b.banExpiry <= currentTime;
  });
}

void UniverseServer::addCelestialRequests(ConnectionId clientId, List<CelestialRequest> requests) {
  RecursiveMutexLocker locker(m_mainLock);
  for (auto request : requests) {
    m_pendingCelestialRequests[clientId].append(m_workerPool.addProducer<CelestialResponse>([this, request]() {
      return m_celestialDatabase->respondToRequest(request);
    }));
  }
}

void UniverseServer::worldUpdated(WorldServerThread* server) {
  for (auto clientId : server->clients()) {
    auto packets = server->pullOutgoingPackets(clientId);
    if (clientId >= MinClientSubWorldConnectionId) {
      // this is just going to be one wrapper packet.
      m_connectionServer->sendPackets(subWorldToMainConnectionId(clientId), std::move(packets));
    } else {
      m_connectionServer->sendPackets(clientId, std::move(packets));
    }
  }
}

void UniverseServer::systemWorldUpdated(SystemWorldServerThread* systemWorldServer) {
  for (auto clientId : systemWorldServer->clients()) {
    auto packets = systemWorldServer->pullOutgoingPackets(clientId);
    m_connectionServer->sendPackets(clientId, std::move(packets));
  }
}

void UniverseServer::packetsReceived(UniverseConnectionServer*, ConnectionId clientId, List<PacketPtr> packets) {
  ReadLocker clientsLocker(m_clientsLock);
  if (auto clientContext = m_clients.value(clientId)) {
    clientsLocker.unlock();

    for (auto& packet : packets) {
      auto packetType = packet->type();

      if (auto warpAction = as<PlayerWarpPacket>(packet)) {
        auto const& action = warpAction->action;
        bool blocked = m_secureWarps;

        if (action.is<WarpAlias>() || action.is<WarpToPlayer>()) {
          blocked = false;
        } else if (auto warpToWorld = action.ptr<WarpToWorld>()) {
          if (warpToWorld->world.empty() || 
              warpToWorld->world.is<ClientShipWorldId>() || 
              warpToWorld->world.is<CelestialWorldId>() ||
              warpToWorld->world.is<InstanceWorldId>() || 
              warpToWorld->world.is<CustomWorldId>() ||
              warpToWorld->world.is<ClientCustomWorldId>()) {
            blocked = false;
          }
        }

        if (blocked) {
          Logger::warn("UniverseServer: Blocked invalid warp action from client {}", clientId);
          m_connectionServer->sendPackets(clientId, {make_shared<PlayerWarpResultPacket>(false, action, true)});
          continue;
        }

        clientWarpPlayer(clientId, warpAction->action, warpAction->deploy);

      } else if (auto flyShip = as<FlyShipPacket>(packet)) {
        clientFlyShip(clientId, flyShip->system, flyShip->location, flyShip->settings);

      } else if (auto chatSend = as<ChatSendPacket>(packet)) {
        RecursiveMutexLocker locker(m_mainLock);
        m_pendingChat[clientId].append(make_tuple(std::move(chatSend->text), chatSend->sendMode, std::move(chatSend->data)));

      } else if (auto clientContextUpdatePacket = as<ClientContextUpdatePacket>(packet)) {
        clientContext->readUpdate(std::move(clientContextUpdatePacket->updateData));

      } else if (auto clientDisconnectPacket = as<ClientDisconnectRequestPacket>(packet)) {
        disconnectClient(clientId, String());

      } else if (auto celestialRequest = as<CelestialRequestPacket>(packet)) {
        addCelestialRequests(clientId, std::move(celestialRequest->requests));

      } else if (auto entityMessage = as<EntityMessagePacket>(packet)) {
        entityMessage->fromConnection = clientId;

        if (m_secureWarps && entityMessage->message == "warp") {
          bool blocked = false;

          if (entityMessage->args.size() < 1 || !entityMessage->args.get(0).canConvert(Json::Type::String)) {
            Logger::warn("UniverseServer: Blocked warp entity message with invalid args from client {}", clientId);
            blocked = true;
          } else {
            try {
              parseWarpAction(entityMessage->args.get(0).toString());
            } catch (StarException const&) {
              Logger::warn("UniverseServer: Blocked warp entity message with unparseable warp action from client {}", clientId);
              blocked = true;
            }
          }

          if (!blocked) {
            if (auto targetEntityId = entityMessage->entityId.ptr<EntityId>()) {
              auto targetConnection = connectionForEntity(*targetEntityId);
              if (targetConnection != clientId) {
                clientsLocker.lock();
                bool isAdmin = clientContext->isAdmin();
                clientsLocker.unlock();
                if (!isAdmin) {
                  Logger::warn("UniverseServer: Blocked warp entity message from non-admin client {} targeting entity owned by connection {}", clientId, targetConnection);
                  blocked = true;
                }
              }
            }
          }

          if (blocked) {
            m_connectionServer->sendPackets(clientId, {make_shared<EntityMessageResponsePacket>(makeLeft(String("Warp entity message blocked by server")), entityMessage->uuid)});
            continue;
          }
        }

        if (auto currentWorld = clientContext->playerWorld())
          currentWorld->pushIncomingPackets(clientId, {std::move(packet)});

      } else if (auto clientCustomWorldResponse = as<ClientCustomWorldResponse>(packet)) {
        clientContext->customWorldReceived(clientCustomWorldResponse->name, clientCustomWorldResponse->chunks);
      } else if (auto clientCustomWorldCreate = as<ClientCustomWorldCreate>(packet)) {
        RecursiveMutexLocker locker(m_mainLock);
        clientsLocker.lock();
        
        auto worldId = ClientCustomWorldId(clientContext->playerUuid(),clientCustomWorldCreate->name);
        if (!m_worlds.contains(worldId)) {
          auto worldTemplate = make_shared<WorldTemplate>(clientCustomWorldCreate->templateData);
          if (auto promise = clientCustomWorldPromise(worldId,worldTemplate)) {
            m_worlds.add(worldId, promise.take());
          }
        }
        
        clientsLocker.unlock();
        locker.unlock();
      } else if (auto cwtRequest = as<ClientSubWorldRequest>(packet)) {
        if (auto currentWorld = clientContext->subWorld(cwtRequest->subWorldId)) {
          //Logger::info("UniverseServer: Clearing client {} subworld {} world", clientId, cwtRequest->subWorldId);
          m_connectionServer->sendPackets(clientId, currentWorld->removeClient(mainToSubWorldConnectionId(clientId)));
          clientContext->clearSubWorld(cwtRequest->subWorldId);
        }
        if (cwtRequest->worldId) {
          auto configuration = Root::singleton().configuration();
          bool ownWorld = false;
          if (auto shipWorldId = cwtRequest->worldId.ptr<ClientShipWorldId>()) {
            ownWorld = (*shipWorldId) == clientContext->playerUuid();
          } else if (auto customWorldId = cwtRequest->worldId.ptr<ClientCustomWorldId>()) {
            ownWorld = customWorldId->uuid == clientContext->playerUuid();
          }
          if (
            configuration->get("disallowClientSubWorlds").optBool().value(false)
            || !(ownWorld
              || configuration->get("allowClientSubWorldsAllWorlds").optBool().value(true)
              || clientContext->isAdmin()
              || (cwtRequest->worldId == clientContext->playerWorldId() && configuration->get("allowClientSubWorldsCurrentWorld").optBool().value(true)))
          ) {
            // not valid, immediately reject it
            Logger::info("UniverseServer: Rejecting client {} subworld {} request for world {}", clientId, cwtRequest->subWorldId, cwtRequest->worldId);
            m_connectionServer->sendPackets(clientId, {make_shared<ClientSubWorldReject>(cwtRequest->subWorldId)});
          } else {
            //Logger::info("UniverseServer: Accepting client {} subworld {} on world {}", clientId, cwtRequest->subWorldId, cwtRequest->worldId);
            RecursiveMutexLocker locker(m_mainLock);
            m_pendingSubWorlds[clientId][cwtRequest->subWorldId] = cwtRequest->worldId;
          }
        } else {
          RecursiveMutexLocker locker(m_mainLock);
          if (m_pendingSubWorlds.contains(clientId)) {
            if (m_pendingSubWorlds[clientId].contains(cwtRequest->subWorldId)) {
              //Logger::info("UniverseServer: Cancelling pending client {} subworld {}", clientId, cwtRequest->subWorldId);
              m_pendingSubWorlds[clientId].remove(cwtRequest->subWorldId);
            }
          }
        }
      } else if (auto cwtPackets = as<ClientSubWorldPackets>(packet)) {
        if (auto currentWorld = clientContext->subWorld(cwtPackets->subWorldId))
          currentWorld->pushIncomingPackets(mainToSubWorldConnectionId(clientId), std::move(cwtPackets->packets));
      } else if (auto universeMessage = as<UniverseMessage>(packet)) {
        if (universeMessage->connection == ServerConnectionId) {
          passMessage({universeMessage->message,universeMessage->args,make_pair(universeMessage->uuid,clientId)});
        } else {
          clientsLocker.lock();
          if (auto& client = m_clients.get(universeMessage->connection)) {
            clientsLocker.unlock();
            if (client->netRules().version() < 18) {
              m_connectionServer->sendPackets(clientId, {make_shared<UniverseMessageResponse>(makeLeft("Client is not new enough"), universeMessage->uuid)});
            } else {
              RecursiveMutexLocker messageLocker(m_messageLock);
              m_universeMessageResponses[universeMessage->uuid] = {universeMessage->connection, clientId};
              messageLocker.unlock();
              universeMessage->fromConnection = clientId;
              m_connectionServer->sendPackets(universeMessage->connection,{std::move(universeMessage)});
            }
          } else {
            m_connectionServer->sendPackets(clientId, {make_shared<UniverseMessageResponse>(makeLeft("Client does not exist"), universeMessage->uuid)});
          }
        }
      } else if (auto universeMessageResponse = as<UniverseMessageResponse>(packet)) {
        RecursiveMutexLocker messageLocker(m_messageLock);
        if (!m_universeMessageResponses.contains(universeMessageResponse->uuid))
          Logger::warn("UniverseServer: UniverseMessageResponse received for unknown context [{}]!", universeMessageResponse->uuid.hex());
        else {
          auto response = m_universeMessageResponses.take(universeMessageResponse->uuid).second;
          messageLocker.unlock();
          if (response.is<ConnectionId>()) {
            clientsLocker.lock();
            if (auto client = m_clients.get(response.get<ConnectionId>()))
              m_connectionServer->sendPackets(response.get<ConnectionId>(),{std::move(universeMessageResponse)});
            clientsLocker.unlock();
          } else {
            if (universeMessageResponse->response.isRight())
              response.get<RpcPromiseKeeper<Json>>().fulfill(universeMessageResponse->response.right());
            else
              response.get<RpcPromiseKeeper<Json>>().fail(universeMessageResponse->response.left());
          }
        }
      } else if (is<SystemObjectSpawnPacket>(packet)) {
        if (auto currentSystem = clientContext->systemWorld())
          currentSystem->pushIncomingPacket(clientId, std::move(packet));
      } else {
        if (auto currentWorld = clientContext->playerWorld())
          currentWorld->pushIncomingPackets(clientId, {std::move(packet)});
      }
    }
  }
}

void UniverseServer::acceptConnection(UniverseConnection connection, Maybe<HostAddress> remoteAddress) {
  auto& root = Root::singleton();
  auto assets = root.assets();
  auto configuration = root.configuration();

  int clientWaitLimit = assets->json("/universe_server.config:clientWaitLimit").toInt();
  String serverAssetsMismatchMessage = assets->json("/universe_server.config:serverAssetsMismatchMessage").toString();
  String clientAssetsMismatchMessage = assets->json("/universe_server.config:clientAssetsMismatchMessage").toString();
  auto connectionSettings = configuration->get("connectionSettings");

  RecursiveMutexLocker mainLocker(m_mainLock, false);

  connection.receiveAny(clientWaitLimit);
  auto protocolRequest = as<ProtocolRequestPacket>(connection.pullSingle());
  if (!protocolRequest) {
    Logger::warn("UniverseServer: client connection aborted, expected ProtocolRequestPacket");
    return;
  }

  bool legacyClient = protocolRequest->compressionMode() != PacketCompressionMode::Enabled;
  if (legacyClient)
    connection.packetSocket().setNetRules(LegacyVersion);

  auto protocolResponse = make_shared<ProtocolResponsePacket>();
  protocolResponse->setCompressionMode(PacketCompressionMode::Enabled);// Signal that we're OpenStarbound
  if (protocolRequest->requestProtocolVersion != StarProtocolVersion) {
    Logger::warn("UniverseServer: client connection aborted, unsupported protocol version {}, supported version {}",
                 protocolRequest->requestProtocolVersion, StarProtocolVersion);
    protocolResponse->allowed = false;
    connection.pushSingle(protocolResponse);
    connection.sendAll(clientWaitLimit);
    mainLocker.lock();
    m_deadConnections.append({std::move(connection), Time::monotonicMilliseconds()});
    return;
  }

  bool useCompressionStream = false;
  protocolResponse->allowed = true;
  if (!legacyClient) {
    auto compressionName = connectionSettings.getString("compression", "None");
    auto compressionMode = NetCompressionModeNames.maybeLeft(compressionName).value(NetCompressionMode::None);
    useCompressionStream = compressionMode == NetCompressionMode::Zstd;
    protocolResponse->info = JsonObject{
      {"compression", NetCompressionModeNames.getRight(compressionMode)},
      {"openProtocolVersion", OpenProtocolVersion}};
  }
  connection.pushSingle(protocolResponse);
  connection.sendAll(clientWaitLimit);

  if (auto compressedSocket = as<CompressedPacketSocket>(&connection.packetSocket()))
    compressedSocket->setCompressionStreamEnabled(useCompressionStream);

  String remoteAddressString = remoteAddress ? toString(*remoteAddress) : "local";
  Logger::info("UniverseServer: Awaiting connection info from {} ({} client)", remoteAddressString, legacyClient ? "vanilla" : "custom");

  connection.receiveAny(clientWaitLimit);
  auto clientConnect = as<ClientConnectPacket>(connection.pullSingle());
  if (!clientConnect) {
    Logger::warn("UniverseServer: client connection aborted");
    connection.pushSingle(make_shared<ConnectFailurePacket>("connect timeout"));
    mainLocker.lock();
    m_deadConnections.append({std::move(connection), Time::monotonicMilliseconds()});
    return;
  }

  bool administrator = false;
  String accountString = !clientConnect->account.empty() ? strf("'{}'", clientConnect->account) : "<anonymous>";

  auto connectionFail = [&](String message) {
    Logger::warn("UniverseServer: Login attempt failed with account '{}' as player '{}' from address {}, error: {}",
                 accountString, clientConnect->playerName, remoteAddressString, message);
    connection.pushSingle(make_shared<ConnectFailurePacket>(std::move(message)));
    mainLocker.lock();
    m_deadConnections.append({std::move(connection), Time::monotonicMilliseconds()});
  };

  if (connectionSettings.getBool("requireLatestVersion", false)
      && (legacyClient || clientConnect->info.getUInt("openProtocolVersion", 0) < OpenProtocolVersion)) {
    connectionFail(strf("OpenStarbound v{} or later is required.\nSource ID: {}...", OpenStarVersionString, String(StarSourceIdentifierString, 8)));
    return;
  }

  if (!remoteAddress) {
    administrator = true;
    Logger::info("UniverseServer: Logged in player '{}' locally", clientConnect->playerName);
  } else {
    if (clientConnect->assetsDigest != m_assetsDigest) {
      if (!configuration->get("allowAssetsMismatch").toBool()) {
        connectionFail(serverAssetsMismatchMessage);
        return;
      } else if (!clientConnect->allowAssetsMismatch) {
        connectionFail(clientAssetsMismatchMessage);
        return;
      }
    }

    if (!m_speciesShips.contains(clientConnect->shipSpecies)) {
      connectionFail("Unknown ship species");
      return;
    }

    if (!clientConnect->account.empty()) {
      auto passwordSalt = secureRandomBytes(assets->json("/universe_server.config:passwordSaltLength").toUInt());
      Logger::info("UniverseServer: Sending Handshake Challenge");
      connection.pushSingle(make_shared<HandshakeChallengePacket>(passwordSalt));
      connection.sendAll(clientWaitLimit);
      connection.receiveAny(clientWaitLimit);
      shared_ptr<HandshakeResponsePacket> handshakeResponsePacket = as<HandshakeResponsePacket>(connection.pullSingle());
      if (!handshakeResponsePacket) {
        connectionFail("Expected HandshakeResponsePacket.");
        return;
      }

      bool success = false;
      if (Json account = configuration->get("serverUsers").get(clientConnect->account, {})) {
        administrator = account.getBool("admin", false);
        ByteArray passAccountSalt = (account.getString("password") + clientConnect->account).utf8Bytes();
        passAccountSalt.append(passwordSalt);
        ByteArray passHash = sha256(passAccountSalt);
        if (passHash == handshakeResponsePacket->passHash)
          success = true;
      }
      // Give the same message for missing account vs wrong password to
      // prevent account detection, overkill given the overall level of
      // security but hey, why not.
      if (!success) {
        connectionFail(strf("No such account '{}' or incorrect password", clientConnect->account));
        return;
      }
    } else {
      if (!configuration->get("allowAnonymousConnections").toBool()) {
        connectionFail("Anonymous connections disallowed");
        return;
      }
      administrator = configuration->get("anonymousConnectionsAreAdmin").toBool();
    }

    if (auto reason = isBannedUser(remoteAddress, clientConnect->playerUuid)) {
      connectionFail("You are banned: " + *reason);
      return;
    }
  }

  String connectionLog = strf("UniverseServer: Logged in account '{}' as player '{}' from address {}",
                              accountString, clientConnect->playerName, remoteAddressString);

  NetCompatibilityRules netRules(legacyClient ? LegacyVersion : 1);
  netRules.setIsAdmin(administrator);
  if (Json& info = clientConnect->info) {
    if (auto openProtocolVersion = info.optUInt("openProtocolVersion"))
      netRules.setVersion(*openProtocolVersion);
    if (Json brand = info.get("brand", "custom"))
      connectionLog += strf(" ({} client)", brand.toString());
    if (info.getBool("legacy", false))
      netRules.setVersion(LegacyVersion);
  }
  connection.packetSocket().setNetRules(netRules);
  Logger::log(LogLevel::Info, connectionLog.utf8Ptr());

  // Reading the files of this player can take a while, so no lock is held then.
  // Another connection can join in the meantime, and then this starts again.
  //
  // This thread must never wait for the clients write lock. The server thread
  // takes the read lock twice in places, and a waiting writer blocks the second
  // one. It also takes the main lock again while it holds the clients lock.
  int64_t clashDeadline = Time::monotonicMilliseconds() + clientWaitLimit;
  WriteLocker clientsLocker(m_clientsLock, false);
  ConnectionId clientId;
  ServerClientContextPtr clientContext;
  SystemWorldServerThreadPtr clientSystem;
  while (true) {
    mainLocker.lock();
    ReadLocker clientsReadLocker(m_clientsLock);
    auto clashId = getClientForUuid(clientConnect->playerUuid);
    bool full = m_clients.size() + 1 > m_maxPlayers && !administrator;
    clientId = m_clients.nextId();
    clientsReadLocker.unlock();
    if (clashId && administrator)
      m_pendingDisconnections.insert(*clashId, "Duplicate UUID joined and is Administrator so has priority.");
    mainLocker.unlock();

    if (clashId) {
      if (!administrator || m_stop || Time::monotonicMilliseconds() > clashDeadline) {
        connectionFail("Duplicate player UUID");
        return;
      }
      // The server thread disconnects the other one, and also writes the client
      // context that is read below.
      Thread::sleep(10);
      continue;
    }

    if (full) {
      connectionFail("Max player connections");
      return;
    }

    auto createContext = [&]() {
      return make_shared<ServerClientContext>(clientId, remoteAddress, netRules, clientConnect->playerUuid,
          clientConnect->playerName, clientConnect->shipSpecies, administrator, clientConnect->shipChunks, clientConnect->account);
    };
    String clientContextFile = File::relativeTo(m_storageDirectory, strf("{}.clientcontext", clientConnect->playerUuid.hex()));
    try {
      auto status = loadStateFile(clientContextFile, "ClientContext", [&](Json const& store) {
          clientContext = createContext();
          clientContext->loadServerData(store);
        });
      if (status != StateFileStatus::Loaded)
        clientContext = createContext();
    } catch (StateFileException const& e) {
      connectionFail(e.message());
      return;
    }

    // Both locks are needed at the end, so that the system is not removed before
    // the client is in it.
    Vec3I location = clientContext->shipCoordinate().location();
    clientSystem = {};
    while (true) {
      mainLocker.lock();
      if (location != Vec3I()) {
        try {
          clientSystem = triggerSystemWorldCreation(location);
        } catch (StateFileException const& e) {
          mainLocker.unlock();
          connectionFail(e.message());
          return;
        } catch (std::exception const& e) {
          Logger::error("Failed to load system of client ship at {}, resetting coordinate: {}", clientContext->shipCoordinate(), outputException(e, true));
          clientContext->setShipCoordinate({});
          location = {};
        }
      }
      bool systemReady = clientSystem || location == Vec3I();
      if (systemReady && clientsLocker.tryLock())
        break;
      mainLocker.unlock();
      if (m_stop) {
        connectionFail("ServerShutdown");
        return;
      }
      Thread::sleep(systemReady ? 1 : 10);
    }

    if (!getClientForUuid(clientConnect->playerUuid) && !m_clients.contains(clientId) && (administrator || m_clients.size() + 1 <= m_maxPlayers))
      break;
    clientsLocker.unlock();
    mainLocker.unlock();
  }
  clientContext->registerRpcHandlers(m_teamManager->authenticatedRpcHandlers(clientContext->playerUuid()));

  // Need to do this after loadServerData because it sets the admin flag
  if (!administrator)
    clientContext->setAdmin(false);

  clientContext->setShipUpgrades(clientConnect->shipUpgrades);

  m_connectionServer->addConnection(clientId, std::move(connection));
  m_connectionServer->sendPackets(clientId, {make_shared<ConnectSuccessPacket>(clientId, m_universeSettings->uuid(), m_celestialDatabase->baseInformation()), make_shared<UniverseTimeUpdatePacket>(m_universeClock->time()), make_shared<PausePacket>(*m_pause, GlobalTimescale)});

  m_clients.add(clientId, clientContext);

  Vec3I systemLocation = clientContext->shipCoordinate().location();
  if (clientSystem) {
    try {
      clientSystem->addClient(clientId, clientContext->playerUuid(), clientContext->shipUpgrades().shipSpeed, clientContext->shipLocation());
      clientContext->setSystemWorld(clientSystem);
    }
    catch (StarException const& e) {
      Logger::error("Failed to place client ship at {}, resetting coordinate: {}", clientContext->shipCoordinate(), outputException(e, true));
      clientContext->setShipCoordinate({});
      clientSystem = {};
    }
  }
  if (m_unreadTempWorldIndex && administrator)
    notifyClient(clientId, *m_unreadTempWorldIndex);
  mainLocker.unlock();

  // A chat command can wait for the main lock while it holds the chat lock.
  m_chatProcessor->connectClient(clientId, clientConnect->playerName);
  clientsLocker.unlock();

  setPvp(clientId, false);

  if (clientSystem)
    addCelestialRequests(clientId, {makeLeft(systemLocation.vec2()), makeRight(systemLocation)});
  Json introInstance = assets->json("/universe_server.config:introInstance");
  String speciesIntroInstance = introInstance.getString(clientConnect->shipSpecies, introInstance.getString("default", ""));
  if (!speciesIntroInstance.empty() && !clientConnect->introComplete) {
    Logger::info("UniverseServer: Spawning player in intro instance {}", speciesIntroInstance);
    WarpAction introWarp = WarpToWorld{InstanceWorldId(speciesIntroInstance, clientContext->playerUuid()), {}};
    clientWarpPlayer(clientId, introWarp);
  } else if (auto reviveWarp = clientContext->playerReviveWarp()) {
    // Do not revive players at non-persistent instance worlds or on ship worlds that
    // are not their own ship.
    bool useReviveWarp = true;
    if (reviveWarp.world.is<InstanceWorldId>()) {
      String instance = reviveWarp.world.get<InstanceWorldId>().instance;
      auto worldConfig = Root::singleton().assets()->json("/instance_worlds.config").opt(instance);
      if (!worldConfig || !worldConfig->getBool("persistent", false))
        useReviveWarp = false;
    }

    if ((reviveWarp.world.is<ClientShipWorldId>() && reviveWarp.world.get<ClientShipWorldId>() != clientConnect->playerUuid)
      || reviveWarp.world.is<ClientCustomWorldId>()
    )
      useReviveWarp = false;

    if (useReviveWarp) {
      Logger::info("UniverseServer: Reviving player at {}", reviveWarp.world);
      clientWarpPlayer(clientId, reviveWarp);
    } else {
      Logger::info("UniverseServer: Player revive position is expired, spawning back at own ship");
      clientWarpPlayer(clientId, WarpAlias::OwnShip);
    }
  } else {
    Maybe<String> defaultReviveWarp = assets->json("/universe_server.config").optString("defaultReviveWarp");
    if (defaultReviveWarp) {
      Logger::info("UniverseServer: Spawning player at default warp");
      clientWarpPlayer(clientId, parseWarpAction(*defaultReviveWarp));
    } else {
      Logger::info("UniverseServer: Spawning player at ship");
      clientWarpPlayer(clientId, WarpAlias::OwnShip);
    }
  }

  clientFlyShip(clientId, clientContext->shipCoordinate().location(), clientContext->shipLocation());
  Logger::info("UniverseServer: Client {} connected", clientContext->descriptiveName());

  ReadLocker clientsReadLocker(m_clientsLock);
  auto players = static_cast<uint16_t>(m_clients.size());
  auto clients = m_clients.keys();
  clientsReadLocker.unlock();

  for (auto clientId : clients) {
    m_connectionServer->sendPackets(clientId, {make_shared<ServerInfoPacket>(players, static_cast<uint16_t>(m_maxPlayers))});
  }

  RecursiveMutexLocker luaLocker(m_luaLock);
  for (auto& p : m_scriptContexts)
    p.second->invoke("acceptConnection", clientId);
}

WarpToWorld UniverseServer::resolveWarpAction(WarpAction warpAction, ConnectionId clientId, bool deploy) const {
  ReadLocker clientsLocker(m_clientsLock);
  auto clientContext = m_clients.value(clientId);
  clientsLocker.unlock();
  if (!clientContext)
    return {};

  WorldId toWorldId;
  SpawnTarget spawnTarget;
  
  {
    RecursiveMutexLocker luaLocker(m_luaLock);
    STAR_TRACE_ZONE("UniverseServer warp override scripts");
    ExplorationProfile::Scope timing(m_storyProfile.get(), "story.universe.warpOverride");
    for (auto& p : m_scriptContexts) {
      auto out = p.second->invoke<Json>("overrideWarp", warpActionToJson(warpAction), clientId, deploy);
      if (out && *out) {
        auto& jout = *out;
        if (auto world = jout.optString("worldId")) {
          toWorldId = parseWorldId(*world);
        } else {
          toWorldId = clientContext->playerWorldId();
        }
        if (jout.opt("spawnTarget")) {
          spawnTarget = spawnTargetFromJson(jout.get("spawnTarget"));
        }
        return WarpToWorld(toWorldId, spawnTarget);
      }
    }
  }

  if (auto toWorld = warpAction.ptr<WarpToWorld>()) {
    if (!toWorld->world)
      toWorldId = clientContext->playerWorldId();
    else
      toWorldId = toWorld->world;
    spawnTarget = toWorld->target;
  } else if (auto toPlayerUuid = warpAction.ptr<WarpToPlayer>()) {
    clientsLocker.lock();
    auto toClientId = getClientForUuid(*toPlayerUuid);
    WorldServerThreadPtr toClientWorld;
    if (toClientId)
      toClientWorld = m_clients.get(*toClientId)->playerWorld();
    clientsLocker.unlock();

    if (toClientWorld) {
      if (auto toClientPosition = toClientWorld->playerRevivePosition(*toClientId)) {
        toWorldId = toClientWorld->worldId();
        if (deploy)
          spawnTarget.reset();
        else
          spawnTarget = SpawnTargetPosition(*toClientPosition);
      }
    }
  } else if (auto shortcut = warpAction.ptr<WarpAlias>()) {
    if (*shortcut == WarpAlias::Return) {
      if (auto returnWarp = clientContext->playerReturnWarp()) {
        toWorldId = returnWarp.world;
        spawnTarget = returnWarp.target;
      }
    } else if (*shortcut == WarpAlias::OrbitedWorld) {
      if (auto warpAction = clientContext->orbitWarpAction()) {
        if (auto warpToWorld = warpAction->first.maybe<WarpToWorld>()) {
          toWorldId = warpToWorld->world;
          spawnTarget = warpToWorld->target;
        }
      }
    } else if (*shortcut == WarpAlias::OwnShip) {
      toWorldId = ClientShipWorldId(clientContext->playerUuid());
    }
  }

  if (auto shipWorldId = toWorldId.ptr<ClientShipWorldId>()) {
    clientsLocker.lock();
    if (m_secureWarps && !canWarpToShip(clientId, *shipWorldId))
      return {};
  }

  return WarpToWorld(toWorldId, spawnTarget);
}

bool UniverseServer::canWarpToShip(ConnectionId clientId, Uuid const& targetShipUuid) const {
  auto clientContext = m_clients.value(clientId);
  if (!clientContext)
    return false;

  Uuid callerUuid = clientContext->playerUuid();

  if (targetShipUuid == callerUuid || clientContext->isAdmin())
    return true;

  auto callerTeam = m_teamManager->getTeam(callerUuid);
  if (!callerTeam)
    return false;

  if (auto ownerTeam = m_teamManager->getTeam(targetShipUuid)) {
    if (*ownerTeam == *callerTeam)
      return true;
  }

  for (auto const& otherClient : m_clients) {
    if (otherClient.first == clientId)
      continue;
    auto otherTeam = m_teamManager->getTeam(otherClient.second->playerUuid());
    if (!otherTeam || *otherTeam != *callerTeam)
      continue;
    WorldId otherWorldId = otherClient.second->playerWorldId();
    if (auto otherShipWorld = otherWorldId.ptr<ClientShipWorldId>()) {
      if (*otherShipWorld == targetShipUuid)
        return true;
    }
  }

  Logger::warn("UniverseServer: Rejected ship warp from {} to ship {} - not in team and no teammate present",
               callerUuid.hex(), targetShipUuid.hex());
  return false;
}

void UniverseServer::doDisconnection(ConnectionId clientId, String const& reason) {
  RecursiveMutexLocker locker(m_mainLock);
  // Warp and disconnection must not overlap for the same client. Both run on
  // the server thread now. This keeps them apart if another thread calls it.
  while (m_warpingClient == clientId || m_disconnectingClients.contains(clientId)) {
    locker.unlock();
    Thread::sleep(1);
    locker.lock();
  }

  WriteLocker clientsLocker(m_clientsLock);
  RecursiveMutexLocker luaLocker(m_luaLock,false);
  if (auto clientContext = m_clients.value(clientId)) {
    m_disconnectingClients.add(clientId);
    auto disconnectingGuard = finally([this, clientId]() {
      RecursiveMutexLocker locker(m_mainLock);
      m_disconnectingClients.remove(clientId);
    });
    clientsLocker.unlock();
    // Scripts run with the Lua lock and can take the main lock.
    locker.unlock();
    luaLocker.lock();
    for (auto& p : m_scriptContexts)
      p.second->invoke("doDisconnection", clientId);
    luaLocker.unlock();
    locker.lock();

    m_teamManager->playerDisconnected(clientContext->playerUuid());
    // The client should revive at their ship if they are in an un-revivable
    // state
    WarpToWorld reviveWarp = WarpToWorld(ClientShipWorldId(clientContext->playerUuid()));
    if (auto currentWorld = clientContext->playerWorld()) {
      auto currentWorldId = currentWorld->worldId();
      locker.unlock();
      if (auto playerRevivePosition = currentWorld->playerRevivePosition(clientId))
        reviveWarp = WarpToWorld(currentWorldId, SpawnTargetPosition(*playerRevivePosition));
      auto finalPackets = currentWorld->removeClient(clientId);
      m_connectionServer->sendPackets(clientId, finalPackets);
      m_chatProcessor->leaveChannel(clientId, printWorldId(currentWorld->worldId()));
      locker.lock();
    }
    
    // clean up subworlds as well
    for (auto const& subWorldId : clientContext->subWorlds()) {
      auto currentWorld = clientContext->subWorld(subWorldId);
      locker.unlock();
      auto finalPackets = currentWorld->removeClient(mainToSubWorldConnectionId(clientId));
      m_connectionServer->sendPackets(clientId, finalPackets);
      locker.lock();
    }

    clientContext->clearPlayerWorld();
    clientContext->setPlayerReviveWarp(reviveWarp);

    if (auto systemWorld = clientContext->systemWorld())
      systemWorld->removeClient(clientId);

    clientContext->clearSystemWorld();
    clientContext->failWorldRequests();

    if (m_chatProcessor->hasClient(clientId))
      m_chatProcessor->disconnectClient(clientId);

    if (m_connectionServer->connectionIsOpen(clientId)) {
      // Send the client the last ship update.
      if (auto shipWorld = getWorld(ClientShipWorldId(clientContext->playerUuid()))) {
        locker.unlock();
        shipWorld->unloadAll(true);
        clientContext->updateShipChunks(shipWorld->readChunks());
        shipWorld->stop();
        locker.lock();
      }
      
      // Send the client the last update for all custom worlds as well.
      for (auto worldName : clientContext->customWorlds()) {
        if (auto world = getWorld(ClientCustomWorldId(clientContext->playerUuid(), worldName))) {
          locker.unlock();
          world->unloadAll(true);
          clientContext->updateCustomWorldChunks(worldName,world->readChunks());
          clientContext->setCustomWorldActive(worldName,false);
          world->stop();
          locker.lock();
        }
      }
      
      sendClientContextUpdate(clientContext);

      // Then send the disconnect packet.
      m_connectionServer->sendPackets(clientId, {make_shared<ServerDisconnectPacket>(reason)});
    }

    // Write the final client context.
    auto versioningDatabase = Root::singleton().versioningDatabase();
    String clientContextFile = File::relativeTo(m_storageDirectory, strf("{}.clientcontext", clientContext->playerUuid().hex()));
    VersionedJson::tryWriteFile(versioningDatabase->makeCurrentVersionedJson("ClientContext", clientContext->storeServerData()), clientContextFile);

    clientsLocker.lock();
    m_clients.remove(clientId);
    m_deadConnections.append({m_connectionServer->removeConnection(clientId), Time::monotonicMilliseconds()});
    Logger::info("UniverseServer: Client {} disconnected for reason: {}", clientContext->descriptiveName(), reason);

    auto players = static_cast<uint16_t>(m_clients.size());
    for (auto clientId : m_clients.keys()) {
      m_connectionServer->sendPackets(clientId, {make_shared<ServerInfoPacket>(players, static_cast<uint16_t>(m_maxPlayers))});
    }
    clientsLocker.unlock();

  }
}

Maybe<ConnectionId> UniverseServer::getClientForUuid(Uuid const& uuid) const {
  for (auto const& p : m_clients) {
    if (p.second->playerUuid() == uuid)
      return p.second->clientId();
  }

  return {};
}

WorldServerThreadPtr UniverseServer::getWorld(WorldId const& worldId) {
  if (m_worlds.contains(worldId)) {
    auto& maybeWorldPromise = m_worlds.get(worldId);
    try {
      if (!maybeWorldPromise || !maybeWorldPromise->poll())
        return {};

      return maybeWorldPromise->get();
    } catch (std::exception const& e) {
      maybeWorldPromise.reset();
      worldCreationFailed(worldId, e);
    }
  }

  return {};
}

WorldServerThreadPtr UniverseServer::createWorld(WorldId const& worldId) {
  while (!m_stop) {
    RecursiveMutexLocker locker(m_mainLock);
    ReadLocker clientsLocker(m_clientsLock);
    if (auto world = triggerWorldCreation(worldId))
      return world.take();
    clientsLocker.unlock();
    locker.unlock();
    Thread::sleep(1);
  }
  return {};
}

Maybe<WorldServerThreadPtr> UniverseServer::triggerWorldCreation(WorldId const& worldId) {
  if (!m_worlds.contains(worldId)) {
    if (auto promise = makeWorldPromise(worldId)) {
      m_worlds.add(worldId, promise.take());
      return {};
    } else {
      return WorldServerThreadPtr();
    }
  } else {
    auto& maybeWorldPromise = m_worlds.get(worldId);
    try {
      // If the promise is reset, this means that the promise threw an
      // exception, return nullptr to signify error.
      if (!maybeWorldPromise)
        return WorldServerThreadPtr();

      if (!maybeWorldPromise->poll())
        return {};

      return maybeWorldPromise->get();
    } catch (std::exception const& e) {
      maybeWorldPromise.reset();
      worldCreationFailed(worldId, e);
      return WorldServerThreadPtr();
    }
  }
}

Maybe<UniverseServer::WorldServerPromise> UniverseServer::makeWorldPromise(WorldId const& worldId) {
  if (auto celestialWorld = worldId.ptr<CelestialWorldId>())
    return celestialWorldPromise(*celestialWorld);
  else if (auto shipWorld = worldId.ptr<ClientShipWorldId>())
    return shipWorldPromise(*shipWorld);
  else if (auto instanceWorld = worldId.ptr<InstanceWorldId>())
    return instanceWorldPromise(*instanceWorld);
  else if (auto customWorld = worldId.ptr<CustomWorldId>())
    return customWorldPromise(*customWorld);
  else if (auto clientCustomWorld = worldId.ptr<ClientCustomWorldId>())
    return clientCustomWorldPromise(*clientCustomWorld);
  else
    return {};
}

Maybe<UniverseServer::WorldServerPromise> UniverseServer::shipWorldPromise(
  ClientShipWorldId const& clientShipWorldId) {
  auto clientId = getClientForUuid(clientShipWorldId);
  if (!clientId)
    return {};

  auto clientContext = m_clients.get(*clientId);
  auto speciesShips = m_speciesShips;
  auto celestialDatabase = m_celestialDatabase;
  auto universeClock = m_universeClock;

  return WorldServerPromise(m_workerPool.addProducer<WorldServerThreadPtr>([this, clientShipWorldId, clientContext, speciesShips, celestialDatabase, universeClock]() {
    WorldServerPtr shipWorld;

    auto shipChunks = clientContext->shipChunks();
    if (!shipChunks.empty()) {
      Logger::info("UniverseServer: Loading client ship world {}", clientShipWorldId);
      // A new ship removes the entries of the old one from the client's file. If
      // the old one cannot be kept, this throws and the client is disconnected.
      auto shipFile = File::relativeTo(m_storageDirectory, strf("{}.shipworld", clientShipWorldId.hex()));
      auto keptAs = openWorldOrKeepChunks(shipFile, shipChunks, [&]() { shipWorld = make_shared<WorldServer>(shipChunks); });
      if (keptAs) {
        Logger::error("UniverseServer: Could not load client ship {}, resetting ship to default state! The old ship was kept as {}",
                      clientShipWorldId, *keptAs);
        // Sent directly, because a chat command can hold the ChatProcessor lock
        // while it waits for a world.
        try {
          ChatReceivedMessage message(MessageContext(MessageContext::Whisper), ServerConnectionId, ChatProcessor::ServerNick,
              strf("Your ship could not be opened and was replaced by a new one. The old ship was kept in the server's universe folder as {}", *keptAs));
          m_connectionServer->sendPackets(clientContext->clientId(), {make_shared<ChatReceivePacket>(std::move(message))});
        } catch (std::exception const& e) {
          Logger::warn("UniverseServer: Could not tell client {} about its old ship: {}", clientContext->clientId(), outputException(e, false));
        }
      }
    }

    if (!shipWorld) {
      Logger::info("UniverseServer: Creating new client ship world {}", clientShipWorldId);
      auto& species = clientContext->shipSpecies();
      auto shipStructure = WorldStructure(speciesShips.get(species).first());
      Vec2U worldSize(2048, 2048);
      if (auto jWorldSize = shipStructure.configValue("worldSize"))
        worldSize = jsonToVec2U(jWorldSize);
      shipWorld = make_shared<WorldServer>(worldSize, File::ephemeralFile());
      shipStructure = shipWorld->setCentralStructure(shipStructure);
      shipWorld->stopSectorThreads();

      ShipUpgrades currentUpgrades = clientContext->shipUpgrades();
      currentUpgrades.apply(Root::singleton().assets()->json("/ships/shipupgrades.config"));
      currentUpgrades.apply(shipStructure.configValue("shipUpgrades"));
      clientContext->setShipUpgrades(currentUpgrades);

      shipWorld->setSpawningEnabled(false);
      shipWorld->setProperty("invinciblePlayers", true);
      shipWorld->setProperty("ship.level", 0);
      shipWorld->setProperty("ship.species", species);
      shipWorld->setProperty("ship.fuel", 0);
      shipWorld->setProperty("ship.maxFuel", currentUpgrades.maxFuel);
      shipWorld->setProperty("ship.crewSize", currentUpgrades.crewSize);
      shipWorld->setProperty("ship.fuelEfficiency", currentUpgrades.fuelEfficiency);
      shipWorld->setProperty("ship.epoch", Time::timeSinceEpoch());
    }

    auto shipClock = make_shared<Clock>();
    auto shipTime = shipWorld->getProperty("ship.epoch");
    if (!shipTime.canConvert(Json::Type::Float)) {
      auto now = Time::timeSinceEpoch();
      shipWorld->setProperty("ship.epoch", now);
    } else {
      shipClock->setTime(Time::timeSinceEpoch() - shipTime.toDouble());
    }

    shipWorld->setUniverseSettings(m_universeSettings);
    shipWorld->setReferenceClock(shipClock);
    shipClock->start();

    if (auto systemWorld = clientContext->systemWorld())
      shipWorld->setOrbitalSky(systemWorld->clientSkyParameters(clientContext->clientId()));
    else
      shipWorld->setOrbitalSky(celestialSkyParameters(clientContext->shipCoordinate()));

    shipWorld->initLua(this);

    auto shipWorldThread = make_shared<WorldServerThread>(shipWorld, ClientShipWorldId(clientShipWorldId));
    shipWorldThread->setPause(m_pause);
    clientContext->updateShipChunks(shipWorldThread->readChunks());
    shipWorldThread->start();
    shipWorldThread->setUpdateAction(bind(&UniverseServer::worldUpdated, this, _1));
    
    notifyWorldCreated(clientShipWorldId);

    return shipWorldThread;
  }));
}

Maybe<UniverseServer::WorldServerPromise> UniverseServer::celestialWorldPromise(CelestialWorldId const& celestialWorldId) {
  if (!celestialWorldId)
    return {};

  auto storageDirectory = m_storageDirectory;
  auto celestialDatabase = m_celestialDatabase;
  auto universeClock = m_universeClock;

  return WorldServerPromise(m_workerPool.addProducer<WorldServerThreadPtr>([this, celestialWorldId, storageDirectory, celestialDatabase, universeClock]() {
    WorldServerPtr worldServer;
    String storageFile = File::relativeTo(storageDirectory, strf("{}.world", celestialWorldId.filename()));
    if (File::isFile(storageFile)) {
      Logger::info("UniverseServer: Loading celestial world {}", celestialWorldId);
      if (!openWorldFile(storageFile, [&](IODevicePtr const& device) { worldServer = make_shared<WorldServer>(device); })) {
        Logger::error("UniverseServer: Could not load celestial world {}, removing!", celestialWorldId);
        File::rename(storageFile, strf("{}.{}.fail", storageFile, Time::millisecondsSinceEpoch()));
      }
    }

    if (!worldServer) {
      Logger::info("UniverseServer: Creating celestial world {}", celestialWorldId);
      auto worldTemplate = make_shared<WorldTemplate>(celestialWorldId, celestialDatabase);
      worldServer = make_shared<WorldServer>(worldTemplate, File::open(storageFile, IOMode::ReadWrite | IOMode::Truncate));
      m_celestialDatabase->markPersistent(celestialWorldId);
    }

    worldServer->setUniverseSettings(m_universeSettings);
    worldServer->setReferenceClock(universeClock);
    worldServer->initLua(this);

    auto worldThread = make_shared<WorldServerThread>(worldServer, celestialWorldId);
    worldThread->setPause(m_pause);
    worldThread->start();
    worldThread->setUpdateAction(bind(&UniverseServer::worldUpdated, this, _1));
    
    notifyWorldCreated(celestialWorldId);

    return worldThread;
  }));
}

Maybe<UniverseServer::WorldServerPromise> UniverseServer::instanceWorldPromise(InstanceWorldId const& instanceWorldId) {
  auto storageDirectory = m_storageDirectory;
  auto universeClock = m_universeClock;
  return WorldServerPromise(m_workerPool.addProducer<WorldServerThreadPtr>([this, storageDirectory, instanceWorldId, universeClock]() {
    Json worldConfig = Root::singleton().assets()->json("/instance_worlds.config").get(instanceWorldId.instance);
    uint64_t worldSeed;
    if (worldConfig.contains("seed"))
      worldSeed = worldConfig.getUInt("seed");
    else
      worldSeed = Random::randu64();

    String worldType = worldConfig.getString("type");

    VisitableWorldParametersPtr worldParameters;
    if (worldType.equalsIgnoreCase("Terrestrial"))
      worldParameters = generateTerrestrialWorldParameters(worldConfig.getString("planetType"), worldConfig.getString("planetSize"), worldSeed);
    else if (worldType.equalsIgnoreCase("Asteroids"))
      worldParameters = generateAsteroidsWorldParameters(worldSeed);
    else if (worldType.equalsIgnoreCase("FloatingDungeon"))
      worldParameters = generateFloatingDungeonWorldParameters(worldConfig.getString("dungeonWorld"));
    else
      throw UniverseServerException(strf("Unknown world type: '{}'\n", worldType));

    if (instanceWorldId.level)
      worldParameters->threatLevel = *instanceWorldId.level;

    if (worldConfig.contains("beamUpRule"))
      worldParameters->beamUpRule = BeamUpRuleNames.getLeft(worldConfig.getString("beamUpRule"));
    worldParameters->disableDeathDrops = worldConfig.getBool("disableDeathDrops", false);

    SkyParameters skyParameters = SkyParameters(worldConfig.get("skyParameters", Json()));
    auto worldTemplate = make_shared<WorldTemplate>(worldParameters, skyParameters, worldSeed);
    Json worldProperties = worldConfig.get("worldProperties", JsonObject{});
    bool spawningEnabled = worldConfig.getBool("spawningEnabled", true);
    bool persistent = worldConfig.getBool("persistent", false);
    bool useUniverseClock = worldConfig.getBool("useUniverseClock", false);

    WorldServerPtr worldServer;

    bool worldExisted = false;

    if (persistent) {
      String identifier = instanceWorldId.instance;
      if (instanceWorldId.uuid)
        identifier = strf("{}-{}", identifier, instanceWorldId.uuid->hex());
      if (instanceWorldId.level)
        identifier = strf("{}-{}", identifier, instanceWorldId.level.value());
      String storageFile = File::relativeTo(storageDirectory, strf("unique-{}.world", identifier));
      if (File::isFile(storageFile)) {
        Logger::info("UniverseServer: Loading persistent unique instance world {}", instanceWorldId.instance);
        worldExisted = openWorldFile(storageFile, [&](IODevicePtr const& device) { worldServer = make_shared<WorldServer>(device); });
        if (!worldExisted) {
          Logger::error("UniverseServer: Could not load persistent unique instance world {}, removing!", instanceWorldId.instance);
          File::rename(storageFile, strf("{}.{}.fail", storageFile, Time::millisecondsSinceEpoch()));
        }
      }

      if (!worldServer) {
        Logger::info("UniverseServer: Creating persistent unique instance world {}", instanceWorldId.instance);
        worldServer = make_shared<WorldServer>(worldTemplate, File::open(storageFile, IOMode::ReadWrite | IOMode::Truncate));
      }
    } else {
      String storageFile = tempWorldFile(instanceWorldId);
      uint64_t deleteTime = worldConfig.optInt("tempWorldDeleteTime").value(0);
      if (File::isFile(storageFile)) {
        if (m_tempWorldIndex.contains(instanceWorldId) || m_keepUnindexedTempWorlds) {
          Logger::info("UniverseServer: Loading temporary instance world {} from storage", instanceWorldId);
          bool opened = openWorldFile(storageFile, [&](IODevicePtr const& device) {
              if (device->size() > 0)
                worldServer = make_shared<WorldServer>(device);
            });
          worldExisted = (bool)worldServer;
          if (!opened)
            Logger::error("UniverseServer: Could not load temporary instance world '{}', re-creating", instanceWorldId);
          else if (worldExisted && !m_tempWorldIndex.contains(instanceWorldId))
            m_tempWorldIndex.set(instanceWorldId, pair<uint64_t, uint64_t>(m_universeClock->milliseconds(), deleteTime));
        } else {
          File::remove(storageFile);
        }
      }

      if (!worldServer) {
        Logger::info("UniverseServer: Creating temporary instance world '{}' with expiry time {}", instanceWorldId, deleteTime);

        worldServer = make_shared<WorldServer>(worldTemplate, File::open(storageFile, IOMode::ReadWrite));
        m_tempWorldIndex.set(instanceWorldId, pair<uint64_t, uint64_t>(m_universeClock->milliseconds(), deleteTime));
      }
    }

    worldServer->setUniverseSettings(m_universeSettings);
    for (auto const& p : worldProperties.iterateObject())
      worldServer->setProperty(p.first, p.second);
    worldServer->setProperty("ephemeral", !persistent);
    worldServer->setSpawningEnabled(spawningEnabled);
    if (useUniverseClock)
      worldServer->setReferenceClock(universeClock);

    if (!worldExisted) {
      for (auto flagAction : m_universeSettings->currentFlagActionsForInstanceWorld(instanceWorldId.instance)) {
        if (flagAction.is<PlaceDungeonFlagAction>()) {
          auto placeDungeonAction = flagAction.get<PlaceDungeonFlagAction>();
          worldServer->placeDungeon(placeDungeonAction.dungeonId, placeDungeonAction.targetPosition, 0);
        }
      }
    }

    worldServer->initLua(this);

    auto worldThread = make_shared<WorldServerThread>(worldServer, instanceWorldId);
    worldThread->setPause(m_pause);
    worldThread->start();
    worldThread->setUpdateAction(bind(&UniverseServer::worldUpdated, this, _1));
    
    notifyWorldCreated(instanceWorldId);

    return worldThread;
  }));
}

Maybe<UniverseServer::WorldServerPromise> UniverseServer::customWorldPromise(CustomWorldId const& customWorldId, Maybe<WorldTemplatePtr> worldTemplate) {
  auto storageDirectory = m_storageDirectory;
  auto universeClock = m_universeClock;
  return WorldServerPromise(m_workerPool.addProducer<WorldServerThreadPtr>([this, customWorldId, worldTemplate, storageDirectory, universeClock]() {
    WorldServerPtr worldServer;

    if (customWorldId.contains("../") || customWorldId.contains("..\\")) {
      throw UniverseServerException(strf("UniverseServer: Custom world '{}' contains upwards paths!\n",customWorldId));
    }
    String storageFile = File::relativeTo(storageDirectory, strf("custom_{}.world", customWorldId));
    if (File::isFile(storageFile)) {
      Logger::info("UniverseServer: Loading custom world '{}'", customWorldId);
      worldServer = make_shared<WorldServer>(File::open(storageFile, IOMode::ReadWrite));
    } else if (worldTemplate) {
      Logger::info("UniverseServer: Creating custom world '{}'", customWorldId);
      worldServer = make_shared<WorldServer>(*worldTemplate, File::open(storageFile, IOMode::ReadWrite | IOMode::Truncate));
    } else {
      throw UniverseServerException(strf("UniverseServer: Custom world '{}' does not exist!\n",customWorldId));
    }

    worldServer->setUniverseSettings(m_universeSettings);
    worldServer->setReferenceClock(universeClock);

    worldServer->initLua(this);

    auto worldThread = make_shared<WorldServerThread>(worldServer, customWorldId);
    worldThread->setPause(m_pause);
    worldThread->start();
    worldThread->setUpdateAction(bind(&UniverseServer::worldUpdated, this, _1));
    
    notifyWorldCreated(customWorldId);

    return worldThread;
  }));
}

Maybe<UniverseServer::WorldServerPromise> UniverseServer::clientCustomWorldPromise(ClientCustomWorldId const& clientCustomWorldId, Maybe<WorldTemplatePtr> worldTemplate) {
  auto configuration = Root::singleton().configuration();
  if (configuration->get("disallowClientCustomWorlds").optBool().value(false))
    return {};
  
  auto clientId = getClientForUuid(clientCustomWorldId.uuid);
  if (!clientId)
    return {};
  
  
  auto clientContext = m_clients.get(*clientId);
  if (clientContext->netRules().version() < 15) {
    Logger::warn("UniverseServer: Attempting to request custom world from old client!");
    return {};
  }
  
  auto producer = [this, clientCustomWorldId, worldTemplate, clientContext](WorldChunks worldChunks) -> WorkerPoolPromise<WorldServerThreadPtr> {
    auto universeClock = m_universeClock;
    return m_workerPool.addProducer<WorldServerThreadPtr>([this, clientCustomWorldId, worldTemplate, clientContext, universeClock, worldChunks]() {
      WorldServerPtr worldServer;
      
      if (!worldChunks.empty()) {
        Logger::info("UniverseServer: Loading client custom world '{}' for '{}'", clientCustomWorldId.name, clientCustomWorldId.uuid.hex());
        worldServer = make_shared<WorldServer>(worldChunks);
      } else if (worldTemplate) {
        Logger::info("UniverseServer: Creating client custom world '{}' for '{}'", clientCustomWorldId.name, clientCustomWorldId.uuid.hex());
        worldServer = make_shared<WorldServer>(*worldTemplate, File::ephemeralFile());
      } else {
        throw UniverseServerException(strf("UniverseServer: Client custom world '{}' for '{}' does not exist!\n",clientCustomWorldId.name, clientCustomWorldId.uuid.hex()));
      }

      auto worldClock = make_shared<Clock>();
      auto worldTime = worldServer->getProperty("customWorld.epoch");
      if (!worldTime.canConvert(Json::Type::Float)) {
        auto now = Time::timeSinceEpoch();
        worldServer->setProperty("customWorld.epoch", now);
      } else {
        worldClock->setTime(Time::timeSinceEpoch() - worldTime.toDouble());
      }

      worldServer->setUniverseSettings(m_universeSettings);
      worldServer->setReferenceClock(worldClock);
      worldClock->start();

      worldServer->initLua(this);

      auto worldThread = make_shared<WorldServerThread>(worldServer, clientCustomWorldId);
      worldThread->setPause(m_pause);
      clientContext->updateCustomWorldChunks(clientCustomWorldId.name, worldThread->readChunks());
      clientContext->setCustomWorldActive(clientCustomWorldId.name, true);
      worldThread->start();
      worldThread->setUpdateAction(bind(&UniverseServer::worldUpdated, this, _1));
    
      notifyWorldCreated(clientCustomWorldId);

      return worldThread;
    });
  };
  if (auto worldChunks = clientContext->customWorldChunks(clientCustomWorldId.name)) {
    return WorldServerPromise(producer(*worldChunks));
  } else {
    // request the world
    Logger::info("UniverseServer: Requesting client custom world '{}' for '{}'", clientCustomWorldId.name, clientCustomWorldId.uuid.hex());
    auto pair = RpcPromise<WorldChunks>::createPair();
    clientContext->customWorldRequested(clientCustomWorldId.name,pair.second);
    m_connectionServer->sendPackets(*clientId, {make_shared<ClientCustomWorldRequest>(clientCustomWorldId.name)});
    
    return WorldServerPromise(
      producer,
      pair.first
    );
  }
}

void UniverseServer::notifyWorldCreated(WorldId const& worldId) {
  auto configuration = Root::singleton().configuration();
  ReadLocker clientsLocker(m_clientsLock);
  
  bool notifyAll = configuration->get("notifyClientsOnWorldCreate").optBool().value(false);
  if (notifyAll || configuration->get("notifyAdminsOnWorldCreate").optBool().value(false)) {
    for (auto const& p : m_clients) {
      if (p.second->netRules().version() >= 16) {
        if (notifyAll || p.second->isAdmin()) {
          m_connectionServer->sendPackets(p.first, {make_shared<NotifyWorldLoad>(worldId)});
        } else {
          bool ownWorld = false;
          if (auto shipWorldId = worldId.ptr<ClientShipWorldId>()) {
            ownWorld = (*shipWorldId) == p.second->playerUuid();
          } else if (auto customWorldId = worldId.ptr<ClientCustomWorldId>()) {
            ownWorld = customWorldId->uuid == p.second->playerUuid();
          }
          if (ownWorld) {
            m_connectionServer->sendPackets(p.first, {make_shared<NotifyWorldLoad>(worldId)});
          }
        }
      }
    }
  } else {
    // notify only the world owner
    Maybe<Uuid> uuid = {};
    if (auto shipWorldId = worldId.ptr<ClientShipWorldId>()) {
      uuid = *shipWorldId;
    } else if (auto customWorldId = worldId.ptr<ClientCustomWorldId>()) {
      uuid = customWorldId->uuid;
    }
    if (uuid) {
      auto clientId = getClientForUuid(*uuid);
      if (clientId) {
        auto clientContext = m_clients.get(*clientId);
        if (clientContext->netRules().version() >= 16) {
          m_connectionServer->sendPackets(*clientId, {make_shared<NotifyWorldLoad>(worldId)});
        }
      }
    }
  }
}

void UniverseServer::createCustomWorld(CustomWorldId const& customWorld, WorldTemplatePtr worldTemplate) {
  RecursiveMutexLocker locker(m_mainLock);
  if (!m_worlds.contains(customWorld)) {
    if (auto promise = customWorldPromise(customWorld,worldTemplate)) {
      m_worlds.add(customWorld, promise.take());
    }
  }
}

SystemWorldServerThreadPtr UniverseServer::triggerSystemWorldCreation(Vec3I const& location) {
  if (auto systemThread = m_systemWorlds.value(location))
    return systemThread;

  String storageFile = File::relativeTo(m_storageDirectory, strf("{}_{}_{}.system", location[0], location[1], location[2]));

  if (!m_pendingSystemWorlds.contains(location)) {
    auto promise = m_systemWorldPool.addProducer<SystemWorldServerPtr>([location, storageFile, universeClock = m_universeClock, celestialDatabase = m_celestialDatabase]() {
        SystemWorldServerPtr systemWorld;
        auto status = loadStateFile(storageFile, "System", [&](Json const& store) {
            systemWorld = make_shared<SystemWorldServer>(store, universeClock, celestialDatabase);
          });
        if (status == StateFileStatus::Loaded) {
          Logger::info("UniverseServer: Loaded system world {} from disk storage", location);
        } else {
          Logger::info("UniverseServer: Creating new system world at location {}", location);
          systemWorld = make_shared<SystemWorldServer>(location, universeClock, celestialDatabase);
          celestialDatabase->markPersistent(CelestialCoordinate(location));
        }
        return systemWorld;
      });
    m_pendingSystemWorlds.insert(location, PendingSystemWorld{std::move(promise), 0});
  }

  auto& pending = m_pendingSystemWorlds.get(location);
  pending.lastRequest = Time::monotonicMilliseconds();
  if (!pending.promise.done())
    return {};

  auto promise = pending.promise;
  m_pendingSystemWorlds.remove(location);

  auto systemThread = make_shared<SystemWorldServerThread>(location, promise.get(), storageFile);
  systemThread->setUpdateAction(bind(&UniverseServer::systemWorldUpdated, this, _1));
  systemThread->start();
  m_systemWorlds.set(location, systemThread);
  return systemThread;
}

void UniverseServer::notifyClient(ConnectionId clientId, String const& text) {
  m_connectionServer->sendPackets(clientId, {make_shared<ChatReceivePacket>(ChatReceivedMessage({MessageContext::CommandResult}, ServerConnectionId, "", text))});
}

bool UniverseServer::instanceWorldStoredOrActive(InstanceWorldId const& worldId) const {
  String storageFile = File::relativeTo(m_storageDirectory, strf("unique-{}.world", worldId.instance));
  return m_worlds.value(worldId).isValid() || m_tempWorldIndex.contains(worldId) || File::isFile(storageFile)
    || (m_keepUnindexedTempWorlds && File::isFile(tempWorldFile(worldId)));
}

void UniverseServer::worldCreationFailed(WorldId const& worldId, std::exception const& e) {
  Logger::error("UniverseServer: error during world create: {}", outputException(e, true));
  if (auto fileError = as<WorldFileInaccessibleException>(&e))
    m_worldFailures.set(worldId, fileError->message());
  else
    m_worldFailures.remove(worldId);
  worldDiedWithError(worldId, ShipFailedMessage);
}

void UniverseServer::worldDiedWithError(WorldId world, String const& reason) {
  if (world.is<ClientShipWorldId>()) {
    if (auto clientId = getClientForUuid(world.get<ClientShipWorldId>()))
      m_pendingDisconnections.insert(*clientId, reason);
  }
}

void UniverseServer::warpFailed(ConnectionId clientId, WarpAction const& action, WorldId const& toWorld, bool worldLoaded) {
  auto clientContext = m_clients.get(clientId);
  String reason = m_worldFailures.value(toWorld);

  // The failed request is no longer in the map. One that arrived while it was
  // in progress takes precedence, and deals with a client that has no world.
  if (m_pendingPlayerWarps.contains(clientId)) {
    if (!reason.empty())
      notifyClient(clientId, reason);
    return;
  }

  if (clientContext->playerWorld()) {
    if (!reason.empty())
      notifyClient(clientId, reason);
    return;
  }

  // A script can send the ship alias somewhere else, so the action counts too.
  bool shipAlias = action.is<WarpAlias>() && action.get<WarpAlias>() == WarpAlias::OwnShip;
  bool shipFailed = !worldLoaded && toWorld == ClientShipWorldId(clientContext->playerUuid());
  if (shipAlias || shipFailed) {
    Logger::error("UniverseServer: Player {} could not be sent to its ship either, disconnecting", clientId);
    m_pendingDisconnections.insert(clientId, reason.empty() ? ShipFailedMessage : reason);
    return;
  }

  Logger::info("UniverseServer: Player {} is in no world, sending to ship", clientId);
  m_pendingPlayerWarps.set(clientId, {WarpAlias::OwnShip, false});
  notifyClient(clientId, reason.empty() ? String("Your destination could not be reached. You were sent to your ship.")
                                        : String(strf("{} You were sent to your ship.", reason)));
}

SkyParameters UniverseServer::celestialSkyParameters(CelestialCoordinate const& coordinate) const {
  if (m_celestialDatabase->coordinateValid(coordinate))
    return SkyParameters(coordinate, m_celestialDatabase);
  return SkyParameters();
}

void UniverseServer::startLuaScripts() {
  auto assets = Root::singleton().assets();
  auto universeConfig = assets->json("/universe_server.config");

  RecursiveMutexLocker luaLocker(m_luaLock);
  m_luaRoot = make_shared<LuaRoot>();
  m_luaRoot->tuneAutoGarbageCollection(universeConfig.getFloat("luaGcPause"), universeConfig.getFloat("luaGcStepMultiplier"));

  for (auto& p : universeConfig.getObject("scriptContexts")) {
    auto scriptComponent = make_shared<ScriptComponent>();
    scriptComponent->setLuaRoot(m_luaRoot);
    scriptComponent->addCallbacks("universe", LuaBindings::makeUniverseServerCallbacks(this));
    scriptComponent->addCallbacks("celestial", LuaBindings::makeCelestialCallbacks(this));
    scriptComponent->addThreadCallbacks("universe", LuaBindings::makeUniverseServerCallbacks(this));
    scriptComponent->addThreadCallbacks("celestial", LuaBindings::makeCelestialCallbacks(this));
    scriptComponent->setScripts(jsonToStringList(p.second.toArray()));

    m_scriptContexts.set(p.first, scriptComponent);
    scriptComponent->init();
  }
}

void UniverseServer::updateLua() {
  RecursiveMutexLocker luaLocker(m_luaLock);
  if (m_storyProfile)
    m_storyProfile->report();
  STAR_TRACE_ZONE("UniverseServer script contexts");
  for (auto& p : m_scriptContexts) {
    ExplorationProfile::Scope timing(m_storyProfile.get(), "story.universe.contextUpdate");
    p.second->update();
  }
}

void UniverseServer::stopLua() {
  RecursiveMutexLocker luaLocker(m_luaLock);
  for (auto& p : m_scriptContexts)
    p.second->uninit();

  m_scriptContexts.clear();
}

void UniverseServer::passMessage(Universe::Message&& message) {
  RecursiveMutexLocker locker(m_messageLock);
  if (m_storyProfile && !message.traceId) {
    message.traceId = StoryTrace::currentOrNext();
    message.queuedAtMicroseconds = Time::monotonicMicroseconds();
  }
  m_universeMessages.append(std::move(message));
}

RpcPromise<Json> UniverseServer::sendUniverseMessage(ConnectionId const& connectionId, String const& message, JsonArray const& args) {
  if (connectionId == ServerConnectionId) {
    auto pair = RpcPromise<Json>::createPair();
    passMessage({message,args,pair.second});
    return pair.first;
  } else {
    ReadLocker clientsLocker(m_clientsLock);
    if (auto& client = m_clients.get(connectionId)) {
      clientsLocker.unlock();
      if (client->netRules().version() < 18) {
        return RpcPromise<Json>::createFailed("Client is not new enough");
      }
      auto pair = RpcPromise<Json>::createPair();
      Uuid uuid;
      RecursiveMutexLocker messageLocker(m_messageLock);
      m_universeMessageResponses[uuid] = {connectionId, pair.second};
      messageLocker.unlock();
      m_connectionServer->sendPackets(connectionId, {make_shared<UniverseMessage>(connectionId, message, args, uuid)});
      return pair.first;
    }
    return RpcPromise<Json>::createFailed("Client does not exist");
  }
}

Maybe<ChainableJsonMessageResponse> UniverseServer::receiveMessage(String const& message, bool const& local, JsonArray const& args) {
  Maybe<ChainableJsonMessageResponse> result;
  RecursiveMutexLocker luaLocker(m_luaLock);
  STAR_TRACE_ZONE("UniverseServer script message");
  ExplorationProfile::Scope timing(m_storyProfile.get(), "story.universe.message");
  for (auto& p : m_scriptContexts) {
    result = p.second->handleMessage(message, local, args);
    if (result)
      break;
  }
  return result;
}

void UniverseServer::executeActionLater(UniverseAction action) {
  MutexLocker locker(m_actionsMutex);
  m_actions.append(action);
}

}// namespace Star
