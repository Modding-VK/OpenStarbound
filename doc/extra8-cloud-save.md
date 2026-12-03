# Extra 8 — consistent save + Sync Cloud (Model E)

## Purpose

1. **Anti-dupe checkpoints (C1):** mid-session player `.player` flush follows the
   **world sync clock** (`WorldServerThread::sync`), not
   `client.config:storageTriggerInterval`. Order: world commit → then
   `PlayerStorage::savePlayer`.
2. **UX (U1):** non-modal **"Saving..."** text at the **lower-left** HUD while
   that flush runs (`opensbShowSaveIndicator`, default `true`). Toggle in Options
   → Extras (**Show Saving indicator**, Extra 7 wire E8-P0-U2).
3. **Sync Cloud (Model E, P0):** Options → Extras → **Sync Cloud** + folder path
   (free-text + **Browse…** OS folder picker). Writes `opensb-cloud-storage.json`
   next to `sbinit`; **relaunch** required. `RootLoader` retargets
   `storageDirectory` and logs whether an existing save was detected. Apply
   refuses missing/non-writable folders. Full Google Drive / OneDrive OAuth
   account pickers remain future work (await Focus Q2b).

## Config keys

| Key | Default | Notes |
| --- | --- | --- |
| `opensbShowSaveIndicator` | `true` | HUD "Saving..." during C1 flush |
| `opensbSyncCloud` | `false` | Mirror of sidecar enabled flag |
| `opensbSyncCloudPath` | `""` | Mirror of sidecar path |

## Sidecar

`opensb-cloud-storage.json` (CWD / next to boot):

```json
{ "enabled": true, "path": "D:/OneDrive/OpenStarboundStorage" }
```

## Folder picker (P0-3 / Stack A)

- **Browse…** opens a native OS folder dialog (`SDL_ShowOpenFolderDialog`).
- Cancel leaves the staged path unchanged; OK fills the textbox only.
- User must still **Apply** (relaunch remount) — no mid-world remount.
- Path free-text remains; Browse + path edit disable while Sync Cloud is OFF.
- Writability probe before Apply (`CloudStorageConfig::probeWritableDirectory`).
- OS OneDrive/Drive sync folders work **without** OAuth (Model E pasta).

## Implementation

- `StarConsistentStorage` — world→player barrier flag + indicator
- `StarCloudStorageConfig` — sidecar load/save + detect existing + writability probe
- `UniverseClient` — consume flush; no periodic player-only autosave
- `WorldServerThread::sync` — notify after world commit
- `MainInterface::render` — lower-left indicator
- `ExtrasMenu` + `extras.config` — Sync Cloud UI + Browse… (+ save-indicator via Extra 7)
- `ApplicationController::showOpenFolderDialog` / SDL — native folder picker
- `RootLoader` — honor sidecar on boot

## Compatibility

- Save format and multiplayer contracts unchanged.
- DenseUint32 stays OFF.
- CPU fallback / relaunch remount contract unchanged.
- OAuth / API cloud I/O not introduced in this tip.

## Out of scope

- OAuth Google Drive / OneDrive in-engine (P0-2; needs Focus Q2b)
- Multiplayer storage barrier packet / 2PC
- DenseUint32
