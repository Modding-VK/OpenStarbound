#pragma once

#include "StarUniverse.hpp"
#include "StarLockFile.hpp"
#include "StarIdMap.hpp"
#include "StarWorkerPool.hpp"
#include "StarGameTypes.hpp"
#include "StarCelestialCoordinate.hpp"
#include "StarServerClientContext.hpp"
#include "StarWorldServerThread.hpp"
#include "StarWorldTemplate.hpp"
#include "StarSystemWorldServerThread.hpp"
#include "StarUniverseConnection.hpp"
#include "StarUniverseSettings.hpp"

namespace Star {

STAR_CLASS(Clock);
STAR_CLASS(File);
STAR_CLASS(Player);
STAR_CLASS(ChatProcessor);
STAR_CLASS(CommandProcessor);
STAR_CLASS(TeamManager);
STAR_CLASS(UniverseServer);
STAR_CLASS(WorldTemplate);
STAR_CLASS(WorldServer);
STAR_CLASS(UniverseSettings);
STAR_CLASS(ExplorationProfile);

STAR_EXCEPTION(UniverseServerException, StarException);

// Manages all running worlds, listens for new client connections and marshalls
// between all the different worlds and all the different client connections
// and routes packets between them.
class UniverseServer : public Universe, public Thread {
public:
  UniverseServer(String const& storageDir, bool const& isLocal = false);
  ~UniverseServer();

  // If enabled, will listen on the configured server port for incoming
  // connections.
  void setListeningTcp(bool listenTcp);

  // Connects an arbitrary UniverseConnection to this server
  void addClient(UniverseConnection remoteConnection);
  // Constructs an in-process connection to a UniverseServer for a
  // UniverseClient, and returns the other side of the connection.
  UniverseConnection addLocalClient();

  // Signals the UniverseServer to stop and then joins the thread.
  void stop();

  void setPause(bool pause);
  void setTimescale(float timescale);
  void setTickRate(float tickRate);

  List<WorldId> activeWorlds() const;
  bool isWorldActive(WorldId const& worldId) const;

  List<ConnectionId> clientIds() const;
  List<pair<ConnectionId, int64_t>> clientIdsAndCreationTime() const;
  size_t numberOfClients() const;
  uint32_t maxClients() const;
  bool isConnectedClient(ConnectionId clientId) const;

  String clientDescriptor(ConnectionId clientId) const;
  unsigned clientConnectionVersion(ConnectionId clientId) const;

  String clientNick(ConnectionId clientId) const;
  Maybe<ConnectionId> findNick(String const& nick) const;

  String clientAccount(ConnectionId clientId) const;

  Maybe<Uuid> uuidForClient(ConnectionId clientId) const;
  Maybe<ConnectionId> clientForUuid(Uuid const& uuid) const;

  void adminBroadcast(String const& text);
  void adminWhisper(ConnectionId clientId, String const& text);
  ServerCommandResult adminCommand(String text);

  bool isAdmin(ConnectionId clientId) const;
  bool canBecomeAdmin(ConnectionId clientId) const;
  void setAdmin(ConnectionId clientId, bool admin);

  bool serverDebug(ConnectionId clientId) const;
  void setServerDebug(ConnectionId clientId, bool serverDebug);

  bool isLocal(ConnectionId clientId) const;

  bool isPvp(ConnectionId clientId) const;
  void setPvp(ConnectionId clientId, bool pvp);

  RpcPromise<Json> sendWorldMessage(WorldId const& worldId, String const& message, JsonArray const& args = {});

  void clientWarpPlayer(ConnectionId clientId, WarpAction action, bool deploy = false);
  void clientFlyShip(ConnectionId clientId, Vec3I const& system, SystemLocation const& location, Json const& settings = {});
  WorldId clientWorld(ConnectionId clientId) const;
  CelestialCoordinate clientShipCoordinate(ConnectionId clientId) const;

  ClockPtr universeClock() const;
  UniverseSettingsPtr universeSettings() const;

  CelestialDatabasePtr celestialDatabase() override;

