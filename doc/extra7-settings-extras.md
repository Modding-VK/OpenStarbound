# Extra 7 — Settings Extras menu

## Purpose

Adds an **Extras** child under Options for first-party Extra toggles without
crowding the root Options pane. Glyphs / pad indicators remain parked (P9).

**Game Binds** (`KeybindingsMenu`) exposes top tabs **Keyboard | Controller**.
Prefer **Game Binds → Controller** for Extra 5 / HybridDeck pad binds; **Mod Binds**
still lists category `gamepad` (dual-path, Q7).

## UI

- Options → **Extras** occupies the former TOOLS **Diagnostics** slot
  (`[133, 185]` duo button). Root Options no longer shows Diagnostics.
- Inside Extras: three tabs in the Control Options model (`tabSet`, same
  category art as Game Binds): **THREAD** | **CLOUD** | **OTHER**.
- **THREAD** holds OpenStarbound / sector-runtime `worldThreading` keys.
  Boolean gates use checkboxes. Keys with more than two values use a button
  that opens a selectable list beside the button, the same model as
  `performanceMode`. The stored values are unchanged.
- **CLOUD** holds only Sync Cloud / Cloud Storage.
- **OTHER** holds the previous Extra checkboxes plus **Diagnostics**, which
  opens `ExplorationProfilingMenu` (same lazy pane as before via
  `OptionsMenu::displayDiagnostics`).
- Lazy modal (`PaneLayer::ModalWindow`). Options is hidden while Extras is open
  and comes back when Extras closes.
- Agent UI: `ExtrasMenu` · `ExplorationProfilingMenu` / `Diagnostics` still
  openable directly (Agent path unchanged).
- OT-327: Options volume rows realigned (Tunes/Music/Sound above Graphics /
  Binds); Extras Sync Cloud widgets stay Extra8 IDs/callbacks but occupy one
  vertical band so Diagnostics / Reset defaults / Back do not clip.
- OT-406: Sync Cloud / Diagnostics / Reset action buttons use
  `nineSliceBorder` + explicit `size` so PT/EN captions are not scissored;
  `ButtonWidget` 9-slice draw honors widget `size()` (config), not only the
  native `/interface/button.png` texel bounds.

Cite layout Extra7 #173: Extras pane + TOOLS patch; this tip only relocates
the Options TOOLS buttons and nests Diagnostics under Extras.

## Keys (allowlist)

| Key | Default | UI | Notes |
| --- | --- | --- | --- |
| `opensbOverwriteTitleLogo` | `true` | OTHER · Overwrite title logo (OpenStarbound) | Extra 6; title logo applies after **relaunch** / asset reload — see `doc/extra6-title-logo-overwrite.md`. Extra 7 only get/set; does **not** edit `title.config.patch.lua`. |
| `controllerInput` | `true` (missing key) | OTHER · Gamepad Extra (HybridDeck) | Extra 5; Options→Extras primary toggle via `GamepadExtra::setEnabled` (Off ↔ HybridDeck). `/gamepad` chat alias. |
| `opensbChatCommandAutocomplete` | `true` | OTHER · Chat command autocomplete (Tab) | Extra 3; OFF disables Tab `/` autocomplete (`Chat::tryAutocompleteCommand` returns empty). Privilege filter unchanged when ON. |
| `opensbShowSaveIndicator` | `true` | OTHER · Show Saving indicator | Extra 8 U1 HUD text during C1 flush; immediate bool (same pattern as chat AC). |
| `opensbSyncCloud` / path / provider / accountLabel | `false` / `""` / `""` / `""` | CLOUD · Sync Cloud (Extra 8) | See `doc/extra8-cloud-save.md`. Sidecar + **Browse…** + mutex **Google Drive \| OneDrive** (Q2b=C) + live PKCE; relaunch. Player guide: `doc/extra8-sync-cloud-player-guide.md`. |
| `worldThreading.performanceMode` | `legacy` | THREAD · list `legacy` / `adaptive` / `aggressive` / `dynamic`; the button shows the same caption as the list | Written immediately. Sector worker pool is process-static, so the new mode applies after **relaunch**. |
| `worldThreading.sectorWorkers` | `0` | THREAD · list `0`…`32` | `0` keeps automatic workers when `performanceMode` is adaptive/aggressive/dynamic. Pool applies after **relaunch**. |
| `worldThreading.regionalSim` | `on` | THREAD · list `off` / `shadow` / `on` | Re-read each `WorldServer` tick. |
| `worldThreading.npcShadowWorkers` | `0` | THREAD · list `0` / `1` / `2` | NPC shadow pool is process-static; applies after **relaunch**. |
| `worldThreading.wiringAdmission` | `true` | THREAD · checkbox | Re-read each world tick. |
| `worldThreading.wiringRegionStepHandoff` | `true` | THREAD · checkbox | Re-read each world tick. |
| `worldThreading.wiringRegionStepAsyncBarrier` | `true` | THREAD · checkbox | Re-read each world tick. |
| `worldThreading.wiringOwnerPhaseAB` | `true` | THREAD · checkbox | Re-read each world tick. |
| `worldThreading.wiringResidualSectorOwned` | `true` | THREAD · checkbox | Re-read each world tick. |
| `worldThreading.regionShadow` | `false` | THREAD · checkbox | Read in `WorldServer` construction; applies after **relaunch** / world reload. |
| `worldThreading.regionOwnerThreadMetrics` | `false` | THREAD · checkbox | Re-read live. |

DenseUint32 stays OFF and has no Extras control. Generation preview knobs stay
config-file only.

## Reset Extras defaults

Confirm dialog (Cancel / Confirm) restores **only** the allowlist above:

- `opensbOverwriteTitleLogo` → `true`
- `controllerInput` → `true` (HybridDeck preference on — Extra 5 default)
- `opensbChatCommandAutocomplete` → `true`
- `opensbShowSaveIndicator` → `true`
- `opensbSyncCloud` → `false`, path `""`, provider/accountLabel cleared, sidecar + OAuth slots cleared
- `worldThreading` Extra keys → packaged defaults (`performanceMode` `legacy`, `sectorWorkers` `0`, `regionalSim` `on`, wiring gates `true`, `regionShadow` / `regionOwnerThreadMetrics` `false`, `npcShadowWorkers` `0`)

Does **not** reset Keybindings, Programs, DenseUint32, or unrelated config.

## Implementation

- `source/frontend/StarExtrasMenu.{hpp,cpp}` — Diagnostics callback into OptionsMenu; selectable list beside each multi-value threading key
- `source/frontend/StarWorldThreadingExtras.hpp` — merge helpers that keep sibling `worldThreading` keys
- `assets/opensb/interface/opensb/extras/extras.config` — three tabs and the `performanceMode` list
- `assets/opensb/interface/optionsmenu/optionsmenu.config.patch` — `showExtras` @ Diagnostics slot; `showDiagnostics` null
- `OptionsMenu::displayExtras` / `displayDiagnostics` + Agent child wiring (TitleScreen / MainInterface)
- Runtime gate: `StarChat::tryAutocompleteCommand` reads `opensbChatCommandAutocomplete`
- Runtime honor: `WorldServer` / `WorldGeneration` / `StarNpcPathShadow` / wiring gates read `worldThreading`

## Out of scope (this tip)

- Glyph / pad indicator (P9 PARK)
- Copying fork UI or FU art
- Native packed.pak dropdown art
