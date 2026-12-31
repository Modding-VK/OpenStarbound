#include "StarSectorCallBinder.hpp"

namespace Star {

void callBinderActivateForScripts(SectorCallBinder& b) {
  if (b.keepInactive) {
    clearSectorMsgBinding();
    b.bindingWasActive = false;
    return;
  }
  SectorMsgBindingContext ctx = b.base;
  ctx.active = true;
  ctx.inbox = &b.inbox;
  ctx.outbox = &b.outbox;
  setSectorMsgBinding(ctx);
  b.bindingWasActive = true;
  ++b.scriptsBoundActivations;
}

void callBinderClear(SectorCallBinder& b) {
  clearSectorMsgBinding();
  b.bindingWasActive = false;
}

void callBinderDrainInbox(SectorCallBinder& b) {
  auto taken = drainLocalInbox(b.inbox);
  b.inboxDrained += (uint32_t)taken.size();
  for (auto const& call : taken) {
    if (b.handler) {
      b.handler(call);
      ++b.inboxHandled;
    }
  }
}

ObjectScriptCallGuard::ObjectScriptCallGuard(int64_t entityId, Vec2I tile, uint64_t step) {
  // Copy before activate overwrites TLS. The pointers in that copy stay
  // valid while the outer binder is still alive.
  m_previous = sectorMsgBindingContext();
  m_binder.keepInactive = false;
  m_binder.base.step = step;
  m_binder.base.sourceId = entityId;
  m_binder.base.sourceSector = sectorIndexForTile(tile);
  regionCoordsForSector(m_binder.base.sourceSector, m_binder.base.sourceRegionX, m_binder.base.sourceRegionY);
  m_binder.base.depth = 1;
  m_binder.base.cap = SectorCallCapProduction;
  callBinderActivateForScripts(m_binder);
}

ObjectScriptCallGuard::~ObjectScriptCallGuard() {
  // Restore the saved context. Clearing TLS would drop an outer guard that
  // is still on the stack. This also runs when the guarded call throws.
  setSectorMsgBinding(m_previous);
  m_binder.bindingWasActive = false;
}

SectorCallBinder& ObjectScriptCallGuard::binder() {
  return m_binder;
}

void callBindStepHooks(SectorStepHooks& hooks, SectorCallBinder& binder) {
  auto prevScripts = hooks.scripts;
  hooks.scripts = [&binder, prevScripts]() {
    callBinderActivateForScripts(binder);
    if (prevScripts)
      prevScripts();
    if (binder.scriptsBody)
      binder.scriptsBody();
    callBinderClear(binder);
  };
  hooks.inboxLocal = [&binder]() { callBinderDrainInbox(binder); };
}

}
