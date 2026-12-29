#include "StarJsonRpc.hpp"
#include "StarDataStreamDevices.hpp"
#include "StarLogging.hpp"

namespace Star {

JsonRpcInterface::~JsonRpcInterface() {}

JsonRpc::JsonRpc() {
  m_requestId = 0;
}

void JsonRpc::registerHandler(String const& handler, JsonRpcRemoteFunction func) {
  MutexLocker locker(m_mutex);
  if (m_handlers.contains(handler))
    throw JsonRpcException(strf("Handler by that name already exists '{}'", handler));
  m_handlers.add(handler, std::move(func));
}

void JsonRpc::registerHandlers(JsonRpcHandlers const& handlers) {
  for (auto const& pair : handlers)
    registerHandler(pair.first, pair.second);
}

void JsonRpc::removeHandler(String const& handler) {
  MutexLocker locker(m_mutex);
  if (!m_handlers.contains(handler))
    throw JsonRpcException(strf("No such handler by the name '{}'", handler));

  m_handlers.remove(handler);
}

void JsonRpc::clearHandlers() {
  MutexLocker locker(m_mutex);
  m_handlers.clear();
}

RpcPromise<Json> JsonRpc::invokeRemote(String const& handler, Json const& arguments) {
  MutexLocker locker(m_mutex);
  uint64_t id = m_requestId++;
  JsonObject request;
  m_pending.append(JsonObject{
      {"command", "request"},
      {"id", id},
      {"handler", handler},
      {"arguments", arguments}
    });

  auto pair = RpcPromise<Json>::createPair();
  m_pendingResponse.add(id, pair.second);

  return pair.first;
}

bool JsonRpc::sendPending() const {
  MutexLocker locker(m_mutex);
  return !m_pending.empty();
}

ByteArray JsonRpc::send() {
  List<Json> pending;
  {
    MutexLocker locker(m_mutex);
    if (m_pending.empty())
      return {};
    pending = take(m_pending);
  }

  DataStreamBuffer buffer;
  buffer.writeContainer(pending);
  return buffer.takeData();
}

void JsonRpc::receive(ByteArray const& inbuffer) {
  if (inbuffer.empty())
    return;

  DataStreamBuffer buffer(inbuffer);
  List<Json> inbound;
  buffer.readContainer(inbound);

  for (auto request : inbound) {
    if (request.get("command") == "request") {
      try {
        auto handlerName = request.getString("handler");
        JsonRpcRemoteFunction handler;
        {
          MutexLocker locker(m_mutex);
          if (!m_handlers.contains(handlerName))
            throw JsonRpcException(strf("Unknown handler '{}'", handlerName));
          handler = m_handlers[handlerName];
        }
        // Do not hold m_mutex across the handler. Server handlers such as
        // world.containerPutItems wait for a world here.
        Json result = handler(request.get("arguments"));
        MutexLocker locker(m_mutex);
        m_pending.append(JsonObject{
            {"command", "response"},
            {"id", request.get("id")},
            {"result", std::move(result)}
          });
      } catch (std::exception& e) {
        Logger::error("Exception while handling variant rpc request handler call. {}", outputException(e, false));
        MutexLocker locker(m_mutex);
        m_pending.append(JsonObject{
            {"command", "fail"},
            {"id", request.get("id")}
          });
      }

    } else if (request.get("command") == "response") {
      try {
        RpcPromiseKeeper<Json> responseHandler;
        {
          MutexLocker locker(m_mutex);
          responseHandler = m_pendingResponse.take(request.getUInt("id"));
        }
        responseHandler.fulfill(request.get("result"));
      } catch (std::exception& e) {
        Logger::error("Exception while handling variant rpc response handler call. {}", outputException(e, true));
      }

    } else if (request.get("command") == "fail") {
      try {
        RpcPromiseKeeper<Json> responseHandler;
        {
          MutexLocker locker(m_mutex);
          responseHandler = m_pendingResponse.take(request.getUInt("id"));
        }
        responseHandler.fulfill({});
      } catch (std::exception& e) {
        Logger::error("Exception while handling variant rpc failure handler call. {}", outputException(e, true));
      }
    }
  }
}

}
