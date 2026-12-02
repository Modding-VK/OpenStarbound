# Extra 5 — joystick / gamepad play controls (original)

**Branch tip:** `cursor/extra5-joystick-input-83d6`  
**PR base:** `cursor/integration-sector-runtime-7342` (Extras → INT; never `main`)  
**DenseUint32:** OFF  

## Purpose

Make a connected SDL gamepad usable for ordinary play beyond the OSB baseline
left-stick walk: analog aim, R3-gated camera pan (Control equivalent), face /
shoulder binds, trigger fire, hotbar, menu D-pad navigation, Esc close, and a
chat toggle. Implementation is **first-party** for Sector Runtime Extra 5.

## Credits (baseline already in this tree)

Credited OSB baseline only — **no third-party fork code** was copied
(`neonspectra` PR #530, `trevizor`, `oSBM`, etc. were inventory-only; see
project store `internal/extra5-joystick-forks-inventory.md`):

| Piece | Location | Origin |
|---|---|---|
| SDL gamepad open/axis/button events | `source/application/StarMainApplication_sdl.cpp` | OpenStarbound baseline |
| `ControllerAxis` / `ControllerButton` events | `source/core/StarInputEvent.*` | OpenStarbound / Starbound lineage |
| Left-stick → `setMoveVector` + `controllerInput` gate | `source/client/StarClientApplication.*` | OSB “basic controller support” + drift threshold |
| Mod bind system accepting `type: controller` | `source/game/StarInput.*` | OpenStarbound |

## Behaviour

| Control | Behaviour |
|---|---|
| Preference | `controllerInput` / `/gamepad` — **OFF by default** |
| Device gate | SDL `GAMEPAD_ADDED` / `REMOVED` → `ControllerAdded` / `ControllerRemoved`. **Play + HUD Extra only when preference ON and ≥1 pad connected** (`GamepadExtra::active()`). Sem pad → HUD normal. |
| Left stick | Deadzoned move vector (X) + vertical threshold → `moveUp`/`moveDown` (play only) |
| Right stick alone | Deadzoned **aim** offset around player (Y inverted for SDL) |
| Right stick + R3 held | **Camera pan** (Control / `CameraShift` equivalent). Tilt alone does **not** move the camera |
| A / X / B / L3 | Jump / interact / shift / tech1 via `gamepad.binds` (play only) |
| tech2 | D-Pad Up (R3 freed for camera click) |
| Shoulders + LT/RT | Primary/alt fire (triggers use axis threshold) |
| Y / Start | Inventory / escape menu |
| Back | Close top Window/Modal, else toggle Escape (Esc / GuiClose) |
| D-Pad / left stick (menus open) | Navigate **ButtonWidgets + ItemSlotWidgets** on top Window/Modal; A confirms (activates / clicks slot) |
| Keyboard (menus open) | **Arrows** spatial nav · **Tab** / **Shift+Tab** cycle · **Enter** confirm · **Esc** / GuiClose dismiss-top (works **without** pad) |
| D-Pad L/R (play) | Hotbar cycle |
| D-Pad Down (play) | **Chat toggle** (`chat` bind); menus open → D-Pad Down drives menu nav instead |
| Title screen | D-pad/stick + A + Back (when Extra active); keyboard arrows/Tab/Enter/Esc always |
| Unplug | Clears Extra stick/trigger state and gamepad HUD focus → normal HUD |

Tunables (configuration): `controllerDeadzone` (0.20), `controllerAimRange` (8),
`controllerVerticalMoveThreshold` (0.55), `controllerTriggerThreshold` (0.50).

## Files

- `source/game/StarGamepadExtra.{hpp,cpp}` — preference, device set, deadzone, aim/pan, neighbor pick
- `source/core/StarInputEvent.hpp` — `ControllerAddedEvent` / `ControllerRemovedEvent`
- `source/application/StarMainApplication_sdl.cpp` — emit add/remove
- `source/client/StarClientApplication.*` — Extra play + R3 camera + menu wiring; disconnect cleanup
- `source/frontend/StarMainInterface.*` — menu focus / cycle / confirm / close (gamepad + keyboard)
- `source/frontend/StarClientCommandProcessor.*` — `/gamepad`
- `assets/opensb/binds/gamepad.binds` — default controller binds (`cameraClick` = RightStick)
- `source/test/gamepad_extra_test.cpp` — NoAssets unit tests
- `assets/opensb/help.config.patch` — help text

## Compatibility

- Keyboard/mouse play path unchanged when Extra preference is OFF **or** no pad is connected.
- Keyboard **menu** navigation (arrows/Tab/Enter/Esc) works whenever a Window/Modal is open, independent of pad/preference.
- Existing `controllerInput` config is the preference key (same as baseline).
- Binds are remappable through the OpenSB Mod Binds UI (`gamepad` category).
- No DenseUint32 / GPU / regional-runtime changes.

## Validation

- Unit: `gamepad_extra` (NoAssets) — preference/device gate, deadzone, aim/pan Y invert, neighbor pick.
- Manual: Desktop with a gamepad — `/gamepad`, plug/unplug, walk, aim, R3+stick camera, menus, Esc; unplug restores normal HUD.
