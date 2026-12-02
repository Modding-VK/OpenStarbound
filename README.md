# OpenStarbound (Modding-VK fork)

## Goal

Make Starbound’s world load more like **Minecraft chunks**: prepare nearby
**sectors** (pieces of the planet around you) in parallel on your CPU, so
exploring stutters less and new ground shows up faster.

This is a fork of [OpenStarbound](https://github.com/OpenStarbound/OpenStarbound).
Upstream already improves the game (fixes, mods, multiplayer, QoL). **Our work**
is only about how the engine builds and delivers those sectors — not a full
Starbound remake.

**In plain words**

- Starbound already splits the world into sectors (think “chunks”).
- A lot of that work still piles up on one path, so running around can hitch.
- We are changing the engine so several sectors can be prepared at once
  (multithreading), with a clearer “who owns this region” design.
- **Mods, existing saves, and multiplayer** stay the priority.

**Work branch:** `cursor/integration-sector-runtime-7342`  
Not a stable player download. Back up saves if you test it.

**Progress:** cloud-safe checklist **196/196** (done on paper). Live Desktop
performance is still being measured before calling builds player-ready.

Play / install the normal game from upstream:
[OpenStarbound releases](https://github.com/OpenStarbound/OpenStarbound/releases/latest)

**Technical docs (contributors)**

- [Program overview](doc/sector-runtime/README.md)
- [Roadmap](doc/sector-runtime/roadmap.md)
- [Progress panel](doc/sector-runtime/progress.md)
- [Performance backlog](doc/performance-backlog.md)
