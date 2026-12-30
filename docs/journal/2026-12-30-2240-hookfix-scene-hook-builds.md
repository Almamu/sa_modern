# 2026-12-30: the scene hook builds again (#6065)

**Done.** `port/linux/tools/scene-hook.patch` builds on main again. verify.yml only checks that it applies, and two
changes on main had stopped it building:
- **`MoveMemory`:** Game.cpp's hook block includes `<windows.h>` in the middle of the file. Its `MoveMemory` macro
  (Windows' and the port's) then broke the `CMemoryMgr::MoveMemory(...)` calls after it. The include is now followed
  by `#undef MoveMemory`.
- **`gBenchCommands`:** the headless build (`-DGTASA_PORT_WINDOW=headless`, which `save-roundtrip.py full` uses) has
  no render queue, so `gBenchCommands`, defined in the patch's RQDraw.cpp hunk, was missing at link time. It's
  defined in Main.cpp's hook block now, next to `gBenchStamp`.

**Learned.** `tests/saves/full.txt` no longer matches main's own build on the release's files, in the SCRIPTS block
of all three reference saves.
- The expectations were written on 2026-12-25 with sa_scm_sources a74b952, and with those scripts main still gives
  every committed block.
- Today's scripts change only two values the block takes from the loaded main.scm, which no build reads back:
  - `NumberOfMissionScripts`, 135 -> 151 (#5954's two-player games);
  - `MainScriptSize`, 196155 -> 196909 (#6139, sa_scm_sources#34).
- Nothing else in the 84 blocks differs. Writing the expectations again is left for the user to do or approve.

**Checked.**
- The new patch applies to main.
- The hooked x86-64 headless and Vulkan builds compile and link.
- The Vulkan build's Grove Street scene runs to ready.
- `full` on the release's files runs to the end.
