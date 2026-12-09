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
