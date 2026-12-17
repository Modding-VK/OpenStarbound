# Sector wire destroy disconnect (OT-527)

**Branch:** `cursor/itd-ghost-wire-break-2d20`  
**Base tip:** `cursor/integration-sector-runtime-7342` `@c962556f`  
**Date:** 2026-12-17

## Objective

Breaking an ITD (or any WireEntity Object) left a **visual + logical orphan wire**
on the surviving peer (Terramart), under sector-owned wiring.

## Root cause

Legacy cleanup of dead peers lived only in `WireProcessor::loadNetwork`: when
`doLoad` fails for a connection tile, it calls `removeNodeConnection` on the
surviving entity. `WorldServer::removeEntity` never cleared reciprocal links.

With `wiringOwnerPhaseAB` + handoff, admitted Objects are excluded via
`processExcluding(sectorOwnedSkip)`. Those entities **never** enter
`loadNetwork`, so peer connections survive destroy. `WirePane` draws from the
surviving peer's connection list even when the remote tile has no WireEntity →
ghost line to the old ITD position.

`wiringPhaseApply` (default false) would also skip `removeNodeConnection` in
`process()`, but the live plate path is F4 exclude, not phaseApply.

## Fix

After `destroy()` on `andDie=true`, `WorldServer::removeEntity` calls
`disconnectWirePeersOnDestroy` (`StarWireDestroyDisconnect.hpp`) to remove the
reciprocal connection on every peer listed by the dying entity.

- **Only `andDie`:** unload/despawn must keep wiring for reload.
- Dying entity's own connection list is left intact (about to uninit).
- Net deltas on peers clear the client visual.

## Compatibility

- Mode off / residual WireProcessor: redundant with eventual `loadNetwork`
  cleanup; still correct (idempotent remove).
- Sector-owned: restores parity with legacy orphan cleanup without re-entering
  WireProcessor for admitted networks.
- No change to IntentHop BreakObject scheduling; destroy path is still
  `shouldDestroy` → `removeEntity(id, true)`.

## Validation

- Unit: `sector_wire_destroy_disconnect` (NoAssets) — peer input/output clear,
  missing peer no-op.
- LIVE Desktop: break ITD wired to Terramart → wire line gone; optional cold
  reval after tipFIRE absorb.

## Limitations

- Client-only prediction does not clear peers before server delta (brief ghost
  possible until peer net update).
- Does not scrub connections that point at the dying tile from entities **not**
  listed in the dying entity's connection lists (asymmetric / corrupted saves).
