# Extra 8 — consistent save + Sync Cloud (Model E)

**Player guide:** [`doc/extra8-sync-cloud-player-guide.md`](extra8-sync-cloud-player-guide.md)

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
   Live **public-client + PKCE** browser auth: identity + **files** scopes
   (`drive.file` / `Files.ReadWrite`, AC-7), dual isolated refresh slots, silent
   refresh when a slot is valid. Public client IDs stay **outside git** (¬secrets).
5. **Drive / Graph file I/O (P0-2c / O4 + H0):** **Link…** ensures a
   **user-visible** vendor folder for the active mutex vendor, stores non-secret
   `remoteFolderId` / `remoteFolderUrl` / `remoteFolderName` in the sidecar, and
   may write a tiny probe object. Hybrid **H0** = API links/writes align with the
   already-remounted OS sync pasta (Browse path) — **¬** mid-world remount ·
   **¬** AppFolder / `drive.appdata` / Graph `approot` as primary.

## Config keys

| Key | Default | Notes |
| --- | --- | --- |
| `opensbShowSaveIndicator` | `true` | HUD "Saving..." during C1 flush |
| `opensbSyncCloud` | `false` | Mirror of sidecar enabled flag |
| `opensbSyncCloudPath` | `""` | Mirror of sidecar path |
| `opensbSyncCloudProvider` | `""` | `googleDrive` \| `oneDrive` \| empty |
| `opensbSyncCloudAccountLabel` | `""` | Non-secret account label for **active** vendor only |
| `opensbSyncCloudRemoteFolderId` | `""` | Non-secret Drive/Graph folder id (staged) |
| `opensbSyncCloudRemoteFolderUrl` | `""` | Non-secret web URL |
| `opensbSyncCloudRemoteFolderName` | `""` | Non-secret folder display name |
| `opensbSyncCloudRemoteFolderLinkedPath` | `""` | Path the link was created for (stale detect) |

## Sidecar

`opensb-cloud-storage.json` (CWD / next to boot):

```json
{
  "enabled": true,
  "path": "D:/OneDrive/OpenStarboundStorage",
  "provider": "oneDrive",
  "accountLabel": "user@example.com",
  "remoteFolderId": "<non-secret driveItem or file id>",
  "remoteFolderUrl": "https://…",
  "remoteFolderName": "OpenStarboundStorage",
  "remoteFolderLinkedPath": "D:/OneDrive/OpenStarboundStorage"
}
```

## Provider mutex (P0-2 / Q2b=C)

- Controls live **only** in the Sync Cloud block: `[Google Drive]` · `[OneDrive]`.
- Enabling one clears the other and **revokes** the peer token slot (TR-7 / O-MX*).
- Sync Cloud OFF disables both buttons, **stops API calls**, and clears the
  **active** refresh slot (TR-4).
- Cancel/fail of Browse, Link, or browser auth leaves sidecar + peer vendor
  unchanged (AC-2).
- Unchecking the active provider = sign-out for that slot (UX-AC-4).
- OS OneDrive/Drive sync folders still work **without** browser OAuth (Model E pasta).

## Live PKCE (P0-2b → P0-2c scopes)

### App-owned Client ID (OT-408 / draw.io UX)

Players must **not** hand-edit OAuth clients. Tip-final / installer embeds a
**public** Desktop Client ID (PKCE; **no** client secret in the binary) via
GitHub Actions secret `OPENSB_OAUTH_GOOGLE_CLIENT_ID` →
`scripts/ci/windows/write-oauth-clients.ps1` writes gitignored
`opensb-oauth-clients.json` into `dist/` (All-DevOnly) and `*/win/` (Client /
Inno). After ADOPT, Sync Cloud ON → **Google Drive** → browser → Allow →
**Link…** → Apply → relaunch.

