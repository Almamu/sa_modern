# 2026-12-30: ovl1, the performance overlay (#6075)

**Done.** The user asked for "all the statistics" of the limit and streaming work (#6062-#6066) and the renderer work
(the shadow map, instancing, the Direct3D renderers) on screen. The approved design is in #6075.
- **The overlay** (`src/Game/Core/PerfOverlay.cpp`). It's drawn with the game's own CFont and CSprite2d, so it works
  the same on every renderer, and it's placed and scaled as the HUD is (HUD Aspect, HUD Scale). It sits on the right,
  in the middle, clear of the radar, the help box, the money and the stars. It's shown during play only.
  - **Simple:** FPS, the frame time, the slowest frame of the last second, a graph of the last 120 frames, the main
    thread's time, the render queue thread's time and the GPU time.
  - **Detailed:** adds the streaming, the process's memory, the renderer, and a second column of 28 pools and lists,
    each as used / peak since the level was chosen / size, yellow from 80% and red from 95%.
- **Turning it on:** Display > Other's **Performance Overlay** row (Off, Simple, Detailed), sa.ini's `[Display]
  PerfOverlay`, and **F9** to cycle it. F9 is `[Bindings] PERF_OVERLAY`: keyboard keys only, and not one of the game's
  59 actions, so `gta_sa.set` imports don't change. F9 is a key PC's Controls menu never lets an action take.
- **The renderer's figures** come through one new render-set function, `PortRendererGetStats`, with
  `PortRendererStatsWanted` beside it (`port/linux/platform/renderer_stats.h`). RWMBR's renderers fill them from
  the render queue, and D3D9's from its own driver.
  - Draws, triangles and instanced draws and copies are counted where they're queued (`RQDraw.cpp`), and in D3D9 at
    every `DrawPrimitive` (`rwcore.h`'s `_rwD3D9CountDraw`).
  - The main thread's waits on the render queue's thread and that thread's sleeps reuse `$GTASA_PORT_RATE`'s
    timing points. They're timed while the overlay is shown, as totals the overlay takes differences of.
    `rqRateSwap` is a total now, and the rate trace takes its difference.
  - **GPU time, with a frame or more of latency and never a wait.** No timestamps are written while the overlay is
    off.
    - Vulkan: a query pool per frame slot, read after that slot's fence.
    - Direct3D 12: a timestamp heap and a read-back buffer, read after the fence.
    - Direct3D 11 and D3D9: disjoint and timestamp queries in a ring of 4, read without a flush.
    - GL: GL 3.3's `glQueryCounter` or ES's `EXT_disjoint_timer_query`, in a ring of 4, checked with
      `GL_QUERY_RESULT_AVAILABLE`.
    - Metal: the command buffer's `GPUStartTime` and `GPUEndTime`.
  - The shadow map's caster passes get GPU marks too: a new render queue command, `rqGpuMark`, which GL and Vulkan
    write and the others skip.
  - The pipelines made at a draw, and the draws that found theirs, are counted by Vulkan and Direct3D 12.
- **Small accessors for the counts**, as the coordination asked:
  - `CLinkList::GetNumUsed` and `GetNumFree` (libGTASA's names), `CVisibilityPlugins::GetAlphaListUse` and
    `CRenderer::GetNoOf*`;
  - `CShadows::GetNumStoredLastFrame` and its static, permanent and poly bunch counts, and
    `CShadowMap::GetNumCasters`;
  - `CExplosion::GetNumActive`, `CFireManager::GetNumOfFires`, `FxManager_c::GetNumFreeParticles` and
    `FxMemoryPool_c::GetUsed`.
  - Nothing in `src/Game/Task` or `src/Game/Control` changed (cast1's refactor): the task and event pools are read
    through `CPools`.
- **Texts:** sa_data_files' `FED_POV`, `FED_OVS`, `FED_OVD` and 56 `POV_` labels, in all five languages.
  `FED_POS` was taken: PC's "Screen Position" has its hash.
- `port/linux/tools/scene-hook.patch` is brought up to date: its `RQDraw.cpp` and `Idle` hunks didn't apply any more.

**Checked.**
- Linux x86-64 port, built with `-DGTASA_PORT_WERROR=ON`. Vulkan (RADV) and GL ES 2 (radeonsi), 1920x1080, in
  headless sway under bwrap with scratch HOME, XDG folders and GTASA_USER_DIR, and no input devices.
- The scene hook's ls-downtown scene with its traffic, the HUD kept, and Shadow Quality High.
- The test pad pressed F9 twice in play: Off, then Simple, then Detailed, each shot after 6 s. sa.ini held
  `PerfOverlay=detailed` afterwards.
- The menu row was set in the PlayStation 2 style's Display > Other with the test pad's arrows.
- The GPU times came in on both renderers: Vulkan 4.2 ms a frame and 1.7 ms for the shadow map, GL 34.6 ms.
  GL's is from the frame's first command to its last: in immediate mode, a CPU-bound frame counts its wait too.
- **Cost**, from the scene hook's phase times on ls-downtown under a loaded machine (load about 100):
  - Idle's "other" phase (where the overlay draws): 0.00 ms Off, 0.13 ms Simple, 1.03 ms Detailed. Detailed prints
    about 165 strings a frame.
  - The pools and lists are walked four times a second, Detailed only.

**Next.**
- The Windows renderers (D3D9, D3D11, D3D12) and Metal only build in CI here: their GPU timing hasn't been seen
  running.

**Later the same day.** stream1's #6066 merged with `CStreaming::GetStats`, and main was merged in. The streaming
rows now show everything: the budget (Auto or fixed), the memory used of it, the requests, and the evictions,
re-requests and waits a second. The rates are taken between the pools' counts, four times a second. Two more labels
were added for it, `POV_AUT` and `POV_THR`.

**Then, the project's conventions** (the user's requirement, through the coordinator):
- No system call stays in the game's code. The process memory rows are taken out for now. They come back through
  the platform layer's `psGetMemoryInfo` (stream1's, #6066) once it has the process's resident size.
- The overlay's clock is CTimer's performance counter, `CTimer::GetPerformanceCycles` (new). `GetCurrentTimeInCycles` counts from the last Update and leaves out the times CTimer is suspended, so it read 400 fps on a 30 fps frame. It reads sa.ini
  through `UserSettingsGetNamed` and `UserSettingsSetNamed`.
- `CPerfOverlay` keeps its state as `ms_` statics, with private methods.
- The shadow map's caster counts are `CShadowMap`'s, and the stored shadows' count is `CShadows`'.
- The panels' heights are measured from their text: the columns are laid out once without printing, then the last
  line's glyphs (taller than its line) and a bottom margin are added. The user saw the last line run out of the box.
- Moving the render queue's counts into `RenderQueue::stats` crashed Vulkan at start (e07ec9c9b): its device opens,
  and begins a frame, before the queue exists. The backends now go through null-safe helpers (`RQStatsWanted` and
  the rest).
- The Memory rows are back once #6085 merged, read through `psGetMemoryInfo`: `processResident`, and on the 32-bit
  builds `totalAddress - availableAddress` of `totalAddress`. The streaming rows use `CStreamingStats`' new
  `m_` names.
- **VRAM** (the user's request): the GPU's memory in use of its total, in Simple and Detailed. It comes through a
  new backend entry, `PortRendererVideoMemory` (`RQBackend.h`), and the render sets' `PortRendererGetVideoMemory`.
  - Vulkan: `VK_EXT_memory_budget`.
  - Direct3D 11 and 12: DXGI's `QueryVideoMemoryInfo`, with the dedicated memory as the fallback total.
  - Metal: `currentAllocatedSize` of `recommendedMaxWorkingSetSize`.
  - GL: `NVX_gpu_memory_info`, read on GL's own thread at the swap and kept.
  - Direct3D 9: `GetAvailableTextureMem` as an approximate total.
  - It's read four times a second and never waits on the GPU. Whatever a renderer can't tell shows "-": GL on Mesa
    (no NVX) shows it all as "-".
