# Extra 7 — Settings Extras menu

## Purpose

Adds an **Extras** child under Options for first-party Extra toggles without
crowding the root Options pane. Glyphs / pad indicators remain parked (P9).

## UI

- Options → **Extras** (TOOLS, next to Diagnostics)
- Lazy modal (`PaneLayer::ModalWindow`), same pattern as Diagnostics
- Agent UI name: `ExtrasMenu`

## Keys (allowlist)

| Key | Default | UI | Notes |
| --- | --- | --- | --- |
| `opensbOverwriteTitleLogo` | `true` | Overwrite title logo (OpenStarbound) | Extra 6; title logo applies after **relaunch** / asset reload — see `doc/extra6-title-logo-overwrite.md`. Extra 7 only get/set; does **not** edit `title.config.patch.lua`. |
| `controllerInput` | `false` | Gamepad Extra (HybridDeck) | Extra 5; toggles via `GamepadExtra::setEnabled` (Off ↔ HybridDeck). |
| `opensbChatCommandAutocomplete` | `true` | Chat command autocomplete (Tab) | Extra 3; OFF disables Tab `/` autocomplete (`Chat::tryAutocompleteCommand` returns empty). Privilege filter unchanged when ON. |
| `opensbSyncCloud` / path | `false` / `""` | Sync Cloud (Extra 8) | See `doc/extra8-cloud-save.md`. Sidecar `opensb-cloud-storage.json`; relaunch. Save-indicator Options toggle remains **parked**. |

## Reset Extras defaults

Confirm dialog (Cancel / Confirm) restores **only** the allowlist above:

- `opensbOverwriteTitleLogo` → `true`
- `controllerInput` → `false` (HybridDeck off)
- `opensbChatCommandAutocomplete` → `true`
- `opensbSyncCloud` → `false`, path `""`, sidecar cleared

Does **not** reset Keybindings, Programs, or unrelated config.

## Implementation

- `source/frontend/StarExtrasMenu.{hpp,cpp}`
- `assets/opensb/interface/opensb/extras/extras.config`
- `assets/opensb/interface/optionsmenu/optionsmenu.config.patch` — `showExtras`
- `OptionsMenu::displayExtras` + Agent child wiring (TitleScreen / MainInterface)
- Runtime gate: `StarChat::tryAutocompleteCommand` reads `opensbChatCommandAutocomplete`

## Out of scope (this tip)

- Keybindings 2-tab Controller surface (E7-K)
- Glyph / pad indicator (P9 PARK)
- Save-indicator Options checkbox (E8-P0-U2 parked)
- Copying fork UI or FU art
