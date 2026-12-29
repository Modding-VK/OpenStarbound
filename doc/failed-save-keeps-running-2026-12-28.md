# A failed save no longer ends the game

Date: 2026-12-28. Branch `cursor/survive-failed-final-save-4d5a`, on integration
`b7e217c3`, which has pull requests 371, 372, 374 and 375. It also contains 381,
[readable worlds stay in place](readable-worlds-stay-in-place-2026-12-28.md), which
goes in first. Updated after an independent review.

## Problem

A write that fails, usually because the disk is full, could end the process in
these places. C++ ends a process when an exception leaves a destructor.

| Place | Why | Now |
|---|---|---|
| Ship or custom world update in the client | Only the destructor of the database wrote it | Written explicitly, logged and kept for the next save |
| `CelestialMasterDatabase` (`universe.chunks`) | Same destructor | `~BTreeDatabase` logs the error |
| `~WorldServer` | Metadata and sectors are saved there, and that throws if the storage was already closed by a failure | Each step logs its error |
| `~WorldStorage` and both constructors that take a file | Same destructor | Already solved in 372 and 374 |
| `FileLogSink::log` | Threw when the log could not be written, also inside the handlers above and the one of every thread | The line is lost |
| `PlayerStorage` | Saving the player or the player list threw, also from `~UniverseClient` and `~PlayerStorage` | Logged. Every save, and closing, tries again all players that wait |
| `~UniverseClient`, `~Root` | Save settings | Logged |
| `Root` maintenance thread | Threw when changed settings could not be saved. The thread ended without a line in the log, and `~Root` threw the same error again | Logged. The thread goes on and tries again 5 seconds later |

## Kept updates

The server sends only the entries that changed. If one update was lost and a
later one was written, the file would mix two moments. The client therefore
keeps a failed update in memory and writes it together with the next one, and
once more when the session ends. If that fails too, those changes are lost, the
log says so, and the file stays at the last good save.

If the server asks for a custom world while it has an unsaved update, the client
tries to save it first. If that fails, it sends the file with the update applied.
If the file is damaged and was set aside, the update is dropped, because it is not
a whole world. The log says so. If the file only could not be read, it stays in its
place (381), and the update waits for the next request or the end of the session.

Three cases could still lose data. All come from the review:

- **A block cannot be read halfway through an update.** The destructor of the
  database saved the part that was already applied. Now the database is rolled
  back first, and the whole update waits for the next save.
- **A new file cannot be created.** What was left refused every later save. When
  the server asked for that world, the file was set aside and the kept update,
  then the only copy, was dropped. Now a file that the call created is removed.
  One that existed and was empty is empty again. Others are never touched. This
  does not conflict with 381: that rule is for files with content, which now open
  even if they cannot be written. Creating a file still fails if it cannot be written.
- **Another player is chosen after a failed save.** Only the current player was
  tried again. The content of each failed file now waits in `UnsavedFiles`.
  Deleting a player removes it from there.

`Root::reload` also keeps the settings in memory when they could not be saved.
Loading them again from the old file would lose the changes.

## Compatibility

No change in file format, protocol, Lua or configuration.

## Evidence

A program saved an update of 67 entries to a ship of 169 entries, with the ship
and the log on a real partition with little free space (Linux, tmpfs and ext4).
"Before" is integration `9cee5bb0` with 371.

| Free space | Before | Now |
|---|---|---|
| 0, 4, 16 and 64 KB | process ended, ship unreadable (8 of 8) | process continues (8 of 8) |
| 128 and 256 KB | saved | not saved, process continues (4 of 4) |
| 400 KB | saved | saved |

After each failure the update was saved completely once space was available. On
tmpfs the ship was also opened right after the failure, before trying again: it
had all of its previous entries in 6 of 6 sizes.

The second row is the cost of 375: it does not write over blocks in use, so a
save needs more free space.

The cases from the review have these tests, which fail without the change:

| Test | Without the change |
|---|---|
| `FailedReadDuringAnUpdateChangesNothing` | The file changes from the 20th read on |
| `FileThatCannotBeCreatedIsNotLeftBehind` | The file stays |
| `SettingsThatCannotBeSavedAreTriedAgainAndDoNotEndTheProcess` | Nothing in the log, never saved, and `~Root` ends the process |

`UnsavedFilesTest` (4) covers what `PlayerStorage` uses for the players that wait.

Older automatic tests, on Linux: `WorldChunksUpdateFailureTest` (5),
`BTreeDatabaseCrashTest.FailedCloseInTheDestructorDoesNotEndTheProcess` and
`ClientWorldChunksTest.FailuresWhileClosingWithAFullLogDiskDoNotEndTheProcess`.
They fail when the log throws, when the destructor throws, when the update is not
written explicitly, or when the player list throws.

## Limits

- `~WorldServer`, `~UniverseClient`, `savePlayer` and the calls in
  `UniverseClient` were compiled but have no automatic test. They need the game
  assets.
- The player only learns about a failed save from the log.
- `PlayerStorage::backupCycle` copies files when a player is selected and can
  still throw on a full disk.
- On Windows, `File::overwriteFileWithRename` writes over the original if its
  first attempt fails. With a full disk that can damage a `.player` file. Seen by
  reading the code, not reproduced.
- Not run: the game, Windows and macOS.

- A player file larger than the free space is tried again on every save, and each
  try is one line in the log.

## Next step

Second look of the reviewer at the changes above. Merge after 381.
