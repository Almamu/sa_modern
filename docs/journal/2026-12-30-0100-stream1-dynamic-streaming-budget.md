# 2026-12-30: the streaming memory budget sizes itself (#6066, stream1)

**The request.** #6066 (from the limit-adjuster comparison; #6061's outside request for 512 MB / 1 GB / 2 GB / 4 GB /
Auto): replace the fixed `[Game] StreamingMemoryMB` (512 by default, at most 1024 on 64-bit and 512 on x86) with a
budget that sizes itself from the machine and the data, and tie the vehicle models kept loaded to it. #5998 (RoSA at
1 GB: a purple grid on distant geometry, then a crash) is the acceptance test. The user approved the design note
(2026-12-29: "a decent target, let's go with it"). The Open Limit Adjuster was only read for its approach (a budget
that follows the free address space and gives memory back); nothing was taken from it.

**Done**
- `[Game] StreamingMemory`, `auto` (the default) or a fixed number of megabytes. The menu row comes in its own pull
  request, after #6071's pages.
- Auto's sizes are in `src/Game/Renderer/StreamingBudget.{h,cpp}`. That unit doesn't touch the game, so
  `port/linux/tests/streaming_budget.cpp` tests it on made-up machines and reads the real one.
  - **Start:** 512 MB, or two fifths of the images' files if that's more. It never goes past the images' whole size,
    4 GB (64-bit) or 1 GB (32-bit), or what the free memory allows.
  - **What the free memory allows:** the memory above a headroom of 2 GB (or an eighth of the machine's memory if
    that's more), shared at half, since each byte of IMG data costs one to two in RSS and VRAM. On 32-bit builds the
    address space above a 768 MB reserve counts the same way.
  - **Growth:** once a second (`CStreaming::UpdateMemoryBudget`, from `Update`), the budget grows by a quarter (at
    least 64 MB) when the streaming was starved. Starved means 8 or more files asked for again within 5 s of the budget
    letting them go (`gLetGoAt`, noted by `RemoveModel` during `MakeSpaceFor`), or `MakeSpaceFor` finding nothing to
    let go.
  - **Giving memory back:** below three quarters of the headroom, or under 512 MB of free address space on 32-bit, the
    budget falls by the shortfall (to 256 MB at least).
  - **Stepping down:** a smaller budget (Auto's, or a smaller fixed choice) is reached 16 MB a frame, the least used
    first, so no frame stalls on it.
- `ms_memoryUsed` and `ms_memoryAvailable` are 64-bit (they were PC's int32 and uint32), as are the eviction
  functions' byte counts, so 4 GB fits. Nothing saves them.
- `[Game] StreamingVehicleModels` is now `auto` (one model per 5 MB of the budget: 102 at 512 MB, every model from
  about 1060 MB, following the budget as it changes) or a fixed count.
- **Old sa.ini files** (`UserSettingsUpgrade`, at load, once). Every sa.ini since #5708 has `StreamingMemoryMB=512`
  written, the old default, so 512 (or a value it can't read) becomes `auto`. A smaller value becomes `512`, and a
  bigger one the nearest of 1024, 2048 and 4096. The old key is removed. In the same file `StreamingVehicleModels=100`
  (the old default) becomes `auto`, and another count is kept. `ctest -R user_settings` covers it.
- The log says each change (`streaming: memory budget N MB (why; used, vehicle models)`), and
  `GTASA_STREAMING_TRACE=1` adds a line a second (budget, in use, let go, asked for again, nothing to let go,
  requested).
- `CStreaming::GetStats(CStreamingStats *)` for ovl1's performance overlay: `budgetBytes`, `autoBudget`, `usedBytes`,
  `requestsInFlight`, `bigModelLoading`, and the totals `evictionsTotal`, `thrashTotal`, `waitsTotal` and
  `waitNsTotal`. The waits are the main thread's `CdStreamSync` and `CdStreamWait` calls in streaming.cpp.
- docs/settings.md's two rows.

**Measured** (x86-64 and i386 ports, RX 5700 XT, Vulkan/GL ES, 1920x1080, the user's sa.ini read only: Draw
Distance 4, DrawDistanceToFog; tools/bench.py's fly-ls with `GTASA_SCENE_MOVE`, `--trial`. The machine was loaded by
another job the whole time (load average 110-120 on 24 threads), so frame times are only indicative)
- **1.0's data, 140 m/s over LS for 60 s:** Auto starts at 512 MB (the images are 1042 MB), as before, and the flight
  uses 309 MB with nothing let go. Nothing changes with 1.0's data.
- **A synthetic texture pack.** In a scratch copy of the data (never deps/game), gta3.img was rebuilt with every DXT
  texture tiled 4x (up to 2048 px): 5.4 GB of images. Auto started at 2165 MB.
  - 85 m/s for 60 s: 2068 MB used, nothing let go.
  - 70 m/s for 110 s against main at `StreamingMemoryMB=1024` (#5998's setting): 2154 reads, 1426 MB read and 1.7 s
    waited on the CD stream, where main made 3746 reads, read 1926 MB and waited 2.5 s (it was letting models go and
    reading them again).
- **Growth** (a scratch-only override started Auto at 512 MB on the pack): it grew 512, 640, 800, 1000, 1250, 1562 MB
  over 8 s of re-reads (10-326 a second), then nothing was read again and it stayed at 1562.
- **i386** (the 32-bit port, the pack, 110 s): Auto started at 1 GB, the 32-bit builds' most (the address space had room for more), and stayed there full (1023 MB in use), letting 3798 files go. The process's address space peaked at 1.05 GB (VmPeak) of its 4 GB, with 310 MB resident
- **#5998.** Main and this branch both draw the checker for 101-124 of the pack's TXDs. That isn't the budget: the
  ports' texture reader misreads a texture whose mip chain stops before 1x1 (#6076, its own pull request). No crash
  in any of the runs.

**Next**
- The menu row (Display > View Distance's Streaming Memory: Auto, 512 MB, 1 GB, 2 GB, 4 GB) once #6071 merges.
- #6076's fix for the checker.
