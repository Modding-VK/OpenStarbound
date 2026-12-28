# World database after a failed write

Date: 2026-12-28. Branch `cursor/close-after-rollback-4d5a`, based on
integration `679ab4de`.

## Problem

After a storage exception, `WorldStorage` called `rollback()` and then
`close()`. `BTreeDatabase::close` also compacts the file when 5% or more of its
blocks are free. Compaction shortens the file first and writes the moved blocks
and the new root afterwards. If the disk was still failing, the root on disk
pointed at blocks that had been cut off, and a world that was intact became
unreadable.

`close()` also threw in that case and left the database open, so
`~WorldStorage` tried to write again and the exception could end the process.

Windows already reaches this path: `File::pwrite` throws when `WriteFile`
fails. This was established by reading the code, not by filling a disk. On
Unix, `File::pwrite` does not report errors until pull request 371 is merged.

## Change

- `BTreeDatabase::rollbackAndClose()` drops what was not committed and closes
  without committing or compacting. The database is closed even if it throws.
- The eight `WorldStorage` failure handlers use it through `closeAfterFailure()`.
- `~WorldStorage` logs a failed save and closes the same way.
- A `WorldStorage` that cannot be filled from `WorldChunks` does the same.

The file format, packets, Lua and mods are not affected. A normal close still
compacts. After a failure, the changes since the last commit are lost, as
before.

## Evidence

`BTreeDatabaseTest.CloseAfterFailedCommitKeepsTheLastCommit` runs with a
disk that keeps failing and with one that recovers. It passes with the change.
With `rollback()` and `close()` in its place it fails: the database stays open
and the process terminates.

## Not covered here

- An error in the compaction of a normal close.
- A commit interrupted between its first write and the new root.

Both can leave the previous world unreadable and are handled separately.
