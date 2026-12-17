# Wiring P1 libs — Etapa 3 + 3b + heat 13

**Date:** 2026-12-08  
**Branch:** `cursor/wiring-etapa3-3b-heat13-bbcc`  
**Base tip:** `cursor/integration-sector-runtime-7342` @ `9a4577ba`  
**Worker:** A3 (Focus OT-431)

## Objective

Deliver exclusive-path P1 libraries for:

1. Etapa 3 — `StarSectorWireBorder` (`decide`, interest TTL helpers; ¬W-st)
2. Etapa 3b — `StarSectorWirePeer` (`indexEntities`, `fill`; ¬Object / ¬atTile)
3. Etapa 13 — `noteSectorPhase` / `SectorPhaseKind` on `StarSectorHeatMapExtra` (¬WorldServer)

## Configuration observed

- Cap KEEP · DenseUint32 OFF · ¬dep FU
- `WiringBorderInterestDefault = false`
- Heat map `enabled` default unchanged (OFF)
- W-st / W-wp / WorldServer / Object / WireProcessor **not** edited

## Files

| Path | Role |
| --- | --- |
| `source/game/StarSectorWireBorder.{hpp,cpp}` | Border policy |
| `source/game/StarSectorWirePeer.{hpp,cpp}` | Peer index/fill |
| `source/game/StarSectorHeatMapExtra.{hpp,cpp}` | Phase kinds API |
| `source/test/sector_wire_border_test.cpp` | B1–B5 + TTL double |
| `source/test/sector_wire_peer_test.cpp` | P1–P6 |
| `source/test/sector_heat_wire_test.cpp` | H1–H5 |
| `source/game/CMakeLists.txt` / `source/test/CMakeLists.txt` | Targets |

## SectorIndex / WirePeerSlot note

`StarSectorWirePublish.hpp` (A2, PR #276) owns `SectorIndex` and `WirePeerSlot`. Border/peer use `__has_include` and, when absent, mirror the frozen contract (same layout/ops as A2). Prefer merge order **#276 then this PR** (or stack on #276). After both land, compile takes the publish header path — no dual type.

## Validation

| Check | Result |
| --- | --- |
| `cl /Zs` syntax on border / peer / heat cpp | PASS (MSVC 14.51) |
| `cl /Zs` on three NoAssets test translation units | PASS |
| Linked NoAssets executables | **Not run** — no local `build/` / vcpkg on this host |
| `rg` `fu_` / `isn_` / `network_router` in lib+test | empty (comments only for `loadSector` acceptance) |
| Diff touches WorldServer / WireProcessor / Object / WorldStorage | no |

## Compatibility

- Mode off unchanged: libs are not called from runtime yet.
- Heat cell gains `phaseSeconds[5]`; overlay still uses cpuTick/queueLoad.
- Ticket / phase call sites wait for W-st / W-ws-4 / driver windows (A1).

## Next

1. CI NoAssets for `sector_wire_border`, `sector_wire_peer`, `sector_heat_wire` (+ existing heat map).
2. PR → INT when green.
3. W-st only after A1 opens that window.
