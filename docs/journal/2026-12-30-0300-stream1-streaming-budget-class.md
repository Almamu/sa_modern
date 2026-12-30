# 2026-12-30: CStreamingBudget, and the machine's memory from the platform layer (#6066, stream1)

**The request.** The user's review of #6077:
- The budget's functions follow the codebase's nomenclature and structure, as a class like CStreaming.
- The machine's memory comes from the platform code.
- Every variable lives with its owner, with no loose globals.
- No behaviour change.

**Done**
- **`CStreamingBudget`** (`Renderer/StreamingBudget.{h,cpp}`) replaces the `StreamingBudget*` functions, with static members as CStreaming and CTimer have:
  - its sizes: `ParseChoice`, `ParseVehicles`, `GetHeadroom`, `GetMost`, `GetStart`, `GetShortfall`, `Step`, `GetVehicleModels`;
  - its state as `ms_` members: the sa.ini choices, the target, the trace switch, and the second's and the run's counts of files let go, asked for again, and found with nothing to let go;
  - `Int32`/`Int64`/`UInt32`/`bool8`.
- **Owners of the other state:**
  - CStreaming keeps `ms_memoryUsed` and `ms_memoryAvailable`, applies the budget (it lets models go and reads sa.ini), and gained `GetImagesSize` and `ReadMemoryChoice` in place of file-scope helpers.
  - Each file's time of being let go is `CStreamingInfo::m_letGoAt` (the structure goes from 20 to 24 bytes; nothing saves it).
  - The main thread's read waits are the CdStream code's own: `CdStreamGetWaits`, counted in `CdStreamSync` and `CdStreamWait` by eecdstream_osw.cpp and cdstream_linux.cpp, where streaming.cpp wrapped the calls before.
- **`CStreamingStats`** has the codebase's member names (`m_nBudgetBytes`, `m_bAutoBudget`...).
- **The machine's memory** is the platform layer's `psGetMemoryInfo(PsMemoryInfo *)` (`skeleton/platform.h`, next to `psTimer`):
  - Windows: osw.cpp (`GlobalMemoryStatusEx`, `K32GetProcessMemoryInfo`).
  - Linux: `port/linux/platform/memory_linux.cpp` (`/proc`).
  - macOS: `memory_macos.cpp` (`hw.memsize`, `host_statistics64`, `task_info`).
  - It also gives the game's resident set (`processResident`), which ovl1's performance overlay asked for.
  - src/Game has no OS header or OS `#ifdef` for it.

**Checked**
- `ctest -R "user_settings|streaming_budget"` passes on x86-64 and i386: the same cases, with `psGetMemoryInfo` read on the machine (resident set included).
- The x86-64 build with `-DGTASA_PORT_WERROR=ON`, the i386 platform layer and tests, and `tools/format.py --check`. The Windows exes and macOS are built by CI.
- The fly-over's budget decisions, main against this branch: the same. Setup: the synthetic texture pack (5.4 GB of images), fly-ls at 70 m/s for 110 s, with a scratch-only start at 512 MB so the steps show. Audio was off: `ALSOFT_DRIVERS=null`, `SDL_AUDIODRIVER=dummy`, and an outer bwrap with an empty `/run/user/1000`.
  - Both builds grew 512, 640, 800, 1000, 1250, 1562 and 1953 MB, for the same reason each time ("the streaming was short of it").
  - The vehicle limits were the same (102, 128, 160, 200, then 212).
  - The MB in use at each step differed by 1 to 8 MB, the run-to-run timing.
