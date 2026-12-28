# A failed save on Windows no longer damages the previous file

Date: 2026-12-28. Branch `cursor/windows-safe-file-replace-4d5a`, on top of pull
request 377 (`f2b58e01`), which contains 371, 372, 374 and 375. It needs 377
because that is where saving a player started to survive an error.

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
| Configuration | `Root` | Logged, written again in 5 seconds. Before, the maintenance thread ended |
| Cloud folder settings | `CloudStorageConfig` | Logged, and the menu says that it was not saved |
| Cloud sign-in | `CloudOAuthTokens` | Logged |

Backups are used for the player, ship and player list (`backupCycle`), the game
log and the diagnostic reports. A failed backup of the first four is logged and
the game goes on. For the log, that means the previous log is lost.

## Decision

- The new file replaces the old one in a single step. The old one is never opened
  for writing.
- If another program has the file open, the move is tried 6 times during 0.31
  seconds. Other errors, like a full disk, are not tried again.
- If it still fails, the new file is removed and the error is thrown.
- A read-only file is replaced, like on Linux. The old code also wrote to it.
- A backup is first copied completely, and only then the older ones move back.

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

A failed write is simulated with memory that the system cannot read. On Linux, 44
of 44 tests of files, databases and world updates pass.

## Limits

- The Windows results come from Wine. The Windows build of the pull request runs
  the same tests on Windows.
- The callers were compiled, on Linux, but have no automatic test. They need the
  game assets.
- Not run: the game, a real antivirus, Steam Cloud, a really full disk on Windows.
- `File::resize` on Windows still ignores errors. Seen by reading the code.

## Next step

Independent review. Merge after 371, 372, 374, 375 and 377.
