# A failed save on Windows no longer damages the previous file

Date: 2026-12-28. Branch `cursor/windows-safe-file-replace-4d5a`, on top of pull
request 377, which contains 381. It needs 377 because that is where saving a player
started to survive an error. Updated after an independent review.

## Problem

On Windows, `File::overwriteFileWithRename` wrote a new file and moved it over
the old one. If anything failed, it emptied the old file and wrote directly in
it. When that failed too, for example on a full disk, both versions were lost.

`File::rename` also moved the old file away before moving the new one in. A crash
between the two steps left no file with the right name.

`File::backupFileInSequence`, on every system, emptied each backup before copying
over it. A full disk could damage all of them.

## Who uses it

| File | Written by | When the save fails now |
|---|---|---|
| `.player`, player list | `PlayerStorage` | Logged, saved again later (377) |
| `universe.dat`, `tempworlds.index`, `.clientcontext` | `UniverseServer` | Logged, written again on the next periodic save |
| System world | `SystemWorldServerThread` | Logged, written again in 5 minutes. Before, the thread ended |
| Statistics | `Statistics` | Logged. Only written when leaving |
| `universeclient.dat` | `UniverseClient` | Logged (377) |
| Configuration | `Root` | Logged, written again in 5 seconds (377) |
| Cloud folder settings | `CloudStorageConfig` | Logged, and the menu says that it was not saved |
| Cloud sign-in | `CloudOAuthTokens` | Logged |

Backups are used for the player, ship and player list (`backupCycle`), the game
log and the diagnostic reports. A failed backup of the first four is logged and
the game goes on. If the previous log cannot be copied, the new one continues it.

## Decision

- The new file replaces the old one in a single step. The old one is never opened
  for writing.
- If another program has the file open, the move is tried 6 times during 0.31
  seconds. Other errors, like a full disk, are not tried again.
- If it still fails, the new file is removed and the error is thrown.
- A read-only file is replaced, like on Linux. The old code also wrote to it.
- A backup is first copied completely, and only then the older ones move back. They
  only move up to the first free place, and the oldest is set aside until the end.
  If one move fails, the others are undone.
- On every system, a file that could not be finished is removed.
- `Root` writes the configuration without holding the lock that readers of the
  settings need. A second lock keeps the writes in order.
- `File::resize` on Windows reports errors, like on other systems. Creating a world
  and copying a file empty the old content with it first.

## Compatibility

No change in file format, protocol, Lua or configuration. File names are the same,
except that `.tmp` is no longer used.

A program that keeps a file open for reading for a long time, without allowing it
to be deleted, now makes the save fail. The old code wrote in place in that case.

If the program does allow it to be deleted, replacing the file needs Windows 10
and NTFS. Elsewhere, including Wine, the save fails until the program closes it.

## Evidence

`file_replace_test.cpp`. The Windows tests were built with MinGW and run in Wine
9.0, with the code before and after.

| Test | Before | Now |
|---|---|---|
| The write fails | previous file empty | previous file whole |
| Held open by another program | written in place in 1 of 3 sharing modes | previous file whole in 3 of 3 |
| Held open for 60 ms | not saved | saved |
| Open, and may be deleted | saved | fails in Wine, which lacks the Windows 10 call |
| Read-only | saved, but left a `.tmp` file | saved |
| Backup held open | written in place | previous backup whole |
| Full disk, on Linux | the backup is damaged | file and backups whole |

These come from the review. "Before" is the first version of this pull request.

| Test | Before | Now |
|---|---|---|
| 3 backups, one of the files is held, 3 tries | a backup is lost | all 3 whole in 4 of 4 cases |
| `.bak1` is missing | the oldest is lost | all whole |
| Failed write on Linux | leaves a `.new` file | leaves nothing |
| Settings used while they are written (Linux) | wait for the write | do not wait |

A failed write is simulated with memory that the system cannot read. On Linux every
target links, the 173 test programs that need no assets pass, and so do 70 of 70
tests of files, databases, settings and world updates.

## Limits

- The Windows results come from Wine. The Windows build of the pull request runs
  the same tests on Windows.
- The callers were compiled, on Linux, but have no automatic test. They need the
  game assets.
- Not run: the game, a real antivirus, Steam Cloud, a really full disk on Windows.
- `Root::reload` still holds its locks while it writes the configuration.
- `PlayerStorage` writes with its lock held. If another program holds a file,
  saving a player and moving it to the front of the list can wait 0.31 seconds
  each.
- The cloud token and `universe.dat` can still wait that long, or fail, in their
  callers. The failure is logged.
- If the process ends in the middle of a rotation, the oldest backup can keep the
  name `.old`. The next complete rotation replaces it.

## Next step

Independent review. Merge after 381 and 377, and only once `FileReplaceTest` passes on
real Windows.