Optional OneDrive: `OPENSB_OAUTH_ONEDRIVE_CLIENT_ID` (+ optional
`OPENSB_OAUTH_ONEDRIVE_TENANT`, default `consumers`). Missing secrets → skip
file (Browse-only folder sync still works). Never log Client ID values in CI.

Placeholder shape for local/docs only (`opensb-oauth-clients.example.json` —
never commit real IDs):

```json
{
  "googleDrive": { "clientId": "YOUR_GOOGLE_PUBLIC_CLIENT_ID.apps.googleusercontent.com" },
  "oneDrive": { "clientId": "YOUR_MS_PUBLIC_CLIENT_ID", "tenant": "consumers" }
}
```

1. Place a **gitignored** public-client file next to boot (`opensb-oauth-clients.json`)
   — tip/installer path above, or manual copy from the example for dev only.

2. Register the loopback redirect `http://127.0.0.1:8765/opensb/oauth` on both
   public clients. Google: Desktop / loopback; Microsoft: public client + that URI.
3. Selecting a provider opens the system browser (DesktopService) and starts an
   in-process loopback listener on `127.0.0.1:8765/opensb/oauth` (memory-first
   capture of `{code,state}`). DesktopService is present even when Steam does not
   start. The opener receives the complete authorize URL (`ShellExecuteW` on
   Windows, `SDL_OpenURL` elsewhere) so query parameters after the first `&`
   stay intact. If bind fails, the gitignored drop fallback still
   works — place `opensb-oauth-authcode.json` next to boot:

```json
{
  "provider": "googleDrive",
  "state": "<state from authorize URL>",
  "code": "<authorization code>"
}
```

4. Extras polls **memory → drop → wait**, exchanges code+PKCE verifier, stores
   refresh in the vendor slot, and shows a non-secret email/name label. **Never**
   log codes, verifiers, or tokens.
5. **TR-8 / AC-7 scopes (single consent set):** Google
   `openid email profile` + `drive.file`; OneDrive
   `openid profile email offline_access User.Read Files.ReadWrite`
   (**single** `offline_access`, TR-9). Identity-only slots from P0-2b need one
   cancelable re-auth when **Link…** hits 401/403.

## Token slots (TR)

- File: `opensb-oauth-slots.json` next to boot — **not** under `storageDirectory`,
  **not** embedded in the sidecar, **not** in git.
- Dual keys `googleDrive` / `oneDrive`; values never logged.
- **TR-1 (interim):** local slots file next to boot is the P0 store. Upgrade
  path: OS Keychain / DPAPI (or equivalent) without moving secrets under
  `storageDirectory` or into the sidecar.
- Silent refresh (TR-2) / `CloudOAuthFlow::accessToken` feeds Drive/Graph Bearer
  headers; revoked / failed refresh prompts cancelable browser re-auth (TR-3).
- Google sign-out best-effort calls the revoke endpoint before deleting the slot;
  OneDrive clears the local slot (Entra refresh-revoke needs extra Graph consent).

## Drive / Graph I/O (P0-2c · O4 · H0)

- **O4:** both vendor API clients ship; **only the active mutex vendor** may call
  live APIs (`CloudRemoteFs`). Peer stays idle (UX-AC-MX).
- **H0:** `Link…` creates/finds a **user-visible** folder (basename of Browse path
  or `OpenStarboundStorage`) and stores non-secret ids in the sidecar. Primary
  save root remains the OS sync pasta remounted at relaunch — API does **not**
  replace `storageDirectory` mid-world.
- Google: Drive v3 list/create/multipart probe under `drive.file`.
- OneDrive: Graph root children create/upload under `Files.ReadWrite` · ¬`approot`.
- Sync OFF / Reset → `CloudRemoteFs::parkAll` + no further API (TR-4).
- Desktop dry O-API-1…7: HOLD until Desktop ONLINE (desk dry not run in this tip).

## Folder picker (P0-3 / Stack A)

