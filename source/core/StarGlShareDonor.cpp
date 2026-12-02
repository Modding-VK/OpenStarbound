#include "StarGlShareDonor.hpp"

#include <cstdio>
#include <cstring>
#include <mutex>

namespace Star {

namespace {

std::mutex g_mutex;
uint64_t g_nextId = 1;
GlShareDonorToken g_active{};
GlShareDonorToken g_siblingToken{};
void* g_donorContext = nullptr;
void* g_donorWindow = nullptr;
void* g_sharedContext = nullptr;
void* g_sharedWindow = nullptr;
bool g_sharedClaimed = false;
bool g_productShareOptIn = false;
char g_backend[32] = {};

void clearSharedUnlocked() {
  g_sharedContext = nullptr;
  g_sharedWindow = nullptr;
  g_sharedClaimed = false;
  g_siblingToken = {};
}

void clearDonorUnlocked() {
  g_active = {};
  g_donorContext = nullptr;
  g_donorWindow = nullptr;
  g_backend[0] = '\0';
  clearSharedUnlocked();
}

} // namespace

bool GlShareDonorRegistry::hookImplemented() noexcept {
  return true;
}

bool GlShareDonorRegistry::shareSyncWired() noexcept {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_sharedContext != nullptr && g_sharedWindow != nullptr;
}

char const* GlShareDonorRegistry::shareSyncClaimState() noexcept {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_sharedContext || !g_sharedWindow)
    return "not_wired";
  return g_sharedClaimed ? "wired_claimed" : "wired_unclaimed";
}

bool GlShareDonorRegistry::hasClaimedSharedSibling() noexcept {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_sharedClaimed && g_sharedContext != nullptr && g_sharedWindow != nullptr;
}

void GlShareDonorRegistry::setProductShareOptIn(bool enabled) noexcept {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_productShareOptIn = enabled;
}

bool GlShareDonorRegistry::productShareOptIn() noexcept {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_productShareOptIn;
}

Maybe<GlShareDonorToken> GlShareDonorRegistry::publish(
    void* nativeContext, void* nativeWindow, char const* backend) noexcept {
  if (!nativeContext || !nativeWindow || !backend || backend[0] == '\0')
    return {};

  std::lock_guard<std::mutex> lock(g_mutex);
  // OT-25 CONDITIONAL: never clear claimed sibling bookkeeping from republish.
  if (g_sharedClaimed)
    return {};
  // Unclaimed sibling still registered — caller must takeUnclaimed…ForDestroy first.
  if (g_sharedContext || g_sharedWindow)
    return {};

  clearDonorUnlocked();

  GlShareDonorToken token;
  token.id = g_nextId++;
  if (token.id == 0)
    token.id = g_nextId++;
  g_active = token;
  g_donorContext = nativeContext;
  g_donorWindow = nativeWindow;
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
  // Claimed sibling is owned by GlDevice — drop donor only.
  if (g_sharedClaimed) {
    g_donorContext = nullptr;
    g_donorWindow = nullptr;
    g_active = {};
    g_backend[0] = '\0';
    return;
  }
  clearDonorUnlocked();
}

void GlShareDonorRegistry::revokeAll() noexcept {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_sharedClaimed) {
    g_donorContext = nullptr;
    g_donorWindow = nullptr;
    g_active = {};
    g_backend[0] = '\0';
    return;
  }
  clearDonorUnlocked();
}

bool GlShareDonorRegistry::isValid(GlShareDonorToken token) noexcept {
  if (!token.valid())
    return false;
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_active.id == token.id && g_donorContext != nullptr && g_donorWindow != nullptr;
}

bool GlShareDonorRegistry::hasActiveDonor() noexcept {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_active.valid() && g_donorContext != nullptr && g_donorWindow != nullptr;
}

Maybe<GlShareDonorToken> GlShareDonorRegistry::activeToken() noexcept {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_active.valid() || !g_donorContext || !g_donorWindow)
    return {};
  return g_active;
}

char const* GlShareDonorRegistry::activeBackend() noexcept {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_backend[0] ? g_backend : "";
}

bool GlShareDonorRegistry::attachSharedSibling(
    GlShareDonorToken token, void* sharedContext, void* sharedWindow) noexcept {
  if (!token.valid() || !sharedContext || !sharedWindow)
    return false;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_active.id != token.id || !g_donorContext)
    return false;
  if (g_sharedContext || g_sharedClaimed)
    return false;
  g_sharedContext = sharedContext;
  g_sharedWindow = sharedWindow;
  g_sharedClaimed = false;
  g_siblingToken = token;
  return true;
}

bool GlShareDonorRegistry::hasUnclaimedSharedSibling() noexcept {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_sharedContext && g_sharedWindow && !g_sharedClaimed;
}

Maybe<GlShareNativePair> GlShareDonorRegistry::claimSharedSibling(
    GlShareDonorToken token) noexcept {
  if (!token.valid())
    return {};
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_sharedContext || !g_sharedWindow || g_sharedClaimed)
    return {};
  if (g_siblingToken.id != token.id)
    return {};
  GlShareNativePair pair;
  pair.context = g_sharedContext;
  pair.window = g_sharedWindow;
  g_sharedClaimed = true;
  return pair;
}

Maybe<GlShareNativePair> GlShareDonorRegistry::donorNativeForShareCreate(
    GlShareDonorToken token) noexcept {
  if (!token.valid())
    return {};
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_active.id != token.id || !g_donorContext || !g_donorWindow)
    return {};
  GlShareNativePair pair;
  pair.context = g_donorContext;
  pair.window = g_donorWindow;
  return pair;
}

Maybe<GlShareNativePair> GlShareDonorRegistry::takeUnclaimedSharedSiblingForDestroy(
    GlShareDonorToken token) noexcept {
  if (!token.valid())
    return {};
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_siblingToken.id != token.id || !g_sharedContext || !g_sharedWindow || g_sharedClaimed)
    return {};
  GlShareNativePair pair;
  pair.context = g_sharedContext;
  pair.window = g_sharedWindow;
  clearSharedUnlocked();
  return pair;
}

void GlShareDonorRegistry::notifyClaimedSiblingDestroyed(GlShareDonorToken token) noexcept {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_sharedClaimed)
    return;
  if (token.valid() && g_siblingToken.valid() && g_siblingToken.id != token.id)
    return;
  clearSharedUnlocked();
}

char const* GlShareDonorRegistry::status() noexcept {
  static char line[256];
  std::lock_guard<std::mutex> lock(g_mutex);
  char const* sync = "not_wired";
  if (g_sharedContext && g_sharedWindow)
    sync = g_sharedClaimed ? "wired_claimed" : "wired_unclaimed";
  if (g_active.valid() && g_donorContext) {
    std::snprintf(line, sizeof(line),
        "gl_share_donor=active; hook=implemented; backend=%s; token=%llu; "
        "share_sync=%s; share_activation=opt_in_gated; dense_uint32=n/a",
        g_backend[0] ? g_backend : "?", (unsigned long long)g_active.id, sync);
  } else {
    std::snprintf(line, sizeof(line),
        "gl_share_donor=inactive; hook=implemented; backend=; token=0; "
        "share_sync=%s; share_activation=opt_in_gated; dense_uint32=n/a",
        sync);
  }
  return line;
}

}
