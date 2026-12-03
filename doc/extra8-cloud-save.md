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
   refuses missing/non-writable folders.
4. **OAuth providers (P0-2 / Q2b=C):** **Google Drive** and **OneDrive** buttons
   inside the Sync Cloud block are **mutually exclusive** (exactly one active).
   Stack **O5** this tip: provider identity + Model E folder path. Dual refresh
   slots (`opensb-oauth-slots.json`) stay isolated; live PKCE browser OAuth /
   public client IDs remain **outside git** (¬secrets).

## Config keys

| Key | Default | Notes |
| --- | --- | --- |
| `opensbShowSaveIndicator` | `true` | HUD "Saving..." during C1 flush |
| `opensbSyncCloud` | `false` | Mirror of sidecar enabled flag |
| `opensbSyncCloudPath` | `""` | Mirror of sidecar path |
| `opensbSyncCloudProvider` | `""` | `googleDrive` \| `oneDrive` \| empty |
| `opensbSyncCloudAccountLabel` | `""` | Non-secret account label for **active** vendor only |

## Sidecar

`opensb-cloud-storage.json` (CWD / next to boot):

```json
{
  "enabled": true,
  "path": "D:/OneDrive/OpenStarboundStorage",
  "provider": "oneDrive",
  "accountLabel": "OneDrive (folder sync)"
}
```

## Provider mutex (P0-2 / Q2b=C)

- Controls live **only** in the Sync Cloud block: `[Google Drive]` · `[OneDrive]`.
- Enabling one clears the other and **revokes** the peer token slot (TR-7 / O-MX*).
- Sync Cloud OFF disables both buttons and clears the **active** refresh slot (TR-4).
- Cancel/fail of Browse leaves sidecar + provider selection unchanged.
- Unchecking the active provider = sign-out for that slot (UX-AC-4).
- OS OneDrive/Drive sync folders still work **without** browser OAuth (Model E pasta).

## Token slots (TR)

- File: `opensb-oauth-slots.json` next to boot — **not** under `storageDirectory`,
  **not** embedded in the sidecar, **not** in git.
- Dual keys `googleDrive` / `oneDrive`; values never logged.
- Live browser OAuth + PKCE public-client registration: deferred (no secrets in repo).

## Folder picker (P0-3 / Stack A)

- **Browse…** opens a native OS folder dialog (`SDL_ShowOpenFolderDialog`).
- Cancel leaves the staged path unchanged; OK fills the textbox only.
- User must still **Apply** (relaunch remount) — no mid-world remount.
- Path free-text remains; Browse + path edit + provider buttons disable while Sync Cloud is OFF.
- Writability probe before Apply (`CloudStorageConfig::probeWritableDirectory`).

## Implementation

- `StarConsistentStorage` — world→player barrier flag + indicator
- `StarCloudStorageConfig` — sidecar load/save + provider/accountLabel + detect + probe
- `StarCloudOAuthTokens` — dual isolated refresh slots
- `UniverseClient` — consume flush; no periodic player-only autosave
- `WorldServerThread::sync` — notify after world commit
- `MainInterface::render` — lower-left indicator
- `ExtrasMenu` + `extras.config` — Sync Cloud UI + mutex providers + Browse…
- `ApplicationController::showOpenFolderDialog` / SDL — native folder picker
- `RootLoader` — honor sidecar on boot

## Compatibility

- Save format and multiplayer contracts unchanged.
- DenseUint32 stays OFF.
- CPU fallback / relaunch remount contract unchanged.
- No client IDs / refresh tokens / redirect URIs in git.

## Out of scope

- Live browser OAuth / Graph / Drive API I/O (O4) until public clients exist outside git
- AppFolder / `drive.appdata` as primary save root
- Discord OAuth
- Multiplayer storage barrier packet / 2PC
- DenseUint32