  // If the client exists and is in a valid connection state, executes the
  // given function on the client world and player object in a thread safe way.
  // Returns true if function was called, false if client was not found or in
  // an invalid connection state.
  bool executeForClient(ConnectionId clientId, function<void(WorldServer*, PlayerPtr)> action);
  void disconnectClient(ConnectionId clientId, String const& reason);
  void banUser(ConnectionId clientId, String const& reason, pair<bool, bool> banType, Maybe<int> timeout);
  bool unbanIp(String const& addressString);
  bool unbanUuid(String const& uuidString);

  bool updatePlanetType(CelestialCoordinate const& coordinate, String const& newType, String const& weatherBiome);

  bool setWeather(CelestialCoordinate const& coordinate, String const& weatherName, bool force = false);

  StringList weatherList(CelestialCoordinate const& coordinate);
  
  void createCustomWorld(CustomWorldId const& customWorld, WorldTemplatePtr worldTemplate);

  bool sendPacket(ConnectionId clientId, PacketPtr packet);
  
  void passMessage(Universe::Message&& message) override;
  
  RpcPromise<Json> sendUniverseMessage(ConnectionId const& connectionId, String const& message, JsonArray const& args = {}) override;
  
  Maybe<ChainableJsonMessageResponse> receiveMessage(String const& message, bool const& local, JsonArray const& args) override;
  
  void executeActionLater(UniverseAction action) override;

protected:
  virtual void run() override;

private:
  struct TimeoutBan {
    int64_t banExpiry;
    String reason;
    Maybe<HostAddress> ip;
    Maybe<Uuid> uuid;
  };
  
  struct WorldServerPromise {
    Variant<WorkerPoolPromise<WorldServerThreadPtr>,RpcPromise<WorldChunks>> currentPromise;
    Maybe<function<WorkerPoolPromise<WorldServerThreadPtr>(WorldChunks)>> producer;
    
    double startTime;
    
    WorldServerPromise(function<WorkerPoolPromise<WorldServerThreadPtr>(WorldChunks)> producer, RpcPromise<WorldChunks> promise);
    WorldServerPromise(WorkerPoolPromise<WorldServerThreadPtr> promise);
    
    bool done() const;
    bool poll();
    
    WorldServerThreadPtr get();
  };

  struct PendingSystemWorld {
    WorkerPoolPromise<SystemWorldServerPtr> promise;
    int64_t lastRequest;
  };

  enum class TcpState : uint8_t { No, Yes, Fuck };

  void processUniverseFlags();
  void sendPendingChat();
  void updateTeams();
  void updateShips();
  void sendClockUpdates();
  void sendClientContextUpdate(ServerClientContextPtr clientContext);
  void sendClientContextUpdates();
  void kickErroredPlayers();
  void reapConnections();
  void processPlanetTypeChanges();
  void warpPlayers();
  // Neither the main lock nor the clients lock may be held when calling these.
  void warpPlayer(ConnectionId clientId);
  void openSubWorlds(ConnectionId clientId);
  // Keeps the client connected until endWarp, without holding a lock. Returns
  // nothing if the client is gone or already disconnecting.
  ServerClientContextPtr beginWarp(ConnectionId clientId);
  void endWarp();
  // Neither the main lock nor the clients lock may be held when calling these.
  void flyShips();
  void arriveShips();
  void respondToCelestialRequests();
  // Scripts run with the Lua lock and can take the main lock. Do not hold the
  // main lock while taking the Lua lock.
  void processChat();
  void clearBrokenWorlds();
  void handleWorldMessages();
  void handleUniverseMessages();
  void shutdownInactiveWorlds();
  void doTriggeredStorage();

  void saveSettings();
  void loadSettings();

  void startLuaScripts();
  void updateLua();
  void stopLua();

  // Either returns the default configured starter world, or a new randomized
  // starter world, or if a randomized world is not yet available, starts a job
  // to find a randomized starter world and returns nothing until it is ready.
  Maybe<CelestialCoordinate> nextStarterWorld();

  // If the index cannot be read, no temporary world is deleted and the index is
  // not written until it can be read.
  void loadTempWorldIndex();
  void saveTempWorldIndex();
  String tempWorldFile(InstanceWorldId const& worldId) const;

  Maybe<String> isBannedUser(Maybe<HostAddress> hostAddress, Uuid playerUuid) const;
  void doTempBan(ConnectionId clientId, String const& reason, pair<bool, bool> banType, int timeout);
  void doPermBan(ConnectionId clientId, String const& reason, pair<bool, bool> banType);
  void removeTimedBan();

