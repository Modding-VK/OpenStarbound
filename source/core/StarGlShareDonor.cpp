#include "StarGlShareDonor.hpp"

#include <cstdio>
#include <cstring>
#include <mutex>

namespace Star {

namespace {

std::mutex g_mutex;
uint64_t g_nextId = 1;
GlShareDonorToken g_active{};
void* g_native = nullptr;
char g_backend[32] = {};

} // namespace

bool GlShareDonorRegistry::hookImplemented() noexcept {
  return true;
}

Maybe<GlShareDonorToken> GlShareDonorRegistry::publish(
    void* nativeContext, char const* backend) noexcept {
  if (!nativeContext || !backend || backend[0] == '\0')
    return {};

  std::lock_guard<std::mutex> lock(g_mutex);
  // Replace any previous donor (single active Application context).
  g_active = {};
  g_native = nullptr;
  g_backend[0] = '\0';

  GlShareDonorToken token;
  token.id = g_nextId++;
  if (token.id == 0)
    token.id = g_nextId++;
  g_active = token;
  g_native = nativeContext;
  std::snprintf(g_backend, sizeof(g_backend), "%s", backend);
  g_backend[sizeof(g_backend) - 1] = '\0';
  return token;
}

void GlShareDonorRegistry::revoke(GlShareDonorToken token) noexcept {
  if (!token.valid())
    return;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_active.id != token.id)
    return;
  g_active = {};
  g_native = nullptr;
  g_backend[0] = '\0';
}

void GlShareDonorRegistry::revokeAll() noexcept {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_active = {};
  g_native = nullptr;
  g_backend[0] = '\0';
}

bool GlShareDonorRegistry::isValid(GlShareDonorToken token) noexcept {
  if (!token.valid())
    return false;
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_active.id == token.id && g_native != nullptr;
}

bool GlShareDonorRegistry::hasActiveDonor() noexcept {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_active.valid() && g_native != nullptr;
}

Maybe<GlShareDonorToken> GlShareDonorRegistry::activeToken() noexcept {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_active.valid() || !g_native)
    return {};
  return g_active;
}

char const* GlShareDonorRegistry::activeBackend() noexcept {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_backend[0] ? g_backend : "";
}

char const* GlShareDonorRegistry::status() noexcept {
  // Stable probe line — no pointers. Thread-safe snapshot into static buffer.
  static char line[192];
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_active.valid() && g_native) {
    std::snprintf(line, sizeof(line),
        "gl_share_donor=active; hook=implemented; backend=%s; token=%llu; "
        "share_activation=blocked_sync; dense_uint32=n/a",
        g_backend[0] ? g_backend : "?", (unsigned long long)g_active.id);
  } else {
    std::snprintf(line, sizeof(line),
        "gl_share_donor=inactive; hook=implemented; backend=; token=0; "
        "share_activation=blocked_sync; dense_uint32=n/a");
  }
  return line;
}

}
