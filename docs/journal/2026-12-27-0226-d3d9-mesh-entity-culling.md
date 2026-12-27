# 2026-12-27: D3D9 per-mesh and entity box frustum culling (`experimental/more-performance`)

**Done:**

- `src/RenderWare/driver/d3d9/D3D9pipe.c`: `_rxD3D9Instance` computes and caches
  per-mesh local bounds in `RxD3D9InstanceData` (`meshBBox`/`meshSphere`).
  Atomics cache bounds only when `numMorphTargets == 1` and the geometry is
  not `rpD3D9GEOMETRYUSAGE_DYNAMICPOSITIONS`; skinned meshes in
  `skind3d9instance.c` mark themselves non-cullable (`radius = -1`).
  `_rwD3D9MeshVisible` tests the AABB against the world-sector frustum planes
  (world-space vertices) or transforms the bounding sphere by the atomic LTM.
- `_rxD3D9DefaultRenderCallback`, `_rxD3D9VertexShaderAtomicAllInOneNode` and
  `_rwD3D9VertexShaderWorldSectorAllInOneNode` skip meshes outside the frustum
  before changing material/texture/shader state or issuing draws.
- `src/Game/Core/Entity.cpp`: `CEntity::GetIsOnScreen` keeps the existing
  sphere test, then for entities with bound radius >= 12 tests the model
  bounding box (8 transformed corners against the camera's side/top/bottom
  frustum planes and near/far range) in the main and active mirror camera.
- Monitor counters `culled_meshes` and `culled_entities` count skipped
  meshes/entities per frame.

**Learned:**

- The first culling build (`a7f550704`) crashed on the laptop during the intro
  transition (`0x41a5d9` in `D3D9MeshComputeBounds`, reading vertices via
  `mesh->indices[n]`). The loop used `instancedData->numIndex`, which is larger
  than the source `mesh->numIndices` after a triangle strip is converted to a
  triangle list, so it read past the source index array. `c8fcae8ae` iterates
  `mesh->numIndices` (the source count) and skips indices >= vertexCount; the
  same build then ran the intro, cutscene skip and open-world walking/spinning
  without crashing.
- Per-mesh culling contributes only a few skipped meshes in wide street views
  (the sector-level frustum test already removes most offscreen geometry) but
  reaches 25 meshes/frame when looking along walls and building sides where a
  visible sector holds several meshes outside the view; entity box culling
  skips ~15-35 large entities per frame.
- On the GeForce 310M laptop (800x600 windowed, D3D9, RenderScale 1.0, VSync
  on), world gameplay samples (`game.state=9, menu=0, cutscene=0,
  draw_calls>500`) gave:

  | run | samples / frames / time | weighted FPS | dt mean / median | draws | primitives | state total | cull mesh / entity |
  | --- | --- | --- | --- | --- | --- | --- | --- |
  | baseline (`sa_perf_world.jsonl`, no culling) | 63 / 2720 / 64.1 s | 42.45 | 27.32 / 22.43 ms | 3302 | 370,783 | 9523 | 0 / 0 |
  | culling (`sa_perf_cull2.jsonl`) | 240 / 12157 / 243.3 s | 49.97 (+17.7%) | 20.88 / 20.01 ms | 2685 | 302,419 | 7295 | 9.43 / 21.87 |

  In the matching 3000-3300 draw-call bin the baseline averaged 43.93 FPS
  (23 samples, dt 28.05 ms) and the culling run 49.61 FPS (39 samples,
  dt 20.48 ms). The routes and sample lengths were not identical, so treat the
  overall percentages as a laptop A/B guide rather than a fixed benchmark;
  the overlay screenshots show 60 FPS at 2074 draws with 25 meshes and 28
  entities culled.

**Decided:**

- Keep culling conservative: unknown/dynamic geometry is never culled, and the
  entity box test only applies to entities whose sphere already passed the
  frustum test and whose radius is >= 12.
- The culling is not player-visible (only skips offscreen submission), so no
  before/after image is required for the visual evidence rule.

**Next:**

- More win-win phases from the monitor data: reduce per-mesh state changes and
  redundant full-screen post-effect passes, projected-size LOD/detail fading,
  occluder/portal work, and adaptive RenderScale with sharpening/FXAA.
- Run a repeatable scripted route for stricter A/B numbers before/after each
  optimization.
