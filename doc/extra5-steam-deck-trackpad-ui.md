# Extra5 — Steam Deck trackpad UI (Hybrid-Deck B)

**When:** 2026-12-17 · tip OT-522 Glyphs/Steam residual  
**Policy:** first-party · DenseUint32 **OFF** · ¬ISteamInput · ¬copy forks  
**Related:** [`extra5-gamepad-input.md`](extra5-gamepad-input.md) · Options Map Steam Deck sheet (`ControllerMapExtra::steamDeckMapEntries`)

## Channels (Hybrid B)

| Canal | Papel |
| --- | --- |
| **R stick** | World aim only (placement/combat) |
| **Trackpad (Deck) / mouse (Desktop proxy)** | OS/UI pointer — menus, inventory, title |
| **D-pad / L stick (menus)** | Focus nav (parallel; ¬replace trackpad) |
| **R3 / cameraClick** | Camera pan while held; aim continues |

**Fail:** R stick must **never** warp the UI cursor.

## Steam Input residual

- `GamepadExtra::steamInputApiActive()` returns **false**.
- Deck recognition is **SDL name heuristic** (`looksLikeSteamDeckName`: Steam Deck / Neptune / Steam Virtual Gamepad).
- Soft trackpad/mouse pointer path remains OT-400 (+ DualSense touchpad→LMB when PS family).
- Full `ISteamInput` glyph/action API = future ORDER · ¬this tip.

## Aceita smoke (summary)

| Block | Pass |
| --- | --- |
| T1–T4 dual-drive | Stick aims world; trackpad/mouse moves UI independently |
| U menus | Inventory/Esc/chat coexist with trackpad |
| H hotbar/fire | LB/RB + LT/RT while trackpad idle/nudge |
| C R3 pan | Pan + trackpad both live |
| D dual-pad | Primary lock; unplug clears Extra |

Desktop proxy: mouse = trackpad · physical/ViGEm pad = sticks.
