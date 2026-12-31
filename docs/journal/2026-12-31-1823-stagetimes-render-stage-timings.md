# 2026-12-31: stagetimes, each render stage's CPU and GPU time in the performance overlay

**Done**
- The user asked for the render statistics to show what each render stage takes. The detailed performance overlay
  (#6075) now has a table of the frame's render stages above its pools: each stage's time a frame on the main thread
  (CPU), the render queue's thread (RT, where the renderer has one) and the GPU, and its draws, averaged over half a
  second, in render order, the most expensive render stage in yellow, the frame's sums under them.
- **The stages** (renderer_stats.h's `PortRenderStage`, docs/settings.md's `PerfOverlay` row says what each takes
  in): Update (from the frame's start: CGame::Process, the render lists, PreRender), Shadow map (CShadowMap::Update,
  every cascade), Sky and clouds, World (roads, buildings, objects, plants, breakable glass, a mirror's reflection),
  LODs, Peds and vehicles, See-through (the sorted list's other entities, the alpha edges' second pass, the draw-last
  list, PS2 Visuals' faint-alpha entities, both passes), Water, Shadows (stored, static, stencil), Effects, Post effects
  (CPostEffects, the motion and speed blur, Render Scale's filter), HUD and 2D, This overlay, Present and wait (the
  screen's last pass, the swap, the frame limit). The boundaries are `CPerfOverlay::SetStage` calls in Main.cpp's Idle,
  RenderScene and RenderEffects. Where a stage's entities are drawn among another's, `SetEntityStage` switches per
  entity: a ped in RenderEverythingBarRoads' loop, a vehicle or ped in the sorted lists (RenderOrderedList), an entity
  drawn with the PS2 alpha test; at most 448 such switches a frame (the way back is always marked), within the
  renderers' 512 marks.
- **CPU**: the main thread's counter at each mark, so the stages add up to the frame. **RT**: the queue thread's
  `RQStats::StageRun` at each mark (rqGpuMark with `RQGM_Stage + stage`), its time less its sleeps. **GPU**: a
  timestamp at the frame's start, at each mark and at its end, each stretch added to its stage
  (`RQStageFrame`, `RQStatsGpuStages`), read when the frame's slot comes round again (Vulkan, Direct3D 12: after its
  fence) or a few frames later if ready (GL, Direct3D 11 and 9), never waited for:
  - Vulkan: a query pool of its own, `vkCmdWriteTimestamp`;
  - Direct3D 12: a timestamp query heap of its own, resolved into a read-back buffer at the swap;
  - Direct3D 11: a ring of `TIMESTAMP` queries inside a `TIMESTAMP_DISJOINT`;
  - OpenGL 3.3's `glQueryCounter`, GL ES's `EXT_disjoint_timer_query`;
  - Direct3D 9: `D3DQUERYTYPE_TIMESTAMP` queries at the marks, inside the frame's existing `TIMESTAMPDISJOINT` /
    `TIMESTAMPFREQ` pair (the user asked for GPU times on Direct3D 9 too);
  - Metal: none (Apple's GPUs sample counters only at an encoder's boundaries; a stage is drawn inside one), so no GPU
    column; the RT column is there.
  Each backend's stage timer is a block of its own next to the frame timer (#6075's), so the shadow map's D3D11/12 work
  (wt-smapd3d) and this touch the same `RQ_Command_rqGpuMark` only.
- **Off**: one test of `ms_bStagesOn` at each stage's place and per entity in the loops; no marks, no queries.
  `PortRendererStatsWanted` takes 2 for "the stages too", only at Detailed or for the bench.
- **bench.py**: `run --stages` (`$GTASA_SCENE_BENCH_STAGES`, scene-hook.patch) adds the stages to each frame's line
  after an `S` (main thread ms, RT ms, GPU ms and the GPU's frame count, draws); `report` prints each scene's stage
  table.
- **Texts**: the heading, the draws column and the 14 names in all five languages, sa_data_files#44.

**Checked**
- Linux x86-64 (warnings as errors), i386, format, tidy (the changed units), check-system-calls, ctest (crash_notice
  fails here only because the sandbox's nix shell has no `mv`/`rm`, unrelated). The Windows exes built by gates
  (workflow_dispatch of a scratch branch with the hook) and ran under wine on this host's RX 5700 XT: Direct3D 12
  (vkd3d), Direct3D 11 and 9 (wined3d) all fill the GPU column, and the stages add up to the frame (wined3d's
  Direct3D 11 runs at about 1 fps in SF downtown with the overlay off too).
- Shots (Vulkan and GL at Grove Street and SF downtown, PS2 Visuals off and on, Shadow Quality Very High) in the wiki's
  images/stagetimes/.

**Learned**
- On GL the GPU column of a stage includes the GPU's wait for the driver's submission (GL has no command buffer to
  time), so a CPU-bound stage looks GPU-heavy there: compare with the RT column.
- The car shine (PS2 Visuals' too) is drawn mesh by mesh inside each vehicle's draws (and in one draw with wt-shine1),
  so it can't be a stage of its own without two timestamps per mesh: it's in Peds and vehicles; its cost shows by
  turning PS2 Visuals off and on.
