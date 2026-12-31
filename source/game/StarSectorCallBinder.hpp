#pragma once

#include "StarSectorMsgBinding.hpp"
#include "StarSectorStepDriver.hpp"

#include <functional>

namespace Star {

// F5d / W-call-binder — SectorCall/msg drain on owner step (etapa 7).
// keepInactive ⇒ TLS stays off (tests and any caller that opts out).
// ObjectScriptCallGuard is the packaged object-script arm: same-region
// depth 1 stays inline. Cross-region queues on the guard outbox and is
// not applied in this cut.

using CallBinderHandler = std::function<void(SectorCall const&)>;

struct SectorCallBinder {
  LocalInbox inbox;
  CrossRegionOutbox outbox;
  // Source identity for TLS while scripts run (inbox/outbox pointers filled by binder).
  SectorMsgBindingContext base;
  CallBinderHandler handler;
  // Runs while Msg TLS is active (after optional wrapped hooks.scripts).
  std::function<void()> scriptsBody;
  // true ⇒ this binder does not arm TLS (tests / opt-out).
  bool keepInactive = false;

  uint32_t scriptsBoundActivations = 0;
  uint32_t inboxDrained = 0;
  uint32_t inboxHandled = 0;
  bool bindingWasActive = false;
};

void callBinderActivateForScripts(SectorCallBinder& b);
void callBinderClear(SectorCallBinder& b);
void callBinderDrainInbox(SectorCallBinder& b);

// Wire scripts (TLS Msg) + inboxLocal (drainLocalInbox). Other hooks stay caller-owned.
void callBindStepHooks(SectorStepHooks& hooks, SectorCallBinder& binder);

// One object script tick. Depth stays 1, so a nested same-region
// callScriptedEntity still runs inline and returns. The constructor saves
// the TLS context that was active. The destructor restores that context,
// including when the guarded call throws.
class ObjectScriptCallGuard {
public:
  ObjectScriptCallGuard(int64_t entityId, Vec2I tile, uint64_t step);
  ~ObjectScriptCallGuard();

  ObjectScriptCallGuard(ObjectScriptCallGuard const&) = delete;
  ObjectScriptCallGuard& operator=(ObjectScriptCallGuard const&) = delete;

  SectorCallBinder& binder();

private:
  SectorCallBinder m_binder;
  SectorMsgBindingContext m_previous;
};

}
