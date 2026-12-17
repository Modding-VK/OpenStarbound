# Extra 6 — Title logo overwrite toggle

## Purpose

OpenStarbound’s `title.config.patch.lua` rewrites `backdropImages` to
`/interface/title/starbound.png` (plus rare easter eggs). That skips the
vanilla path `/interface/title/firstlogo.png`, so mods such as Frackin'
Universe that override `FirstLogo.png` never paint their title branding.

## Config

| Key | Default | Meaning |
| --- | --- | --- |
| `opensbOverwriteTitleLogo` | `true` | OSB logo / easter eggs (current behaviour) |
| `opensbOverwriteTitleLogo` | `false` | Vanilla/FU path: `blackbar.png` + `firstlogo.png` |

Stored in `storage/starbound.config`. Seeded in `BaseDefaultConfiguration`.
Change requires asset reload / client relaunch (patch runs at asset load).

## Implementation

- `source/game/StarRootLoader.cpp` — default `true`
- `assets/opensb/interface/windowconfig/title.config.patch.lua` — reads
  `assets.getConfiguration("opensbOverwriteTitleLogo")`; `false` uses the
  vanilla-shaped `backdropImages` list; otherwise keeps the OSB logo branch
- `assets/opensb/interface/title/title.lua` — unchanged (already draws
  `backdropImages`)

No Frackin' Universe art is copied into opensb assets.

## Compatibility

- Default `true`: no visual change for existing installs.
- With FU (or any mod overriding `firstlogo.png`) and `false`: title shows
  the mod logo (e.g. “Powered by Frackin' Universe”).
- Sky/celestial TitleScreen backdrop is unchanged by this toggle.
