# Extra 5 — joystick / gamepad play controls (original)

**Branch tip:** `cursor/extra5-joystick-input-83d6`  
**PR base:** `cursor/integration-sector-runtime-7342` (Extras → INT; never `main`)  
**DenseUint32:** OFF  

## Purpose

Make a connected SDL gamepad usable for ordinary play beyond the OSB baseline
left-stick walk: analog aim, face/shoulder binds, trigger fire, hotbar, and a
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
| Flag | `controllerInput` / `/gamepad` — **OFF by default** |
| Left stick | Deadzoned move vector (X) + vertical threshold → `moveUp`/`moveDown` |
| Right stick | Deadzoned aim offset around player (Y inverted for SDL) |
| A / X / B / L3 / R3 | Jump / interact / shift / tech1 / tech2 via `gamepad.binds` |
| Shoulders + LT/RT | Primary/alt fire (triggers use axis threshold) |
| Y / Start | Inventory / escape menu |
| D-Pad L/R | Hotbar cycle |

Tunables (configuration): `controllerDeadzone` (0.20), `controllerAimRange` (8),
`controllerVerticalMoveThreshold` (0.55), `controllerTriggerThreshold` (0.50).

## Files

- `source/game/StarGamepadExtra.{hpp,cpp}` — flag + deadzone/aim helpers
- `source/client/StarClientApplication.*` — Extra play wiring
- `source/frontend/StarClientCommandProcessor.*` — `/gamepad`
- `assets/opensb/binds/gamepad.binds` — default controller binds
- `source/test/gamepad_extra_test.cpp` — NoAssets unit tests
- `assets/opensb/help.config.patch` — help text

## Compatibility

- Keyboard/mouse path unchanged when Extra is OFF.
- Existing `controllerInput` config is the persistence key (same as baseline).
- Binds are remappable through the OpenSB Mod Binds UI (`gamepad` category).
- No DenseUint32 / GPU / regional-runtime changes.

## Validation

- Unit: `gamepad_extra` (NoAssets) — deadzone, aim Y invert, default OFF.
- Manual: Desktop with a gamepad — `/gamepad`, walk, aim, fire, inventory.
