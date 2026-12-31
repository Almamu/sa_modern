# 2026-12-31: where PS2 Visuals' extra draws and CPU time go (#5791)

**Done:**
- Measured why PS2 Visuals costs more in the street scenes (the bench of
  2026-12-31-1417-bench-ps2-visuals-shadows-streaming.md: +48% at San Fierro downtown, 1,465 to 2,295 draws).
- How: a scratch build of main with the scene hook. It could turn each PS2 Visuals path off on its own (an environment
  bit mask around `GetPS2Visuals`), and it timed and counted the draws of each path's code a frame. Vulkan,
  2560x1440, Shadow Quality 4, the user's sa.ini read only, as the bench.
- Two cuts of waste, the same draws in the same order with the same state (#5791's pull request):
  - **The car's passes share their state.** A car mesh's PS2 passes (the environment map and the specular map) are
    drawn by one `PortPipeDrawMeshShinePS2` call. The pass state is set once and put back once, not around each
    pass.
  - **No set-up for meshes the faint pass skips.** A mesh that PS2 Visuals' faint alpha pass leaves out
    (`RxOpenGLMeshInstanceData::FaintAlphaPassSkips`, perf1's test that `DrawStored` already made) isn't set up
    either. This covers the building pipelines and the default all-in-one node. Before, each such mesh set its
    texture, blending and colour, and then drew nothing.

**Learned:**
- At San Fierro downtown, nearly all of the extra draws are the PS2's own car shine. Every car material with a MatFX
  environment map is drawn again for its environment map and again for its specular map, as additive passes, as the
  PS2 draws them (VehicleShinePS2.h).
  - That's about 1.4 passes for each such mesh: 540-560 draws a frame for 35-50 cars, and 0.41 ms of the main
    thread.
  - With the shine off alone, the draws and CPU time were PC's.
- The scene's traffic jams up in view: 38 cars at the start of a 20 s run, 52 at the end. So its cost grows during
  each run, and differs from round to round. PC's own draws went from 1,220 to 1,566 between rounds. The rest of the
  bench's +830 draws is more cars in view in those rounds.
- What each path costs a frame, from the timers: main-thread CPU, and draws over PC's. Its GPU time can't be told
  apart in these CPU-bound scenes, which are 60-65% GPU busy.

  | path | SF downtown | LS downtown |
  |---|---|---|
  | car shine passes (VehicleShinePS2) | +540-560 draws, 0.41 ms | +8, 0.01 ms |
  | the PS2 alpha test's faint pass (#5988) | +47, 0.05 ms | +246, 0.24 ms (about 0.1 ms of it set up 310 meshes that drew nothing) |
  | building lighting (BuildingLightingPS2) | none; the same cost a mesh as PC's | none; the same cost a mesh |
  | building environment map pass | none: no building in either scene has one; 0.02 ms of checks | none; 0.08 ms of checks |
  | plants and grass (the PS2's distances) | none | none |
  | post effects | +8, under 0.01 ms; about 1 ms of GPU time at 2560x1440 (Chiliad, GPU-bound) | +9, under 0.01 ms |
  | coronas, timecycp.dat, no 140 alpha reference, the rest | nothing beyond the runs' noise | nothing beyond the noise |

- The two cuts take out about a third of the blend and depth-write changes at San Fierro downtown. At Los Santos
  downtown and Grove Street they take out about 470 texture selects and 350 blend changes a frame.
  - The frame time gain is within the runs' noise: 0.01-0.04 ms less of the scene phase at equal draws, over three
    alternating rounds.
  - The frames are the same: `bench.py shots` and `compare` against main, with and without traffic.

**Decided:**
- The draws are the PS2's look, so they stay. One draw for both of a mesh's passes would need a new shader variant
  in every backend (and Direct3D's DXBC tables). It would also need the framebuffer's rounding after each pass
  emulated to give the same pixels, so it wasn't done.

**Next:**
- If the car shine's cost matters: one draw for both passes, as above, checked pixel for pixel on each backend.
