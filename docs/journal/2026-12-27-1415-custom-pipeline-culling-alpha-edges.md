# 2026-12-27: Custom-pipeline mesh culling, alpha-edge filtering and draw/state diagnostics

**Done:**

- `PerfMonitor.cpp/.h`: every sample now carries `draw_categories`
  (`world`, `atomic`, `building`, `car`, `im2d`, `im3d`, `vs`,
  `alpha_edges`) and `material_sets`; the summary also lists the twelve
  `D3DRENDERSTATETYPE` ids changed most often (`top_render_states`). This
  showed that in world gameplay 88-90% of draws come from the custom
  building/day-night pipelines (2455 of 2800 draws in the 800x600 run), not
  the world-sector/default atomic callbacks.
- `AlphaEdgesPass.h` + `CustomBuildingPipeline.cpp`,
  `CustomBuildingDNPipeline.cpp`, `CustomCarEnvMapPipeline.cpp` and
  `D3D9pipe.c`: during `CRenderer::RenderAlphaEdges`'s passes, skip meshes
  whose material alpha is 255, prelit vertex alpha is opaque and texture
  raster format has no alpha channel. Those meshes were drawn in the opaque
  pass and would only repeat identical pixels at equal depth. Alpha-edge
  draws dropped from ~47 to ~25 per world frame; the remaining edge draws are
  the genuinely translucent meshes.
- `CustomBuildingPipeline.cpp`, `CustomBuildingDNPipeline.cpp`,
  `CustomCarEnvMapPipeline.cpp`: the custom render callbacks never called the
  per-mesh frustum test (only the default FFP/VS callbacks did). Each mesh is
  now tested against the camera frustum using its cached local mesh bounds and
  the atomic LTM (`_rwD3D9MeshVisible`).
- `D3D9pipe.c`: `_rwD3D9MeshVisible` now tests the oriented mesh box against
  each frustum plane using the plane's support radius
  (`|n dot axis| * extent`), replacing the looser bounding-sphere test for
  oriented atomics. The AABB path chooses the corner nearest the plane along
  its outward normal (`inf` for non-negative normal components, `sup`
  otherwise) so a box is rejected only when fully outside.
- `CustomBuildingPipeline.cpp`, `CustomBuildingDNPipeline.cpp`: world
  building meshes no longer turn vertex-alpha blending/alpha-test off for
  opaque meshes after a translucent one; the scene loops already enable it,
  alpha-1 blending is exact, and leaving it on removes ~900 render-state calls
  per world frame (two state changes per atomic transition).
- Merged upstream `main` (`1e1a60e8a`) into the branch, resolving conflicts in
  the two building pipelines so the PS2 building-lighting path
  (`D3D9RenderBuildingPS2`) still runs before the PC draw and the new culling
  and category hooks stay in both paths.

**Learned:**

- World draw breakdown (`sa_perf_alpha.jsonl`, 159 samples, 8727 frames):
  building 2455.3, car 132.2, atomic 67.1, alpha edges 47.3, im2d 43.6,
  im3d 41.9, vs 12.5 per frame. Building draw/texture submissions are the
  bottleneck, and scene time scales at roughly 4 µs per draw including its
  state/bind calls (scene 6.1 ms at ~1560 draws vs 16.6 ms at ~3850 draws).
- Per-mesh culling in the custom pipelines culls ~186 meshes and cuts ~300
  draws per world frame versus the pre-culling run (`sa_perf_cull3.jsonl`:
  2497 draws, 185.8 culled meshes/frame, state total 6397). The OBB support
  test culls ~193 meshes/frame (`sa_perf_obb2.jsonl`); the sphere test was
  ~186, so the exact OBB is a small further tightening without over-culling.
- The first AABB implementation chose the farthest corner along each plane
  normal (`sup` when normal >= 0), which rejects any box crossing a frustum
  plane, not only fully-outside boxes. It showed an impossible drop (culled
  ~500 meshes/frame while the supposedly tighter OBB showed ~194); comparing
  the two exposed the sign bug. Fixed to the nearest corner; the same
  far-corner selection had been in the earlier `ltm == NULL` world-sector path
  and is fixed too. Never trust a culling improvement without checking the
  bounds math: an over-culling bug can look like a free speed-up.
- Steady vertex-alpha state A/B on the laptop at 800x600: with it on
  (`sa_perf_obb2.jsonl`, 110 world samples / 5936 frames / 111.7 s) weighted
  53.16 FPS, 2731 draws, state render 1240, state total 6952, scene 11.63 ms;
  with the original per-atomic off/on restored (`sa_perf_final2.jsonl`, 106
  samples / 5528 frames / 107.5 s) weighted 51.40 FPS, 2781 draws, state
  render 2141, state total 7944, scene 12.46 ms. Matching 2000-2600 draw bin
  57.40 vs 56.96 FPS; 3000-3300 bin 49.63 vs 48.43 FPS. The state saving
  outweighs the GPU blend/alpha-test cost on this CPU-bound laptop; RGB is
  exact because opaque alpha is 1 and depth writes are unchanged. Kept, with
  the previous blend state behavior documented in the callback.
- The first 800x600 run of the merged build also showed the new building
  culling at the new-game start view: 2946 draws / 169 culled meshes with the
  final code, scene normal; the `final_world_start.png` screenshot shows no
  missing geometry. All tests shut down cleanly via `WM_CLOSE`; `sa.ini` and
  the game files were restored afterwards.
- Fullscreen testing notes: a `Shell_Flyout` ("ms-gamingoverlay") or the game
  window not being mouse-activated swallows synthetic keys; click inside the
  window and dismiss the flyout before sending input. The game can also take
  ~35 s to reach the main menu on this laptop, so wait for a menu sample in
  the JSONL before sending keys.

**Decided:**

- Keep the per-mesh OBB culling and alpha-edge opaque-mesh skip; both are
  conservative and visually identical.
- Keep the steady vertex-alpha state in the building pipelines after the
  laptop A/B showed a net gain; revert only if a future GPU-bound test shows a
  regression.
- Do not report the over-culling AABB run as a result.
- More work is needed to reduce the 2200+ building draw calls; per-draw
  culling and state trimming alone cannot cut them further (static batching,
  atlas/instancing or LOD strategy would be the next major step).

**Next:**

- Investigate batching/merging of the custom building meshes (shared texture
  or model instances) or a safe screen-size LOD strategy, then re-run the
  1366x768 fullscreen A/B against the culling-only `c8fcae8ae` reference.
