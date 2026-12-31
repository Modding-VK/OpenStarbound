#include "StarChatProcessor.hpp"

namespace Star {

char const* ChatProcessor::ServerNick = "server";

String ChatProcessor::connectClient(ConnectionId clientId, String nick) {
  RecursiveMutexLocker locker(m_mutex);

  if (nick.empty())
    nick = strf("Player_{}", clientId);

  nick = makeNickUnique(nick);

  for (auto& pair : m_clients) {
    pair.second.pendingMessages.append({
        {MessageContext::Broadcast},
        ServerConnectionId,
        ServerNick,
        strf("Player '{}' connected", nick)
      });
  }

  m_clients.add(clientId, ClientInfo(clientId, nick));
  m_nicks[nick] = clientId;
  return nick;
}

List<ChatReceivedMessage> ChatProcessor::disconnectClient(ConnectionId clientId) {
  RecursiveMutexLocker locker(m_mutex);

  for (auto channel : clientChannels(clientId))
    leaveChannel(clientId, channel);

  auto clientInfo = m_clients.take(clientId);

  m_nicks.remove(clientInfo.nick);

  for (auto& pair : m_clients) {
    pair.second.pendingMessages.append({
        {MessageContext::Broadcast},
        ServerConnectionId,
        ServerNick,
        strf("Player '{}' disconnected", clientInfo.nick)
      });
  }

  return clientInfo.pendingMessages;
}

List<ConnectionId> ChatProcessor::clients() const {
  RecursiveMutexLocker locker(m_mutex);
  return m_clients.keys();
}

bool ChatProcessor::hasClient(ConnectionId clientId) const {
  RecursiveMutexLocker locker(m_mutex);
  return m_clients.contains(clientId);
}

Maybe<ConnectionId> ChatProcessor::findNick(String const& nick) const {
  RecursiveMutexLocker locker(m_mutex);
  if (auto m = m_nicks.maybe(nick))
    return m;
  if (nick == ServerNick)
    return ServerConnectionId;
  return {};
}

String ChatProcessor::connectionNick(ConnectionId clientId) const {
  RecursiveMutexLocker locker(m_mutex);

  if (clientId == ServerConnectionId)
    return ServerNick;
  else
    return m_clients.get(clientId).nick;
}

String ChatProcessor::renick(ConnectionId clientId, String const& nick) {
  RecursiveMutexLocker locker(m_mutex);

  // ServerConnectionId is not a chat client. A missing origin must not throw
  // and must not insert a player into m_clients.
  auto clientInfo = m_clients.ptr(clientId);
  if (!clientInfo) {
    if (clientId == ServerConnectionId)
      return ServerNick;
    return {};
  }

  m_nicks.remove(clientInfo->nick);

  clientInfo->nick = makeNickUnique(nick);
  m_clients.get(clientId).nick = nick;
  m_nicks[nick] = clientId;
  return nick;
}

bool ChatProcessor::joinChannel(ConnectionId clientId, String const& channelName) {
  RecursiveMutexLocker locker(m_mutex);

  // Right now channels are simply created on join if they don't exist.
  return m_channels[channelName].add(clientId);
}

bool ChatProcessor::leaveChannel(ConnectionId clientId, String const& channelName) {
  RecursiveMutexLocker locker(m_mutex);
  return m_channels[channelName].remove(clientId);
}

StringList ChatProcessor::clientChannels(ConnectionId clientId) const {
  RecursiveMutexLocker locker(m_mutex);

  StringList channels;
  for (auto const& pair : m_channels) {
    if (pair.second.contains(clientId))
      channels.append(pair.first);
  }
  return channels;
}

StringList ChatProcessor::activeChannels() const {
  RecursiveMutexLocker locker(m_mutex);

  StringList channels;
  for (auto const& pair : m_channels) {
    if (!pair.second.empty())
      channels.append(pair.first);
  }
  return channels;
}

void ChatProcessor::broadcast(ConnectionId sourceConnectionId, String const& text, JsonObject data) {
  RecursiveMutexLocker locker(m_mutex);

  ChatReceivedMessage message = {
    {MessageContext::Broadcast},
    sourceConnectionId,
    connectionNick(sourceConnectionId),
    text
  };

  message.data = std::move(data);

  if (handleCommand(message, locker))
    return;

  for (auto& pair : m_clients)
    pair.second.pendingMessages.append(message);
}

void ChatProcessor::message(ConnectionId sourceConnectionId, MessageContext::Mode mode, String const& channelName, String const& text, JsonObject data) {
  RecursiveMutexLocker locker(m_mutex);

  ChatReceivedMessage message = {
    {mode, channelName},
    sourceConnectionId,
    connectionNick(sourceConnectionId),
    text
  };

  message.data = std::move(data);

  if (handleCommand(message, locker))
    return;

  for (auto clientId : m_channels[channelName]) {
    auto& clientInfo = m_clients.get(clientId);
    clientInfo.pendingMessages.append(message);
  }
}

void ChatProcessor::whisper(ConnectionId sourceConnectionId, ConnectionId targetClientId, String const& text, JsonObject data) {
  RecursiveMutexLocker locker(m_mutex);

  // A missing origin is not a chat client. Do not invent a player and do not
  // throw. ServerConnectionId is a valid origin even though it is not in
  // m_clients.
  String fromNick;
  if (sourceConnectionId == ServerConnectionId) {
    fromNick = ServerNick;
  } else if (auto sourceClient = m_clients.ptr(sourceConnectionId)) {
    fromNick = sourceClient->nick;
  } else {
    return;
  }

  ChatReceivedMessage message = {
    {MessageContext::Whisper},
    sourceConnectionId,
    fromNick,
    text
  };

  message.data = std::move(data);

  if (handleCommand(message, locker))
    return;

  if (sourceConnectionId != ServerConnectionId) {
    if (auto sourceClient = m_clients.ptr(sourceConnectionId))
      sourceClient->pendingMessages.append(message);
  }

  // A missing destination, including ServerConnectionId, has no queue.
  if (auto targetClient = m_clients.ptr(targetClientId))
    targetClient->pendingMessages.append(message);
}

void ChatProcessor::adminBroadcast(String const& text) {
  RecursiveMutexLocker locker(m_mutex);
  broadcast(ServerConnectionId, text);
}

void ChatProcessor::adminMessage(MessageContext::Mode context, String const& channelName, String const& text) {
  RecursiveMutexLocker locker(m_mutex);
  ChatProcessor::message(ServerConnectionId, context, channelName, text);
}

void ChatProcessor::adminWhisper(ConnectionId targetClientId, String const& text) {
  RecursiveMutexLocker locker(m_mutex);
  whisper(ServerConnectionId, targetClientId, text);
}

List<ChatReceivedMessage> ChatProcessor::pullPendingMessages(ConnectionId clientId) {
  RecursiveMutexLocker locker(m_mutex);
  // ServerConnectionId never enters connectClient. Returning its command
  // replies must not call m_clients.get or add a player.
  if (clientId == ServerConnectionId)
    return take(m_serverCommandResults);
  if (m_clients.contains(clientId))
    return take(m_clients.get(clientId).pendingMessages);
  return {};
}

void ChatProcessor::setCommandHandler(CommandHandler commandHandler) {
  RecursiveMutexLocker locker(m_mutex);
  m_commandHandler = commandHandler;
}

void ChatProcessor::clearCommandHandler() {
  RecursiveMutexLocker locker(m_mutex);
  m_commandHandler = {};
}

ChatProcessor::ClientInfo::ClientInfo(ConnectionId clientId, String const& nick) : clientId(clientId), nick(nick) {}

String ChatProcessor::makeNickUnique(String nick) {
  while (m_nicks.contains(nick) || nick == ServerNick)
    nick.append("_");

  return nick;
}

void ChatProcessor::enqueueCommandResult(ConnectionId origin, String const& response) {
  if (response.empty())
    return;

  ChatReceivedMessage result = {
      MessageContext(MessageContext::CommandResult),
      ServerConnectionId,
      connectionNick(ServerConnectionId),
      response
    };

  if (auto client = m_clients.ptr(origin)) {
    client->pendingMessages.append(std::move(result));
    return;
  }

  // A server-origin command has no chat client. Keep the reply in the
  // server queue instead of throwing or inventing a player.
  if (origin == ServerConnectionId)
    m_serverCommandResults.append(std::move(result));
}

bool ChatProcessor::handleCommand(ChatReceivedMessage& message, RecursiveMutexLocker& locker) {
  if (!message.text.beginsWith("/")) {
    return false;
  } else if (message.text.beginsWith("//")) {
    message.text = message.text.substr(1);
    return false;
  }

  String commandLine = message.text.substr(1);
  String command = commandLine.extract();

  String response;

  if (command == "nick") {
    // /nick only renames a connected chat client. A server origin, or any
    // other origin without a client, is consumed and changes no nick.
    if (m_clients.contains(message.fromConnection)) {
      auto newNick = renick(message.fromConnection, commandLine.trim());
      response = strf("Nick changed to {}", newNick);
    }
  } else if (command == "w") {
    String target = commandLine.extract();
    if (m_nicks.contains(target))
      whisper(message.fromConnection, m_nicks.get(target), commandLine.trim());
    else
      response = strf("No such nick {}", target);
  } else if (m_commandHandler) {
    // The handler can wait for the client's world. A script on that world may
    // ask for a nick or send admin chat, which needs this mutex.
    auto handler = m_commandHandler;
    ConnectionId fromConnection = message.fromConnection;
    locker.unlock();
    ServerCommandResult res;
    try {
      res = handler(fromConnection, command, commandLine);
    } catch (...) {
      locker.lock();
      throw;
    }
    locker.lock();
    // The client can leave while the command waits for the world.
    if (fromConnection != ServerConnectionId && !m_clients.contains(fromConnection))
      return true;
    if (res.is<String>()) {
      response = res.get<String>();
    } else {
      Uuid uuid;
      m_commandPromises[uuid] = make_pair(fromConnection, res.get<RpcPromise<String>>());
    }
  } else {
    response = strf("No such command {}", command);
  }

  enqueueCommandResult(message.fromConnection, response);

  return true;
}

void ChatProcessor::updatePromises() {
  RecursiveMutexLocker locker(m_mutex);
  for (auto& uuid : m_commandPromises.keys()) {
    if (m_commandPromises[uuid].second.finished()) {
      String response;
      if (m_commandPromises[uuid].second.succeeded()) {
        response = *m_commandPromises[uuid].second.result();
      } else {
        response = strf("Error: {}", *m_commandPromises[uuid].second.error());
      }
      enqueueCommandResult(m_commandPromises[uuid].first, response);
      m_commandPromises.remove(uuid);
    }
  }
}

}
