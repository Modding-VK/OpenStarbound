# World files stay readable when a save is interrupted

Date: 2026-12-28. Branch `cursor/crash-safe-world-commits-4d5a`, based on
integration `679ab4de`. Only `BTreeDatabase` and its tests change.

## Problem

`BTreeDatabase` keeps two root records and one selector byte. A commit is meant
to write new blocks, write the unused root, and then select it, so that the
previous world stays complete until the last step.

Since `4c78b736` (upstream, 2024-09-11, "Experimental BTree changes") a freed
block is available again within the same commit, even if the root on the disk
still uses it. The first free index block was rewritten in place as well. If a
commit stopped before the new root was selected, the previous root pointed at
blocks with new content.

Compaction, added by the same change, had the same problem and also shortened
the file before it wrote anything.

Every world, ship, custom world and `universe.chunks` uses this class. A commit
runs on each periodic save, when a world closes, and for each ship or custom
world update that a client stores. The save intervals are in the base game
assets, which were not available here, so the real frequency was not measured.

## What 4c78b736 solved

Its message gives no reason. The code shows two effects, and both are kept:

- Changes are held in memory until the commit, so `rollback()` works.
- Files stop growing. In the measurements below, the version before it lets a
  ship file triple in 500 saves.

## Rule

No block that the root on the disk uses is written, and the file is not
shortened, before the new root is selected and synced.

- A freed block that was already committed becomes available in the next commit.
- The free index block list is written to blocks that the previous root does
  not use.
- If selecting the new root fails, either root could be on the disk. The next
  commit selects it again before it writes anything else.
- A failed commit restores the list of free blocks, so it can be repeated.
- `close()` commits first and compacts afterwards. Compaction moves blocks only
  into free space, in up to eight passes, and shortens the file at the end. If
  it fails, that is logged and the saved world is kept.
- Compaction ignores the space freed by the last commit, because the next one
  needs it. Otherwise a ship would be compacted on every save.

A commit now syncs twice instead of three times. The blocks and the unused root
can reach the disk in any order, so one sync covers both.

## Compatibility

The file format is unchanged. Three versions (before `4c78b736`, integration
and this one) opened and changed the same file in turn, 13 times with 170 keys
and 13 times with 12,000. All 26 steps kept the content and the block count.
Packets, Lua and mods are not affected.

Files that are already damaged are not repaired.

## Evidence

Synthetic data with sector-like sizes on an in-memory device, on Linux. Each
stop point was opened and all entries compared with the previous and the new
world. "Power loss" drops or reorders whatever was written after the last
sync, in units of 512 bytes.

| Commit of | Stopped by | Damaged before | Damaged now |
|---|---|---|---|
| Ship, 170 entries, 20 changed | process end | 49 of 52 | 0 of 52 |
| Ship | power loss | 48 of 52 | 0 of 52 |
| Planet, 10,863 entries, 200 changed | process end | 290 of 300 sampled | 0 of 479, every point |
| Planet | power loss | 289 of 300 sampled | 0 of 479, every point |

| Closing with compaction | Stopped by | Damaged before | Damaged now |
|---|---|---|---|
| Ship, nothing else to save | process end | 91 of 101 | 0 of 46 |
| Planet, nothing else to save | process end | 290 of 300 sampled | 0 of 3238, every point |
| Planet, nothing else to save | power loss | 290 of 300 sampled | 0 of 300 sampled |
| Planet, 200 changed | process end | 290 of 300 sampled | 0 of 3592, every point |
| Planet, 200 changed | power loss | 290 of 300 sampled | 0 of 300 sampled |

An independent simulation by the reviewer of pull request 374 was also run on
this version, with 200 databases of 170 or 600 entries: 0 of 7942 points were
damaged, and no block in use was rewritten. On integration it damages between
53% and 93%, depending on the size.

The number of points differs because the new version makes other writes. The
power loss runs before the change dropped whole writes instead of 512 bytes.

Size and time on a real ext4 file, on a virtual machine disk:

| Case | Version | Start | Largest | Median | Syncs per save |
|---|---|---|---|---|---|
| Planet, 60 changed, 1000 commits | before `4c78b736` | 35.5 MB | 38.5 MB, still growing | 2.5 ms | 2 |
| | integration | 35.5 MB | 36.8 MB | 1.2 ms | 3 |
| | this change | 35.5 MB | 37.1 MB | 1.5 ms | 2 |
| Planet, 1000 changed, 200 commits | integration | 35.5 MB | 36.8 MB | 18.2 ms | 3 |
| | this change | 35.5 MB | 40.7 MB | 18.5 ms | 2 |
| Ship, 20 changed, 500 saves | before `4c78b736` | 0.56 MB | 1.68 MB, still growing | 0.8 ms | 2 |
| | integration | 0.55 MB | 0.66 MB | 0.4 ms | 3 |
| | this change | 0.56 MB | 0.72 MB | 0.6 ms | 3.3 |

With 5000 ship saves the largest size is still 0.72 MB. The extra space is about
what one commit rewrites, and it does not accumulate.

`btree_database_crash_test.cpp` covers this in `core_tests`: every point in a
ship, every 40th in a planet, compaction, repeated failures and file size. It
also covers a disk that first fails while a world closes, and one that fails
while a world loads. Seven of its eight tests fail with the integration code.
The size test passes there, as expected.

## Limits

- After a power loss, the guarantee needs a sync that reports failure. On Linux
  and macOS `File::fsync` ignores the result, so a failed sync goes unnoticed.
  A process that ends or a write that fails does not depend on this.
- A single 512-byte sector is assumed to be written whole. Both roots and the
  selector share the first one, as in the existing format.
- `~BTreeDatabase` still ends the process if its last commit fails. That is
  handled separately.
- Not run: the game, Windows and macOS.
