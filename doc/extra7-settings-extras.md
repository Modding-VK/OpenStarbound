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
- Inside Extras: **Diagnostics** button opens `ExplorationProfilingMenu`
  (same lazy pane as before via `OptionsMenu::displayDiagnostics`).
- Lazy modal (`PaneLayer::ModalWindow`).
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
| `opensbOverwriteTitleLogo` | `true` | Overwrite title logo (OpenStarbound) | Extra 6; title logo applies after **relaunch** / asset reload — see `doc/extra6-title-logo-overwrite.md`. Extra 7 only get/set; does **not** edit `title.config.patch.lua`. |
| `controllerInput` | `true` (missing key) | Gamepad Extra (HybridDeck) | Extra 5; Options→Extras primary toggle via `GamepadExtra::setEnabled` (Off ↔ HybridDeck). `/gamepad` chat alias. |
| `opensbChatCommandAutocomplete` | `true` | Chat command autocomplete (Tab) | Extra 3; OFF disables Tab `/` autocomplete (`Chat::tryAutocompleteCommand` returns empty). Privilege filter unchanged when ON. |
| `opensbShowSaveIndicator` | `true` | Show Saving indicator | Extra 8 U1 HUD text during C1 flush; immediate bool (same pattern as chat AC). |
| `opensbSyncCloud` / path / provider / accountLabel | `false` / `""` / `""` / `""` | Sync Cloud (Extra 8) | See `doc/extra8-cloud-save.md`. Sidecar + **Browse…** + mutex **Google Drive \| OneDrive** (Q2b=C) + live PKCE; relaunch. Player guide: `doc/extra8-sync-cloud-player-guide.md`. |

## Reset Extras defaults

Confirm dialog (Cancel / Confirm) restores **only** the allowlist above:

- `opensbOverwriteTitleLogo` → `true`
- `controllerInput` → `true` (HybridDeck preference on — Extra 5 default)
- `opensbChatCommandAutocomplete` → `true`
- `opensbShowSaveIndicator` → `true`
- `opensbSyncCloud` → `false`, path `""`, provider/accountLabel cleared, sidecar + OAuth slots cleared

Does **not** reset Keybindings, Programs, or unrelated config.

## Implementation

- `source/frontend/StarExtrasMenu.{hpp,cpp}` — Diagnostics callback into OptionsMenu
- `assets/opensb/interface/opensb/extras/extras.config` — `showDiagnostics`
- `assets/opensb/interface/optionsmenu/optionsmenu.config.patch` — `showExtras` @ Diagnostics slot; `showDiagnostics` null
- `OptionsMenu::displayExtras` / `displayDiagnostics` + Agent child wiring (TitleScreen / MainInterface)
- Runtime gate: `StarChat::tryAutocompleteCommand` reads `opensbChatCommandAutocomplete`

## Out of scope (this tip)

- Glyph / pad indicator (P9 PARK)
- Copying fork UI or FU art