  void addCelestialRequests(ConnectionId clientId, List<CelestialRequest> requests);

  void worldUpdated(WorldServerThread* worldServer);
  void systemWorldUpdated(SystemWorldServerThread* systemWorldServer);
  void packetsReceived(UniverseConnectionServer* connectionServer, ConnectionId clientId, List<PacketPtr> packets);

  void acceptConnection(UniverseConnection connection, Maybe<HostAddress> remoteAddress);

  // Runs scripts and waits for a world, so neither the main lock nor the
  // clients lock may be held when calling
  WarpToWorld resolveWarpAction(WarpAction warpAction, ConnectionId clientId, bool deploy) const;
  // Clients read lock must be held when calling
  bool canWarpToShip(ConnectionId clientId, Uuid const& targetShipUuid) const;

  void doDisconnection(ConnectionId clientId, String const& reason);

  // Clients read lock must be held when calling
  Maybe<ConnectionId> getClientForUuid(Uuid const& uuid) const;

  // Get the world only if it is already loaded, Main lock must be held when
  // calling.
  WorldServerThreadPtr getWorld(WorldId const& worldId);

  // If the world is not created, block and load it, otherwise just return the
  // loaded world.  The scripts of the new world can call the universe, so
  // neither the main lock nor the clients lock may be held when calling.
  WorldServerThreadPtr createWorld(WorldId const& worldId);

  // Trigger off-thread world creation, returns a value when the creation is
  // finished, either successfully or with an error.  Main lock and Clients
  // read lock must be held when calling.
  Maybe<WorldServerThreadPtr> triggerWorldCreation(WorldId const& worldId);

  // Main lock and clients read lock must be held when calling world promise
  // generators
  Maybe<WorldServerPromise> makeWorldPromise(WorldId const& worldId);
  Maybe<WorldServerPromise> shipWorldPromise(ClientShipWorldId const& uuid);
  Maybe<WorldServerPromise> celestialWorldPromise(CelestialWorldId const& coordinate);
  Maybe<WorldServerPromise> instanceWorldPromise(InstanceWorldId const& instanceWorld);
  Maybe<WorldServerPromise> customWorldPromise(CustomWorldId const& customWorld, Maybe<WorldTemplatePtr> worldTemplate = {});
  Maybe<WorldServerPromise> clientCustomWorldPromise(ClientCustomWorldId const& clientCustomWorld, Maybe<WorldTemplatePtr> worldTemplate = {});
  
  void notifyWorldCreated(WorldId const& worldId);

  // Returns the system world if it is active. If not, loads or creates it
  // off-thread and returns nothing until it is ready. Throws if that failed, and
  // the next call then starts again.  Main lock must be held when calling.
  SystemWorldServerThreadPtr triggerSystemWorldCreation(Vec3I const& location);

  // Shows a message in the chat of this client.  Clients read lock must be held
  // when calling.
  void notifyClient(ConnectionId clientId, String const& text);

  bool instanceWorldStoredOrActive(InstanceWorldId const& worldId) const;

  // Signal that a world either failed to load, or died due to an exception,
  // kicks clients if that world is a ship world.  Main lock and clients read
  // lock must be held when calling.
  void worldDiedWithError(WorldId world, String const& reason = "Client ship world has errored");

  void worldCreationFailed(WorldId const& worldId, std::exception const& e);

  // Never leaves a client without a world: sends it to its ship, or disconnects
  // it if that is what failed.  The failed request must already be out of
  // m_pendingPlayerWarps.  Main lock and clients read lock must be held when
  // calling.
  void warpFailed(ConnectionId clientId, WarpAction const& action, WorldId const& toWorld, bool worldLoaded);

  // Get SkyParameters if the coordinate is a valid world, and empty
  // SkyParameters otherwise.
  SkyParameters celestialSkyParameters(CelestialCoordinate const& coordinate) const;

  mutable RecursiveMutex m_mainLock;
  
  bool m_isLocal;

