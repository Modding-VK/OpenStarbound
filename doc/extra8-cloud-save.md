# Extra 8 — consistent save + Sync Cloud (Model E)

## Purpose

1. **Anti-dupe checkpoints (C1):** mid-session player `.player` flush follows the
   **world sync clock** (`WorldServerThread::sync`), not
   `client.config:storageTriggerInterval`. Order: world commit → then
   `PlayerStorage::savePlayer`.
2. **UX (U1):** non-modal **"Saving..."** text at the **lower-left** HUD while
   that flush runs (`opensbShowSaveIndicator`, default `true`). Toggle in Options
   → Extras (**Show Saving indicator**, Extra 7 wire E8-P0-U2).
3. **Sync Cloud (Model E, P0):** Options → Extras → **Sync Cloud** + folder path.
   Writes `opensb-cloud-storage.json` next to `sbinit`; **relaunch** required.
   `RootLoader` retargets `storageDirectory` and logs whether an existing save was
   detected. Full Google Drive / OneDrive OAuth account pickers remain future work.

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

## Implementation

- `StarConsistentStorage` — world→player barrier flag + indicator
- `StarCloudStorageConfig` — sidecar load/save + detect existing
- `UniverseClient` — consume flush; no periodic player-only autosave
- `WorldServerThread::sync` — notify after world commit
- `MainInterface::render` — lower-left indicator
- `ExtrasMenu` + `extras.config` — Sync Cloud UI + save-indicator checkbox
- `RootLoader` — honor sidecar on boot

## Out of scope

- OAuth Google Drive / OneDrive in-engine
- Multiplayer storage barrier packet / 2PC
- DenseUint32
