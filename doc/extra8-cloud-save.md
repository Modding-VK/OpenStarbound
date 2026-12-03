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
4. **OAuth providers (P0-2b / Q2b=C):** **Google Drive** and **OneDrive** buttons
   inside the Sync Cloud block are **mutually exclusive** (exactly one active).
   Live **public-client + PKCE** browser auth upgrades the O5 mutex UI: identity
   scopes for a non-secret account label, dual isolated refresh slots, silent
   refresh when a slot is valid. Drive/Graph **file API I/O** stays in **P0-2c**.
   Public client IDs stay **outside git** (¬secrets).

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
- Cancel/fail of Browse or browser auth leaves sidecar + peer vendor unchanged (AC-2).
- Unchecking the active provider = sign-out for that slot (UX-AC-4).
- OS OneDrive/Drive sync folders still work **without** browser OAuth (Model E pasta).

## Live PKCE (P0-2b)

1. Place a **gitignored** public-client file next to boot (`opensb-oauth-clients.json`).
   Example shape (placeholder IDs only — never commit real values):

```json
{
  "googleDrive": { "clientId": "YOUR_GOOGLE_PUBLIC_CLIENT_ID.apps.googleusercontent.com" },
  "oneDrive": { "clientId": "YOUR_MS_PUBLIC_CLIENT_ID", "tenant": "consumers" }
}
```

2. Register the loopback redirect `http://127.0.0.1:8765/opensb/oauth` on both
   public clients. Google: Desktop / loopback; Microsoft: public client + that URI.
3. Selecting a provider opens the system browser (DesktopService). After consent,
   drop `opensb-oauth-authcode.json` next to boot (helper / future in-process
   listener):

```json
{
  "provider": "googleDrive",
  "state": "<state from authorize URL>",
  "code": "<authorization code>"
}
```

4. Extras polls the drop file, exchanges code+PKCE verifier, stores refresh in the
   vendor slot, and shows a non-secret email/name label. **Never** log codes,
   verifiers, or tokens.
5. Identity scopes only this tip — Google `openid email profile`; OneDrive
   `openid profile email offline_access User.Read` (**single** `offline_access`,
   TR-9). `drive.file` / `Files.ReadWrite` wait for **P0-2c**.

## Token slots (TR)

- File: `opensb-oauth-slots.json` next to boot — **not** under `storageDirectory`,
  **not** embedded in the sidecar, **not** in git.
- Dual keys `googleDrive` / `oneDrive`; values never logged.
- **TR-1 (interim):** local slots file next to boot is the P0-2b store. Upgrade
  path: OS Keychain / DPAPI (or equivalent) without moving secrets under
  `storageDirectory` or into the sidecar. Documented so later tips can swap the
  backend without changing the dual-key API.
- Silent refresh (TR-2) uses the stored refresh + public client ID; revoked /
  failed refresh prompts cancelable browser re-auth (TR-3).
- Google sign-out best-effort calls the revoke endpoint before deleting the slot;
  OneDrive clears the local slot (Entra refresh-revoke needs extra Graph consent).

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
- `StarCloudOAuthClients` — gitignored public client IDs
- `StarCloudOAuthPkce` — S256 PKCE + identity authorize URLs
- `StarCloudOAuthFlow` — begin / poll drop / silent refresh / revoke+clear
- `UniverseClient` — consume flush; no periodic player-only autosave
- `WorldServerThread::sync` — notify after world commit
- `MainInterface::render` — lower-left indicator
- `ExtrasMenu` + `extras.config` — Sync Cloud UI + mutex providers + Browse… + PKCE
- `ApplicationController::showOpenFolderDialog` / SDL — native folder picker
- `RootLoader` — honor sidecar on boot

## Compatibility

- Save format and multiplayer contracts unchanged.
- DenseUint32 stays OFF.
- CPU fallback / relaunch remount contract unchanged.
- No client IDs / refresh tokens / redirect URIs / auth codes in git.

## Out of scope

- Drive / Graph upload/download / Picker create (**P0-2c**)
- AppFolder / `drive.appdata` as primary save root
- Discord OAuth
- Multiplayer storage barrier packet / 2PC
- DenseUint32
- In-process loopback listener (authcode drop is the interim bridge)
