# H1 G2-B — LivePublish runtime wire (flag default-off)

**Date:** 2026-11-29  
**Branch (local HOLD):** `cursor/h1-g2-runtime-livepublish-ws-wire-e015`  
**Base INT:** `28dcffe0`  
**DenseUint32:** off · **Push:** HOLD until Tip C + Tracy tip-final + ACEITA/GO  

## Delivered (local)

| Item | Detail |
| --- | --- |
| API | `WorldGenerationLivePublishRuntimeWire` + `Options.enabled` default **false** |
| Behavior | `tryApply` / `tryRollback` no-op when disabled; else delegates to `WsInstall` |
| Tests | `WorldGenerationLivePublishRuntimeWireTest.*` |
| Not in tip | WorldServer hook, H4 L5 host, `progress.md`, DenseUint32 |

## Explicitly out

- Tip/push while HOLD  
- Unifying with `materializeServerTileThenInstallLive`  
- Probe CLI replacement for G-LIVE  

## Validation

```
--gtest_filter=WorldGenerationLivePublishRuntimeWireTest.*
```
