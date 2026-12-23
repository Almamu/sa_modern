# 2026-12-22: the ports' log on a thread of its own (fmtlog), #5733

**Done**

- Vendored [fmtlog](https://github.com/MengRao/fmtlog) 2.3.0 (`v2.3.0`, `308b2317`) and [{fmt}](https://github.com/fmtlib/fmt)
  11.1.3 (`9cf9f38e`, the one fmtlog 2.3.0's submodule pins), header-only, unchanged, from GitHub's tag archives
  (`thirdparty/fmtlog-2.3.0`, `thirdparty/fmt-11.1.3`, each with a `VENDOR.md` of the archive's and files' sha256;
  `tools/vendor-thirdparty.py` knows both). Both MIT.
- `port/linux/platform/portlog.h` / `portlog.cpp`: `PortLogInfo`, `PortLogWarn`, `PortLogError`, `PortLogDebug` (C and
  C++98, printf formats checked by the compiler), `PortLogFlush`, `PortLogCrashDrain`, `PortLogSetFile`. Docs:
  docs/linux-port.md#the-log.
- 294 call sites converted (`fprintf(stderr, ...)`, `fputs(..., stderr)`, `fputc(..., stderr)`) in port/ (platform,
  audio, movies, renderers, glue, Windows window and render sets) and src/'s port-side code (sa.ini, the pads, the
  pad glyphs, streaming's and the IPLs' and shadows' rate-limited warnings, the script and menu guards, osw.cpp's
  traces, RenderWare's smooth-gradients lines). A script did the mechanical part (call, alignment, include, a level
  from the message's words); every Error/Warn was read, and the 12 lines it made too long rewrapped by hand.
- Flushes: psFatalErrorMessage (Linux/macOS and Windows), the three `abort()`s after a renderer line, the X server's
  loss, the hang/crash report before its own `write()`, the Windows crash reporter's thread, `$GTASA_PORT_LOG`'s
  reopening of stderr (render_sets.cpp, through tools/windowsrender.py's template), and at exit. The Linux crash
  handler waits for the log thread with atomics and nanosleep only (`PortLogCrashDrain(500)`).
- `gta_sa.log` next to sa.ini, opt-in: sa.ini's `[Game] LogFile=1` (default 0, docs/settings.md). The setting is
  known once sa.ini is read, so the lines before it (64 KB at most) wait in memory and go at the top of the file, or
  are dropped with 0. Made new each start, 16 MB at most.

**Learned**

- The game's units are `-std=gnu++98 -fno-exceptions -fno-rtti` and RenderWare is C: fmtlog's `{}` macros (C++17,
  compile-time format strings) can't be used at the call sites at all. So the call sites keep printf's formats and
  are formatted by the caller with `vsnprintf` (the same text as before by construction, `%p`, `(null)`, `%u` of an
  int and MSVC's CRT included); only the queue, the drop and the writing thread are fmtlog's. Converting 294 sites to
  `{}` by hand would also have changed output wherever a spec's type and the argument's differ (`%u` of an `int`,
  `%x` of a negative, `%c` of an `int`, `%p`), which printf and {fmt} format differently.
- fmtlog's poll merges the threads' queues by timestamp and holds any line stamped later than its own start; its
  stamp is `rdtsc` on x86 and the system clock elsewhere (arm64, and anything not x86), which can step back. The log
  passes a counter as the stamp instead: the lines come out in the order they were logged, on every CPU.
- fmtlog's file output always adds a newline, and the game's lines don't always end in one (written in pieces): its
  output is closed and the lines are taken through its callback, with an empty header.
- A thread blocked in `fwrite(stderr)` holds stdio's lock on it, and `exit()` flushes every stream: the quit hung with
  stderr on a dead pipe. The log thread `write()`s fd 2 itself (POSIX); Windows keeps the CRT's stderr for
  `$GTASA_PORT_LOG`'s `freopen`.
- A 10 ms round alone dropped 86% of a 200,000-line flood; waking the thread once 256 lines wait drops none.
- MSVC: {fmt} 11 refuses to build without `/utf-8` unless `FMT_UNICODE` is 0 (the lines are bytes through `"{}"`).
- `tools/vkspirv.py`'s host generator links RQVKGLSL.cpp, which now logs: spirv-sources.cpp has its own stand-ins.
- gtasamf's `session.log` (thirdparty/gtasamf, a submodule) is synchronous: each line an `fwrite` + `fflush` (POSIX) or
  `WriteFile` (Windows) on the thread that logs. It's another repository's, left as it is.

**Decided**

- Formatting on the caller (about 0.3-0.4 µs a line) over deferred formatting: honest output, no type audit of 294
  calls, C and C++98 callers alike.
- Drop with a count, never block (fmtlog's `FMTLOG_BLOCK 0`); 256 KB per thread that logs.
- The log file is opt-in (the user, 2026-12-23, on #5797): `[Game] LogFile`, 0 by default. It was on by default in the
  first version of the pull request.

**Measured** (docs/linux-port.md#the-log has the table)

- Microbenchmark, x86-64 Ryzen 9 3900X, a 60-byte line with four arguments, 100 lines a ms: `fprintf(stderr)` to a
  file 1.07 µs mean (p99 2.9 µs, p99.9 8.5 µs), `PortLogInfo` 0.44 µs (0.9, 3.8); to a pipe that's read 1.50 µs vs
  0.39 µs. Under load (the other agents' game runs) `fprintf`'s p99.9 grew to 1.2 ms and its longest to 3.3 ms,
  `PortLog`'s to 9 µs and 0.4 ms. The output is byte for byte the same (cmp).
- In the game (x86-64, GL ES on llvmpipe under Xvfb, trace and rate on, 60 s, strace -T): before, 132 stderr writes
  on the main thread (17 ms, longest 2.0 ms) and 59 on the render queue's (9 ms, longest 2.7 ms); after, none on any
  game thread. stderr and gta_sa.log (then on by default) are the same bytes; the lines are those of the old build but for the
  timing-dependent ones.
- stderr a 4 KB pipe nobody reads: the old build stops at its first screen for good (main thread in pipe_write, 0.3 s
  of CPU in 60 s, no quit on SIGTERM); the new one plays as with a file (main 4.2 s, render queue 22.6 s of CPU, the
  cutscene on screen) and quits with 0. Microbenchmark: 20,000 calls in 0.22 s, 15,525 dropped and counted, exit 4.5 s
  later; fprintf never returned.
- Builds: Linux x86-64, i386 and aarch64 (nix, CI's flags) and all of CI's Linux jobs, Windows x86 and x64 (CI, MSVC),
  macOS arm64 on the user's Mac (with its no-game-files start check: each message on stderr before the exit).

**Next**

- gtasamf's session log could use the same front end, in its own repository, if its writes ever matter.
