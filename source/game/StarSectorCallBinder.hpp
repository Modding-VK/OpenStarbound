#pragma once

#include "StarSectorMsgBinding.hpp"
#include "StarSectorStepDriver.hpp"

#include <functional>

namespace Star {

// F5d / W-call-binder — SectorCall/msg drain on owner step (etapa 7).
// Cap KEEP: keepInactive / never bind ⇒ TLS stays off (oracle identical).
// ¬WorldServer · ¬edit SectorCall / MsgBinding / StepDriver algorithms.

using CallBinderHandler = std::function<void(SectorCall const&)>;

struct SectorCallBinder {
  LocalInbox inbox;
  CrossRegionOutbox outbox;
  // Source identity for TLS while scripts run (inbox/outbox pointers filled by binder).
  SectorMsgBindingContext base;
  CallBinderHandler handler;
  // Runs while Msg TLS is active (after optional wrapped hooks.scripts).
  std::function<void()> scriptsBody;
  // Cap KEEP: true ⇒ never setSectorMsgBinding (packaged/default path).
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

}