  String m_storageDirectory;
  ByteArray m_assetsDigest;
  Maybe<LockFile> m_storageDirectoryLock;
  StringMap<StringList> m_speciesShips;
  CelestialMasterDatabasePtr m_celestialDatabase;
  ClockPtr m_universeClock;
  UniverseSettingsPtr m_universeSettings;
  WorkerPool m_workerPool;
  // Separate, so that joining does not have to wait for worlds to be generated.
  WorkerPool m_systemWorldPool;

  int64_t m_storageTriggerDeadline;
  int64_t m_clearBrokenWorldsDeadline;
  int64_t m_lastClockUpdateSent;
  atomic<bool> m_stop;
  atomic<TcpState> m_tcpState;

  mutable ReadersWriterMutex m_clientsLock;
  unsigned m_maxPlayers;
  IdMap<ConnectionId, ServerClientContextPtr> m_clients;

  shared_ptr<atomic<bool>> m_pause;
  bool m_secureWarps;
  Map<WorldId, Maybe<WorldServerPromise>> m_worlds;
  // Why a world could not be created, as text for the player.
  Map<WorldId, String> m_worldFailures;
  Map<InstanceWorldId, pair<int64_t, int64_t>> m_tempWorldIndex;
  // Set while the index on disk could not be read. The text is for the player.
  Maybe<String> m_unreadTempWorldIndex;
  // Set if the index was not complete at the start. A temporary world that is
  // not in it is then used, and not deleted.
  atomic<bool> m_keepUnindexedTempWorlds{false};
  Map<Vec3I, SystemWorldServerThreadPtr> m_systemWorlds;
  // Never has a system that is in m_systemWorlds, which writes to the same file.
  Map<Vec3I, PendingSystemWorld> m_pendingSystemWorlds;
  UniverseConnectionServerPtr m_connectionServer;

  RecursiveMutex m_connectionAcceptThreadsMutex;
  List<ThreadFunction<void>> m_connectionAcceptThreads;
  LinkedList<pair<UniverseConnection, int64_t>> m_deadConnections;

  ChatProcessorPtr m_chatProcessor;
  CommandProcessorPtr m_commandProcessor;
  TeamManagerPtr m_teamManager;

  HashMap<ConnectionId, pair<WarpAction, bool>> m_pendingPlayerWarps;
  Maybe<ConnectionId> m_warpingClient;
  HashSet<ConnectionId> m_disconnectingClients;
  HashMap<ConnectionId, HashMap<ClientSubWorldId, WorldId>> m_pendingSubWorlds;
  HashMap<ConnectionId, pair<tuple<Vec3I, SystemLocation, Json>, Maybe<double>>> m_queuedFlights;
  HashMap<ConnectionId, tuple<Vec3I, SystemLocation, Json>> m_pendingFlights;
  HashMap<ConnectionId, CelestialCoordinate> m_pendingArrivals;
  HashMap<ConnectionId, String> m_pendingDisconnections;
  HashMap<ConnectionId, List<WorkerPoolPromise<CelestialResponse>>> m_pendingCelestialRequests;
  List<pair<WorldId, UniverseFlagAction>> m_pendingFlagActions;
  HashMap<ConnectionId, List<tuple<String, ChatSendMode, JsonObject>>> m_pendingChat;
  Maybe<WorkerPoolPromise<CelestialCoordinate>> m_nextRandomizedStarterWorld;
  Map<WorldId, List<WorldServerThread::Message>> m_pendingWorldMessages;

  List<TimeoutBan> m_tempBans;

  mutable RecursiveMutex m_luaLock;
  LuaRootPtr m_luaRoot;
  ExplorationProfilePtr m_storyProfile;

  typedef LuaMessageHandlingComponent<LuaUpdatableComponent<LuaBaseComponent>> ScriptComponent;
  typedef shared_ptr<ScriptComponent> ScriptComponentPtr;
  StringMap<ScriptComponentPtr> m_scriptContexts;

  mutable RecursiveMutex m_messageLock;
  List<Universe::Message> m_universeMessages;
  
  HashMap<Uuid, pair<ConnectionId, MVariant<ConnectionId, RpcPromiseKeeper<Json>>>> m_universeMessageResponses;
  HashMap<Uuid, pair<ConnectionId, RpcPromise<Json>>> m_universeMessagePromises;
  
  mutable Mutex m_actionsMutex;
  List<UniverseAction> m_actions;
};

}
