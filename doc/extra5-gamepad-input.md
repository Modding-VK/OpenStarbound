# Extra 5 — joystick / gamepad play controls (original)

**Branch tip:** `cursor/extra5-gt4-prefersolid-b87c` (G-T4 Fase B — PreferSolid-under-fire)  
**PR base:** `cursor/integration-sector-runtime-7342` (Extras → INT; never `main`)  
**DenseUint32:** OFF  
**ORDER Focus Q1:** **B Hybrid-Deck + B1** (2026-12-02) · PreferSolid UX **C**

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
| Preference / mode | Options→**Extras** checkbox (primary) or `/gamepad` alias toggles **Off** ↔ **HybridDeck** (`controllerInput`). Default **ON** when key missing. Play/HUD Extra still need a connected pad. `/gamepadsmart` toggles **PlaceSurface** Assist (default **Off**). PreferSolid is opt-in via `controllerAimSmartPreferSolid` (UX C; never implied by Assist). |
| Menu Extra-nav | Extra **Off**: no Extra focus nav (stops pad→key remaps). Extra **On** + pad: `gamepad.binds` D-pad/stick only. Extra **On** ¬pad: keyboard arrows/Tab/Enter. |
| Device gate | SDL add/remove → device set. **Play + HUD Extra** when mode≠Off ∧ (≥1 pad **or** MCP stick-inject latch) (`GamepadExtra::active()`). |
| **HybridDeck (G-T0 + OT-351 + OT-383)** | R stick tilt = **bolinha / world aim** via **absolute screen-edge** map when `aimControlMode=Bolinha` (default; OT-351 regress); **Mouse** mode leaves aim to cursor/trackpad-as-mouse (R stick ¬edge-bolinha). Toggle: bind `aimModeToggle` (**DPadLeft** play) · `/gamepadaim` · MCP `input.aimMode`/`play.aimMode`. Stick L walk untouched. ¬trackpad-as-toggle. Menus: Extra focus-nav; toggle ignored while `gamepadMenusOpen()`. |
| **Primary lock** | First pad with significant axis locks; other pads’ axes ignored until idle timeout (`controllerPrimaryIdleFrames`, default 120) — Deck dual-pad |
| Left stick | Deadzoned move (X) + vertical threshold (Y): **Y↑ → jump** · **Y↓ → crouch/shift** (B497; DualSense HybridDeck) · also `moveUp`/`moveDown` for ladders/fly (play only) |
| Right stick + **R3 held (B1 / B496)** | Stick pan while `cameraClick` (R3) held; tilt alone ¬pan. **Native mirror:** Bolinha mode uses world delta to bolinha (`screenEdgeAim`→`screenToWorld`) with **Ctrl-identical** magnitude `\|aim\|/(triggerRadius/pixelRatio)` — pull scales with character↔bolinha distance. `controllerCameraPanFactor` (default **2.5**) still boosts DualSense R3 travel. **OT-377 Fix A:** KBM `CameraShift` (Ctrl) while Hybrid+pad active; L1/`hotbarPrev` suppresses Ctrl OS leaks. Mouse/Cursor-role keep stick-dir fallback. **Aim continues** while R3 held. |
| **R3 + H-HIDE + Bolinha (OT-406)** | Same Ctrl-style distance model; H-HIDE hides OS cursor while bolinha/latch remains the cam ref. ¬drawable latch for DZ hold. Coexists with #267 Cursor role (skips bolinha cam). |
| Right stick (no R3) | **OT-351 bolinha:** stick → screen half-extents along ray → warp cursor → `screenToWorld` aim (≠ Terraria fixed-radius disc; ≠ old short `aimRange` leash). `hybridAimOffset` kept for tests only. |
| A / X / B / L3 | Jump / interact / shift / tech1 via `gamepad.binds` |
| tech2 | D-Pad Up |
| **LB / RB (G-T3)** | `hotbarPrev` / `hotbarNext` — cycle ActionBar with **essentials mid-bar** (vanilla interleaved): custom `0..N/2` → Essential×4 → custom `N/2..N` → wrap (N=6 → `0,1,2,E0..E3,3,4,5`). Same as mouse wheel / `action.actionbar.next`. Same-frame pad+MCP coalesce (¬double-step). H-SWAP still swaps the 2 custom groups. |
| **L1 + R2 (hold latch)** | While **L1** (`hotbarPrev`) **and R2** (right trigger ≥ threshold) both held: emit **one** cycle pulse (`+1`); latch until either released (¬repeat). Suppresses solo L1/R1 while chord held. H-SWAP (L1+R1) wins if both shoulders down. Play HUD only. |
| **LB+RB chord (H-SWAP)** | Both shoulders → **one** `ActionBar::swapCustomBar` / custom bar **group++** (≡ KBM **X** / `InterfaceChangeBarGroup`) on chord **edge**; **lock** until **both** L1 and R1 released (¬spam mid-hold · ¬re-arm while peer held). Chord = **raw SDL Left/RightShoulder ∨** `hotbarPrev`/`hotbarNext` binds **∨ same-pump pulse** (ViGEm can Down+Up before `update`; Input always latches controller downs even if UI `gameProcessed`). Solo LB/RB still slot-cycle; exit-grace + latch/peer-held suppress ghost Prev/Next. Play HUD only (¬inventoryLike). |
| **R stick hide cursor (H-HIDE)** | R stick out of deadzone → hide OS/UI cursor while aiming/placing. Cursor returns on **mouse/trackpad move** (Δrel ∨ absolute pos), **mouse button**, or UI force-show (inventory/menus/chat/unplug/Extra Off). Hardware `trySetCursor` success path **re-shows** OS cursor after resume. R idle alone does **not** auto-show. |
| **Trackpad soft pointer (OT-400)** | When Settings **hardwareCursor** is **ON**, recent mouse/trackpad Δ/click arms a **soft drawable** cursor (title + play) that hides after ~45 frames idle. Does **not** flip hardwareCursor OFF. Bolinha / H-HIDE / Circle Esc paths untouched. |
| **Select+R3 R-stick role (OT-405)** | **Select (Back) + R3** toggles right-stick **Aim/Cam** ↔ **Cursor** (session latch). Cursor = relative mouse + soft pointer (#262); Aim/Cam = tip `@1f82f21b` bolinha/pan. Release Select ¬clears. Back alone = Esc. Trackpad #262 intact. ¬OT-383 (DPadLeft still Mouse↔Bolinha). |
| **Controller visual map + glyphs (Options)** | Options → Game Binds → **Controller** → nested **Map \| Binds**. Halo-style outline + **family face glyphs** (OT-522): PlayStation △○✕□ · Xbox Y/B/A/X · Nintendo X/A/B/Y · Steam Deck sheet (R-Pad trackpad UI). Title shows family / pad-off. First-party text glyphs · ¬fork PNG atlas · DenseUint32 OFF. |
| **Trackpad press = LMB (OT-400+)** | DualSense **TOUCHPAD button** (physical click) synthesizes **Left mouse** at last pointer pos → UI hit + `beginPrimaryFire` (Mouse mode). Soft-idle latch still arms via that MouseButtonDown. ¬toggle aim (OT-383). |
| **Pad confirm = LMB (OT-400+)** | Title/menus **A/Cross (`jump`)** → real **MouseButton Down+Up** at pointer, else focus-center. ¬`ButtonWidget::activate()` / ¬trigger-as-click. Soft-idle arms. |
| **LT / RT (G-T3)** | Alt / primary fire via Extra axis threshold (`controllerTriggerThreshold`). Bind defaults for `primaryFire`/`altFire` are empty (triggers are axes, not `ControllerButton`); Mod Binds can still assign buttons |
| Y / Start | Inventory / escape menu |
| Back | Close top Window/Modal, else Escape |
| **Circle / B (OT-397)** | **Menus / title:** same leave path as Esc (`menuCancel` → `gamepadCloseOrEscape` / `gamepadBack`). **Play (menus closed):** still **shift/crouch** via `shift` bind — ¬world Esc. Cross/A confirm untouched. |
| D-Pad / left stick (menus) | Navigate focusables; A confirms via LMB synth |
| Keyboard (menus) | Arrows / Tab / Enter / Esc (without pad OK) |
| D-Pad L (play) | **OT-383** `aimModeToggle` — Mouse ↔ Bolinha (default bind); menus still use D-Pad Left for focus-nav |
| **D-Pad R / vehicleHorn (OT-402)** | **While seated** (`loungingIn`): hold → **AltFire** lounge control (vanilla hoverbike **horn**). LT/`altFire` still horns. Menus still use D-Pad Right for focus-nav. |
| D-Pad Down (play) | Chat toggle |
| Title screen | D-pad/stick + A confirm + Back **or Circle/B** leave when Extra active; keyboard always |
| Unplug | Clears Extra stick/trigger state, primary lock, **console family**, gamepad HUD focus |
| **Console family (OT-332 tip A)** | On SDL `GAMEPAD_ADDED`: `SDL_GetGamepadType` + `SDL_GetGamepadName` → `GamepadConsoleFamily` (`Unknown` / `Generic` / `Xbox` / `PlayStation` / `Nintendo`). Stored in `GamepadExtra` (`deviceFamily` / `primaryDeviceFamily` / `deviceName`). Type wins when known; else name heuristic (ViGEm `Xbox 360 Controller` → **Xbox**). Player-facing set: Xbox / PlayStation / genérico (`playerFacingFamily` coerces Unknown→Generic). HybridDeck binds/aim unchanged by family. |
| **Glyphs + Steam residual (OT-522)** | Options Map face glyphs swap by family (above). Steam Deck / Neptune / Steam Virtual Gamepad name → `looksLikeSteamDeckName` + Deck trackpad sheet (`R-Pad`). **`steamInputApiActive()` = false** — ISteamInput not wired; Hybrid Deck uses SDL + soft trackpad/mouse UI (see `doc/extra5-steam-deck-trackpad-ui.md`). ¬fork glyph atlases. |

Tunables: `controllerDeadzone` (0.20), `controllerAimRange` (**12**, G-T1),
`controllerAimSensitivity` (1.0 power curve), `controllerAimAccel` (0 OFF),
`controllerAimRetainFrames` (0), `controllerAimGridSnap` (**false**, G-T2 —
floor tile under world aim when ON), `controllerAimSmartAssist` (**false**, G-T4 PlaceSurface —
surface empty tile along aim ray when ON), `controllerAimSmartPreferSolid`
(**false**, G-T4 PreferSolid — first occupied FG on aim ray **only while**
primary use held: RT / `primaryFire` / AimUse·stick-out-DZ; LT/alt alone never),
`controllerAimSmartMaxSteps` (12),
`controllerAimUseWhileAiming` (**false**, G-T6 — stick aim also primary fire),
`controllerMoveStickAim` (**false**, G-T6 — L stick aims when R idle),
`controllerAutoSelectBeam` (**false**, G-T7 — auto BeamAxe while aim on solid),
`controllerVerticalMoveThreshold` (0.55), `controllerTriggerThreshold` (0.50),
`controllerPrimaryIdleFrames` (120), `controllerPrimaryAcquireThreshold` (0.15),
`controllerCameraPanFactor` (**2.5**, B1 stick pan multiplier),
`controllerCameraPanSensitivity` (**2.0**, OT-377 Fix B stick-pan power curve),
`controllerAimControlMode` (**Bolinha**, OT-383 — `Mouse`\|`Bolinha`; Focus: Mouse útil ¬menu via toggle).
Bind `essentialCycle` (default unbound) cycles essential tools with items.
Bind `aimModeToggle` (default **DPadLeft**) flips aim control mode while play HUD.

**AimSmartMode (UX C):** PreferSolid bool **wins** → PreferSolid; else Assist →
PlaceSurface; else Off. Assist **never** implies PreferSolid.

Placement aim: `screenEdgeAimScreenPos` → cursor warp → `screenToWorld` → optional
`maybeSnapAim` → optional Smart-ish (`maybeSmartAim` + `useHeld` for PreferSolid).
Idle / ¬useHeld PreferSolid = passthrough (no solid glue). G-T6 opt-in: AimUse
while R aiming; MoveStickAim uses the same screen-edge map on L when R idle.
Applies during R3 hold too (B1). **Not** Terraria Smart Cursor / fixed-radius
cursor disc (Terraria springs back inside a max radius; oSB full tilt always
reaches the screen edge along the stick ray). ¬Auto · ¬R3/L3 smart bind.
H-HIDE does not hide the bolinha while HybridDeck stick-UI is active. While the
stick is outside deadzone, `MainInterface` draws an **explicit bolinha drawable**
at `screenEdgeAimScreenPos` each frame (OS cursor warp alone is not enough under
gamepad).

**MCP telemetry:** `gamepad.query` (Agent Play bridge) exposes stick / `outDz` /
`windowSize` / `bolinhaScreen` / `predictedScreen` / aim / mode / active / family /
`aimControlMode` (OT-383) /
`inject` for Desktop validation without video-only inference.

**MCP stick inject (`#42`):** `play.stickAim` / `input.stick` overwrite SDL axes
for N ticks after `processInput` (HybridDeck ON). Latch opens `active()` without
a physical pad; ViGEm/hardware remains the Desktop contrast path. DenseUint32
OFF. See `doc/agent-play-mcp.md`.

## Files

- `source/game/StarGamepadExtra.{hpp,cpp}` — modes Off/HybridDeck, primary lock, deadzone, aim/pan, neighbor pick, **OT-332 console family**, **OT-522 Steam Deck name + steamInputApiActive residual**
- `source/game/StarControllerMapExtra.{hpp,cpp}` — Options Map catalogs (PS/Xbox/Nintendo/Generic + Steam Deck sheet) + face glyph helpers
- `source/core/StarInputEvent.hpp` — `ControllerAddedEvent` (+ `sdlGamepadType` / `controllerName`) / `ControllerRemovedEvent`
- `source/application/StarMainApplication_sdl.cpp` — emit add/remove with SDL type+name
- `source/client/StarClientApplication.*` — Hybrid aim, R3 camera B1, primary axis filter, menu wiring, family notify
- `source/frontend/StarKeybindingsMenu.*` — Controller Map canvas redraw by family / Deck
- `source/frontend/StarMainInterface.*` — menu focus / keyboard
- `source/frontend/StarTitleScreen.cpp` — Title Extra focus nav; Prefer A cross-Hud union
- `source/frontend/StarClientCommandProcessor.*` — `/gamepad`, `/gamepadsmart`, `/gamepadaim` (OT-383)
- `assets/opensb/binds/gamepad.binds` — LB/RB hotbar; fire via LT/RT Extra; `cameraClick` = RightStick / R3; `aimModeToggle` = DPadLeft (OT-383); `essentialCycle` unbound
- `doc/extra5-steam-deck-trackpad-ui.md` — Deck trackpad UI Aceita sheet (Hybrid B)
- `source/test/gamepad_extra_test.cpp` — NoAssets unit tests (incl. identity E1–E10, OT-383 aim mode)
- `source/test/controller_map_extra_test.cpp` — Map catalogs + glyphs + Steam Deck residual

## Settings UX (Extra 7)

Canonical editor for `gamepad.binds`: **Options → Game Binds → Controller**
(embed/filter of Mod Binds UI, `categoryFilter=gamepad`). **Mod Binds** still
lists **Gamepad (Extra 5)** for mods/scripts (dual-path). HybridDeck toggle stays
in **Options → Extras**. **OT-522:** Controller Map face glyphs follow pad family / Steam Deck sheet.

## Empty-callback crash guard (OT-326)

Hybrid/title confirm focuses `ButtonWidget` \| `ItemSlotWidget`. Buttons already
gate `activate()` on a non-empty callback; slots previously invoked Left
`m_callback` from `sendEvent` unguarded (Hybrid synthesizes Left, unlike
`firePrimary`). Guard Left like Right/Middle in `ItemSlotWidget` /
`ItemGridWidget::sendEvent`. Cheap pane-level guards on CharSelect/Create,
ConfirmationDialog, and JoinRequestDialog outer `std::function` members.

## Title Extra nav · cross-Hud chrome (Prefer A)

Title Extra focus nav unions **all displayed title panes** via `PaneManager::getAllPanes()`
so Hud chrome (`backMenu` Back) shares the neighbor graph with content panes
(CharSelect / Create / Options / Mods). Same class of “whole chrome reachable”
as Terraria pad UI walking inventory+chest panels (**behavior topic only** · ¬copy).
Dedicated close / Esc / `TitleBack` leave paths remain (`close`=Back,
`menuCancel`=Circle/B — OT-397). Focus stays
`ButtonWidget` \| `ItemSlotWidget` — ¬virtual UI cursor · TextBoxes off-graph.

## Compatibility

- Keyboard/mouse unchanged when mode Off or no pad.
- HybridDeck: mouse/trackpad still moves UI; stick aim overrides world aim only while R stick is outside deadzone (after `preUpdate` cursor aim).
- Radial hotbar / build menu remain later tips. PreferSolid (mine-aware under-fire) is G-T4 Fase B.
- G-T3 Fase A is **defaults only** — no ClientApp/radial UI change; Fase B (hold→radial) stays park.
- No DenseUint32 / GPU / regional-runtime changes. **¬copy neon.**

## Validation

- Unit: `gamepad_extra` (NoAssets) — mode, HybridDeck, primary lock, deadzone, aim/pan, sens/retain, floor snap, Smart surface path, PreferSolid N0–N8, neighbor pick, H-SWAP chord suppress, H-HIDE cursor latch, **OT-400 soft pointer idle**, **Touchpad→LMB**, **OT-332 identity E1–E10** (ViGEm X360→Xbox, replug clear, remove clear).
- Unit: `controller_map_extra` (NoAssets) — DualSense legacy catalog + **family glyph catalogs** + Steam Deck sheet + `steamInputApiActive==false`.
- Manual: Desktop / Steam Deck — `/gamepad`, `/gamepadsmart`, PreferSolid under-fire (P1–P8) + Hybrid regress (H1–H8); Deck K* HOLD ok; dual-pad, stick aim + trackpad UI, R3 camera, LB/RB hotbar + **LB+RB group swap**, **R-stick hide cursor / mouse resume**, LT/RT fire (shoulders ¬fire), snap/smart ON/OFF place, menus, Esc, Off/KBM intact; **ViGEm soft-cite family==Xbox** (optional ACEITA soft); Options Map title/glyphs swap by family.
- DenseUint32: **OFF**. Glyphs: **OT-522 tip**. Steam Input API: **residual off** (SDL Hybrid path).
