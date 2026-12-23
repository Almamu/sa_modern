# 2026-12-23: gtasamf's lines in the ports' log, and its session log off the game's threads (gtasamf#4)

**Done**

- gtasamf (`thirdparty/gtasamf`, [gtasamf#6](https://github.com/Almamu/gtasa-multiplatform-modding/pull/6), closes
  gtasamf#4), both of the issue's options:
  - an optional host logger in `gtasamf_embed_host` (`log`, `log_user`, gtasamf 0.3; boundary ABI 1.2): every line of
    its `session.log`, its glue's and its core's, also goes there, the same text without the CRLF;
  - its core's session log (`core/common/session_log`, both backends, so the `.asi`'s DLL too) is written at once
    during its start and stop, as before, and by a thread of its own in between: a bounded queue (256 KB) that drops
    and counts (`LOG_DROPPED`), flushed by the caller at stop and on its fatal paths.
  - `session.log` and `session.prev.log` are still written, in the same places.
- `main` (osw_linux.cpp) and `WinMain` (osw.cpp) pass `GtasamfLog`: `PortLog(<level>, "gtasamf: %s\n", line)`, the
  levels mapped one to one. gtasamf's lines are now on stderr, and in `gta_sa.log` with `LogFile=1`, in their place
  among the game's.
- docs/linux-port.md#the-log says so (it listed gtasamf's session log as "left as it was").

**Learned**

- gtasamf logs only at its start and stop today (7 lines a session: `SESSION_START` to `STARTUP_RESULT` before the
  game's own initialisation, `SHUTDOWN` after it ends). No game frame ever wrote to `session.log`: the writer thread
  is for what hooks and mods will log while the game runs, and the first such line starts it.
- Its start and stop have to stay synchronous: the glue's lines (C++98, the ASI loader's baseline, no threads) and
  the core's share the file, and the PC DLL's start runs under the Windows loader lock, where it mustn't create a
  thread or wait on one. So the flush is done by the calling thread, never by waiting for the writer.
- gtasamf starts before `sa.ini` is read, so its lines are among the 64 KB the ports' log keeps for `gta_sa.log`.

**Decided**

- The callback takes the whole session-log line (timestamp and component included), so the two logs hold the same
  text; the ports' log adds only `gtasamf: `.
- `session.log` stays when a host logger is given: it's the framework's own log for its users and tools, in the same
  place on every target. The callback is a copy, not a replacement.
- ABI: append-only, read by `struct_size`. A host built with the 0.2 header passes the smaller struct and has no
  logger; the ASI loader passes none.

**Measured**

- In the game: the x86-64 headless build (`GTASA_HEADLESS_FRAMES=3000`), user folder on the NVMe (btrfs), 3 runs of
  `origin/main` (`7d147e2b9`) and 3 of this branch, `strace -f -T` on every write to `session.log`:
  - before: 7 writes a session, all on the main thread (6 in `gtasamf_embed_start`, `SHUTDOWN` at the end), 103, 781
    and 131 µs in all; the longest 23, 638 and 26 µs (the 638 µs one was a single line's `write()` on a busy disk);
  - after: the same 7 writes on the main thread, 141, 99 and 114 µs (longest 34, 21, 25): start and stop are
    synchronous by design, and nothing else logs yet, so no writer thread was started; `session.log` has the same 7
    lines, and stderr has them too (`gtasamf: ` + the file's line), 7 of 7 identical in each run.
- The runtime path (gtasamf's writer thread, for lines logged while the game runs), a microbenchmark against the
  same sink as before (format + `fwrite` + `fflush` on the caller), 20,000 lines of 120 bytes, 100 a ms, x86-64 Ryzen
  9 3900X: to a file on the NVMe (btrfs), 3.72 µs a line on the logging thread (p99 8.3 µs, p99.9 12.4 µs) before,
  0.48 µs (p99 1.4 µs, p99.9 4.7 µs) queued; on tmpfs 1.12 µs vs 0.61 µs. A disk that stalls no longer stalls the
  caller at all (gtasamf's host test: 200 lines queued in well under 500 ms with every write held).
- Builds: Linux x86-64 (nix, headless); the rest by `gates`.

**Next**

- When gtasamf merges, the submodule moves to its `main`'s commit before this merges.
