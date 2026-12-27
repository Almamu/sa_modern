# 2026-12-27: closing the Device Selection window no longer crashes (crash1, #5968)

**Done.**
- `main` (port/linux/platform/osw_linux.cpp, Linux and macOS) and `WinMain` (src/Game/win/osw.cpp) stop gtasamf
  themselves on every return before the game's loop (`EndBeforeLoop`), as their normal end does. Before, they left it
  to gtasamf's `atexit(gtasamf_embed_stop)`. The Linux port also quits SDL there (`PortWindowShutdown`), as at the end.
  Those returns are: EXIT, Escape or the close button in the selection window, a failed `rsINITIALIZE`, no window, and
  a renderer that didn't start. On Windows they also include the dialog's EXIT and the restart for another renderer,
  both through `rsRWINITIALIZE`.

**Learned.**
- **The cause.** `gtasamf_embed_start` registers `atexit(gtasamf_embed_stop)` first. Then it makes two function-local
  statics: the mods' session (`mods_session.cpp`'s `static State s`, which owns the `ModManager` by `unique_ptr`) and
  the UI (`ui_embed.cpp`'s `static Ui ui`). exit runs its handlers in reverse order, so it destroys those statics
  before it calls `gtasamf_embed_stop`. That stop then runs `mods::session::stop()`, which finds `s.manager` still set
  and stops and deletes the freed manager a second time. glibc says "double free or corruption (!prev)" and aborts.
- **Why only some builds crash.** libstdc++'s `~unique_ptr` stores null after the delete, but the object's life is
  over by then, so an optimiser may drop that store. clang 23.1.5 at -O2 does (its `State::~State` tail-jumps to
  `operator delete`); clang 21.1.8 (the nix shell's, CI's) and 22.1.8 keep it, and gcc 16 drops it too. The reporter's
  Arch build is clang 23's, so every EXIT crashed there. On our clang 21 builds the stop found null and did nothing.
  MSVC's STL never stores null in `~unique_ptr`, so the Windows exes had the same dangling pointer on their early
  returns.
- **The report's backtrace** has the same shape as one from a clang 23 build of the reported commit (aff843ab3).
  From exit's handler: `gtasamf_embed_stop` → `CoreSession::stop_guarded` → `CoreSession::stop` →
  `mods::session::stop` → `ModManager::~ModManager` → `~deque<Notification>` → `free`. The offsets differ from the
  report's only by the libraries.
- `GTASA_PORT_SELECT=show` doesn't keep the window up: in the window it's taken as OK after the first frame. A fresh
  user folder (no `SkipDeviceWindow`) shows the window with no variable.
- gtasamf's own order is still fragile: anything that leaves it to its atexit stop after it has started can crash the
  same way. Every return in `main` and `WinMain` now stops it first. A fix in gtasamf itself (the statics, or the atexit
  registered after them) is for its repository.

**Checked** (Xvfb, scratch HOME, XDG_* and GTASA_USER_DIR, bwrap with no /dev/input or /run/udev, a fresh user folder
so the window shows):
- **BEFORE**, aff843ab3 built for x86-64 with clang 23.1.5: closing the window with Alt+F4 through openbox (the close
  button's `SDL_WINDOWEVENT_CLOSE`), and with SIGTERM (SDL's quit), both end in SIGABRT, exit code 134, and a crash
  report.
- **AFTER**, this branch with clang 23.1.5: both end with gtasamf's SHUTDOWN line, exit code 0 and no crash report.
  OK in the window (`GTASA_PORT_SELECT=ok`) still runs into the game (states 0 5 6 7) and exits 0.
- The i386 and x86-64 builds with the nix shell's clang 21 build with no warning, and clang-tidy finds nothing in
  osw_linux.cpp. The Windows exes are built by gates.