- **Browse…** opens a native OS folder dialog (`SDL_ShowOpenFolderDialog`).
- Cancel leaves the staged path unchanged; OK fills the textbox only.
- User must still **Apply** (relaunch remount) — no mid-world remount.
- Path free-text remains; Browse + Link + path edit + provider buttons disable while Sync Cloud is OFF.
- Writability probe before Apply (`CloudStorageConfig::probeWritableDirectory`).

## Apply / guards polish (P0-6′)

- Empty path + Sync ON → Apply refuses with status; **¬** sidecar write.
- Missing / non-writable folder → probe refuse; sidecar unchanged (AC-2).
- Path wipe or Browse replace → clears staged `remoteFolder*` (+ linked-path);
  user must **re-Link** before Apply keeps cloud ids.
- Apply / Link disabled while Browse dialog or PKCE pending (race-safe).
- Status label band nudged above Diagnostics so Link/Apply messages stay readable.

## Detect-existing UX (P0-4+)

- Pre-Apply Extras status reuses `CloudStorageConfig::detectExistingSave`
  (`player/*.player` ∨ `universe/universe.dat`) on Browse success and path-edit
  when Sync ON; ambiguous non-marker folders stay silent-as-new.
- Compose with stale Link: existing+hadLink → re-Link then Apply.
- Post-Apply wording unchanged (`Saved — existing…` / `Saved — new folder…`).
- Probe/busy/empty-path messages still take precedence (P0-6′).

## Conflict + integrity (E8-SCI)

- Extras **Checar sync…** (Sync ON + linked vendor folder): download cloud save
  markers (`player/*.player`, `universe/universe.dat`) into a **temp** directory
  outside live `storageDirectory`, compare fingerprints vs local, then:
  - **Usar local** — upload local markers · overwrite cloud · delete temp
  - **Usar nuvem** — copy temp markers over local · delete temp
  - **Ignorar nuvem por agora** — delete temp · local unchanged · continue as
    before the sync check (¬sidecar mutate · ¬cloud write)
- Same download/compare doubles as **cloud save integrity** test; corrupt/empty
  download → ¬auto-clobber local (Continuar com o local ≈ Ignore).
- Download fail → ¬mutate local/cloud · cleanup partial temp.
- Sync OFF / missing Link → skip. ¬secrets in status/logs.

## Implementation

- `StarConsistentStorage` — world→player barrier flag + indicator
- `StarCloudStorageConfig` — sidecar load/save + provider/accountLabel + remoteFolder* + detect + probe
- `StarCloudOAuthTokens` — dual isolated refresh slots
- `StarCloudOAuthClients` — gitignored public client IDs
- `StarCloudOAuthPkce` — S256 PKCE + identity+files authorize URLs
- `StarCloudOAuthFlow` — begin / poll drop / silent refresh / accessToken / revoke+clear
- `StarCloudDriveApi` / `StarCloudGraphApi` / `StarCloudRemoteFs` — active-vendor file I/O + SCI list/upload markers
- `StarCloudSyncIntegrity` — download→temp→compare→Local/Cloud/Ignore
- `UniverseClient` — consume flush; no periodic player-only autosave
- `WorldServerThread::sync` — notify after world commit
- `MainInterface::render` — lower-left indicator
- `ExtrasMenu` + `extras.config` — Sync Cloud UI + mutex + Browse… + Link… + PKCE
- `ApplicationController::showOpenFolderDialog` / SDL — native folder picker
- `RootLoader` — honor sidecar on boot

## Compatibility

- Save format and multiplayer contracts unchanged.
- DenseUint32 stays OFF.
- CPU fallback / relaunch remount contract unchanged.
- No client IDs / refresh tokens / redirect URIs / auth codes in git.

## Out of scope

- Google Picker FP-7 (optional later ORDER)
- AppFolder / `drive.appdata` / `approot` as primary save root
- Hybrid H1/H2 (H0 only)
- Discord OAuth
- Multiplayer storage barrier packet / 2PC
- DenseUint32
- TR-1 Keychain/DPAPI upgrade
