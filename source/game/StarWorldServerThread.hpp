#pragma once

#include "StarWorldServer.hpp"
#include "StarWorldGenerationComputeRuntime.hpp"
#include "StarWorldGenerationWorldThreadScale.hpp"
#include "StarThread.hpp"
#include "StarRpcPromise.hpp"

namespace Star {

STAR_CLASS(WorldServerThread);
class NpcActorBridge;

// Runs a WorldServer in a separate thread and guards exceptions that occur in
// it.  All methods are designed to not throw exceptions, but will instead log
// the error and trigger the WorldServerThread error state.
class WorldServerThread : public Thread {
public:
  struct Message {
    String message;
    JsonArray args;
    RpcPromiseKeeper<Json> promise;
    uint64_t traceId = 0;
    int64_t queuedAtMicroseconds = 0;
  };

  typedef function<void(WorldServerThread*, WorldServer*)> WorldServerAction;

  WorldServerThread(WorldServerPtr server, WorldId worldId);
  ~WorldServerThread();

  WorldId worldId() const;

  void start();
  // Signals the WorldServerThread to stop and then joins it
  void stop();
  void setPause(shared_ptr<const atomic<bool>> pause);

  // An exception occurred from the actual WorldServer itself and the
  // WorldServerThread has stopped running.
  bool serverErrorOccurred();
  bool shouldExpire();

  bool spawnTargetValid(SpawnTarget const& spawnTarget);
  bool spawnTargetPending(SpawnTarget const& spawnTarget);

  bool addClient(ConnectionId clientId, SpawnTarget const& spawnTarget, bool isLocal, bool isAdmin = false, NetCompatibilityRules netRules = {}, ClientSubWorldId subWorldId = MainClientWorldId);
  // Returns final outgoing packets
  List<PacketPtr> removeClient(ConnectionId clientId);

  List<ConnectionId> clients() const;
  bool hasClient(ConnectionId clientId) const;
  bool noClients() const;
  ClientSubWorldId clientSubWorld(ConnectionId clientId) const;

  // Clients that have caused an error with incoming packets are removed from
  // the world and no further packets are handled from them.  They are still
  // added to this WorldServerThread, and must be removed and the final
  // outgoing packets should be sent to them.
  List<ConnectionId> erroredClients() const;

  void pushIncomingPackets(ConnectionId clientId, List<PacketPtr> packets);
  List<PacketPtr> pullOutgoingPackets(ConnectionId clientId);

  Maybe<Vec2F> playerRevivePosition(ConnectionId clientId) const;

  // Worlds use this to notify the universe server that their celestial type should change
  Maybe<pair<String, String>> pullNewPlanetType();

  // Executes the given action on the world in a thread safe context.  This
  // does *not* catch exceptions thrown by the action or set the server error
  // flag.
  void executeAction(WorldServerAction action);

  // If a callback is set here, then this is called after every world update,
  // also in a thread safe context.
  void setUpdateAction(WorldServerAction updateAction);

  // 
  void passMessages(List<Message>&& messages);

  void unloadAll(bool force = false);

  // Syncs all active sectors to disk and reads the full content of the world
  // into memory, useful for the ship.
  WorldChunks readChunks();

  // H5: inject provenanced Desktop gain_pipeline costs for live (!rehearsal) pumps.
  // Default unset — rehearsal/cloud never invents delivery timings.
  void setWorldThreadCalibratedGainSample(WorldGenerationCalibratedGainSample sample);
  WorldGenerationWorldThreadScaleSnapshot worldThreadScaleSnapshot() const;
  // Last H4 SelectionQuery decision from a calibrated live pump (GPU-05).
  WorldGenerationComputeSelectionRecord lastGpu05Selection() const;

protected:
  virtual void run();

private:
  void update(WorldServerFidelity fidelity);
  void sync();

  mutable RecursiveMutex m_mutex;

  HashSet<ConnectionId> m_clients;

  WorldServerPtr m_worldServer;
  unique_ptr<NpcActorBridge> m_npcActorBridge;
  // GPU-02 opt-in: owned/pumped only on this world thread; never publishes to the live world.
  unique_ptr<WorldGenerationComputeRuntime> m_computeRuntime;
  // H5 / GPU-05: observe pump signals; SelectionQuery on calibrated live pumps.
  WorldGenerationWorldThreadScaleRecorder m_worldThreadScale;
  Maybe<WorldGenerationCalibratedGainSample> m_worldThreadCalibratedGain;
  WorldGenerationComputeSelectionRecord m_lastGpu05Selection;
  WorldId m_worldId;
  WorldServerAction m_updateAction;

  mutable RecursiveMutex m_queueMutex;
  Map<ConnectionId, List<PacketPtr>> m_incomingPacketQueue;
  Map<ConnectionId, List<PacketPtr>> m_outgoingPacketQueue;

  mutable RecursiveMutex m_messageMutex;
  List<Message> m_messages;

  atomic<bool> m_stop;
  shared_ptr<const atomic<bool>> m_pause;
  mutable atomic<bool> m_errorOccurred;
  mutable atomic<bool> m_shouldExpire;
};

}
