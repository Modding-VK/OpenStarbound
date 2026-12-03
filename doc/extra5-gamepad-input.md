# Extra 5 — joystick / gamepad play controls (original)

**Branch tip:** `cursor/extra5-gt3-hotbar-a83d6` (G-T3 Fase A — Terraria-like hotbar defaults; restack pós-160→161)  
**PR base:** `cursor/integration-sector-runtime-7342` (Extras → INT; never `main`)  
**DenseUint32:** OFF  
**ORDER Focus Q1:** **B Hybrid-Deck + B1** (2026-12-02)

## Purpose

Make a connected SDL gamepad usable for ordinary play beyond the OSB baseline
left-stick walk, with a **Steam Deck–ready Hybrid** shell: analog aim on the
right stick, UI via trackpad/mouse (or Extra focus nav), R3-gated camera pan,
face/shoulder binds, **shoulder hotbar cycle**, **LT/RT fire**, menu D-pad
navigation, Esc close, chat toggle.
Implementation is **first-party** (no third-party fork code).

## Credits (baseline already in this tree)

Credited OSB baseline only — **no third-party fork code** was copied
(`neonspectra` PR #530, `trevizor`, `oSBM`, etc. were inventory/design reference
only; see project store Extra 5 docs):

| Piece | Location | Origin |
|---|---|---|
| SDL gamepad open/axis/button events | `source/application/StarMainApplication_sdl.cpp` | OpenStarbound baseline |
| `ControllerAxis` / `ControllerButton` events | `source/core/StarInputEvent.*` | OpenStarbound / Starbound lineage |
| Left-stick → `setMoveVector` + `controllerInput` gate | `source/client/StarClientApplication.*` | OSB “basic controller support” + drift threshold |
| Mod bind system accepting `type: controller` | `source/game/StarInput.*` | OpenStarbound |

## Behaviour

| Control | Behaviour |
|---|---|
| Preference / mode | `/gamepad` toggles **Off** ↔ **HybridDeck** (`controllerInput`). Default **Off**. `/gamepadsmart` toggles Smart-ish place-assist (default **Off**). |
| Device gate | SDL add/remove → device set. **Play + HUD Extra** when mode≠Off ∧ ≥1 pad (`GamepadExtra::active()`). |
| **HybridDeck (G-T0)** | R stick tilt = **world aim**; trackpad/mouse = **UI pointer** (stick never warps cursor); focus D-pad menus unchanged |
| **Primary lock** | First pad with significant axis locks; other pads’ axes ignored until idle timeout (`controllerPrimaryIdleFrames`, default 120) — Deck dual-pad |
| Left stick | Deadzoned move + vertical threshold → `moveUp`/`moveDown` (play only) |
| Right stick + **R3 held (B1)** | **R3 = Control (CameraShift)** — same camera-offset path as KBM Ctrl. Pan only while `cameraClick` held; tilt alone ¬pan. **Aim continues** while R3 held (camera-while-aiming). |
| Right stick (no R3) | Aim offset around player (Y inverted for SDL) |
| A / X / B / L3 | Jump / interact / shift / tech1 via `gamepad.binds` |
| tech2 | D-Pad Up |
| **LB / RB (G-T3)** | `hotbarPrev` / `hotbarNext` — cycle action bar without opening inventory |
| **LT / RT (G-T3)** | Alt / primary fire via Extra axis threshold (`controllerTriggerThreshold`). Bind defaults for `primaryFire`/`altFire` are empty (triggers are axes, not `ControllerButton`); Mod Binds can still assign buttons |
| Y / Start | Inventory / escape menu |
| Back | Close top Window/Modal, else Escape |
| D-Pad / left stick (menus) | Navigate ButtonWidgets + ItemSlotWidgets; A confirms |
| Keyboard (menus) | Arrows / Tab / Enter / Esc (without pad OK) |
| D-Pad L/R (play) | Unbound for hotbar (shoulders own cycle); menus still use D-Pad |
| D-Pad Down (play) | Chat toggle |
| Title screen | D-pad/stick + A + Back when Extra active; keyboard always |
| Unplug | Clears Extra stick/trigger state, primary lock, gamepad HUD focus |

Tunables: `controllerDeadzone` (0.20), `controllerAimRange` (**12**, G-T1),
`controllerAimSensitivity` (1.0 power curve), `controllerAimAccel` (0 OFF),
`controllerAimRetainFrames` (0), `controllerAimGridSnap` (**false**, G-T2 —
floor tile under world aim when ON), `controllerAimSmartAssist` (**false**, G-T4 —
surface empty tile along aim ray when ON), `controllerAimSmartMaxSteps` (12),
`controllerAimUseWhileAiming` (**false**, G-T6 — stick aim also primary fire),
`controllerMoveStickAim` (**false**, G-T6 — L stick aims when R idle),
`controllerAutoSelectBeam` (**false**, G-T7 — auto BeamAxe while aim on solid),
`controllerVerticalMoveThreshold` (0.55), `controllerTriggerThreshold` (0.50),
`controllerPrimaryIdleFrames` (120), `controllerPrimaryAcquireThreshold` (0.15).
Bind `essentialCycle` (default unbound) cycles essential tools with items.

Placement aim: `hybridAimOffset` → optional `maybeSnapAim` → optional Smart-ish
surface stick (`maybeSmartAim`). G-T6 opt-in: AimUse while R aiming; MoveStickAim
uses pure `aimOffset` on L when R idle. Applies during R3 hold too (B1). **Not**
Terraria Smart Cursor. Build-menu pad = later tip.

## Files

- `source/game/StarGamepadExtra.{hpp,cpp}` — modes Off/HybridDeck, primary lock, deadzone, aim/pan, neighbor pick
- `source/core/StarInputEvent.hpp` — `ControllerAddedEvent` / `ControllerRemovedEvent`
- `source/application/StarMainApplication_sdl.cpp` — emit add/remove
- `source/client/StarClientApplication.*` — Hybrid aim, R3 camera B1, primary axis filter, menu wiring
- `source/frontend/StarMainInterface.*` — menu focus / keyboard
- `source/frontend/StarClientCommandProcessor.*` — `/gamepad`, `/gamepadsmart`
- `assets/opensb/binds/gamepad.binds` — LB/RB hotbar; fire via LT/RT Extra; `cameraClick` = RightStick / R3; `essentialCycle` unbound
- `source/test/gamepad_extra_test.cpp` — NoAssets unit tests

## Settings UX (Extra 7)

Canonical editor for `gamepad.binds`: **Options → Game Binds → Controller**
(embed/filter of Mod Binds UI, `categoryFilter=gamepad`). **Mod Binds** still
lists **Gamepad (Extra 5)** for mods/scripts (dual-path). HybridDeck toggle stays
in **Options → Extras**. Glyphs (P9) remain parked.

## Compatibility

- Keyboard/mouse unchanged when mode Off or no pad.
- HybridDeck: mouse/trackpad still moves UI; stick aim overrides world aim only while R stick is outside deadzone (after `preUpdate` cursor aim).
- Radial hotbar / build menu / mine-aware Smart remain later tips.
- G-T3 Fase A is **defaults only** — no ClientApp/radial UI change; Fase B (hold→radial) stays park.
- No DenseUint32 / GPU / regional-runtime changes. **¬copy neon.**

## Validation

- Unit: `gamepad_extra` (NoAssets) — mode, HybridDeck, primary lock, deadzone, aim/pan, sens/retain, floor snap, Smart surface path, neighbor pick.
- Manual: Desktop / Steam Deck — `/gamepad`, `/gamepadsmart`, dual-pad, stick aim + trackpad UI, R3 camera, LB/RB hotbar, LT/RT fire (shoulders ¬fire), snap/smart ON/OFF place, menus, Esc, Off/KBM intact.
