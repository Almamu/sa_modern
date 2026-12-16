# 2026-12-16: the Draw Distance setting to 4.0, and the map drawn out into the fog (#5729)

**Done**
- The Draw Distance setting (`CRenderer::ms_lodDistScale`) goes to 4.0. It was 6.0 for a while, and the user took it
  back to 4.0 for the frame rate. sa.ini's `DrawDistance` takes 0.925 to 4.0. The slider in both menus keeps PC's 16
  steps to 1.8, then goes on in steps of 0.2 (`Frontend.cpp`'s `LodSliderPosition`).
- `ScanWorld`'s near sector scan reaches 300 m × the setting / 1.8 above 1.8, never past the far clip.
  `SetupEntityVisibility`'s fade at the scan's edge moves with it (`CRenderer::SetupDrawDistances`, `ms_fSectorScanDist`),
  and `RequestModelsAhead` scans as far.
- sa.ini `[Display] DrawDistanceToFog` (default 1, no menu row) raises every map entity's draw range
  (`CRenderer::GetFogDrawDistance`).
  - Each entity is drawn out to where it's 4 px on screen less the fog's share of it (16 px for a detailed model in
    place of its LOD), or to the far clip if nearer. The far clip is where CTimeCycle's linear fog is whole.
  - This covers what has no LOD, the LODs, and the detailed models in place of their LODs.
  - The renderer, `ShouldModelBeStreamed` and the eviction test use the same distance.
  - The fog and the far clip stay PC's.
- The map's streamed IPLs load as much further out as the scans reach past 300 m (`CRenderer::GetIplLoadMargin`, at most
  1200 m, main map only, `CIplStore::SetIplsRequired`). PC loaded one within 200 m (350 m) of its bounds.
- With DrawDistanceToFog, a procedural object (procobj.dat) fades in over 70-90 m. It only exists within the plant
  manager's 100 m.
  (Note, #5734: it didn't. The fade's alpha, `CVisibilityPlugins::CalculateFadingAtomicAlpha`, still took PC's range, so
  past it the alpha went below 0 and wrapped round: these, and everything drawn past PC's range, were drawn at random
  alphas. Fixed by vkflk2, docs/journal/2026-12-16-1752-vkflk2-fade-alpha.md.)
- Larger lists and pools:
  - the render lists 8000 (PC 1000), and the LOD render list its own 8192 (PC: 1021 in `PC_Scratch`), with guards;
  - `ms_rwObjectInstances` 16000 (6000);
  - matrices 16000 (900);
  - PtrNode singles 200000 (70000) and doubles 20000 (3200);
  - buildings 32000 (13000; `IplDef`'s indices are int16);
  - dummies 16000 (2500).
- An IPL whose instances don't fit is skipped (asked for again) instead of crashing. The further IPLs load only while
  the pools have room. Both are logged on stderr, rate-limited, with totals at shutdown.

**Learned** (sbud2/rng1's harness: x86-64 port, RX 5700 XT offscreen, the "Management Issues" save, a draw-distance pass
logging each map entity drawn that wasn't drawn in the last second, keyed by model and place)
- What appeared in clear air at PC's 1.8 was mostly LOD-less props, trees and buildings at their own range (about
  210 m), and LODs. Raising the setting alone moves that point out (440 m at 4.0) but, in LA's fog (100-800 m), most
  of it is still in clear air. That's why the user saw little difference between 4 and 6.
- Drawing everything to the far clip left three sources in clear air:
  - detailed models taking over from their LODs;
  - whole IPLs loading at 200-450 m;
  - procedural plants at about 100 m.
  The first two are fixed here. The plants can't be, without the plant manager's range (`PLANTMGR_LOCTRI_RANGE`, 256
  triangles): follow-up.
- PC's pools are sized for PC's range. Loading IPLs 500-1200 m further out filled the dummies (2500), the PtrNode
  doubles (3200) and the static matrices (900). The matrices were the user's crash: `AllocateStaticMatrix` with list
  1 empty.
- Drawing everything to the far clip cost a lot over a city: an LS flight at 2560x1440 on Vulkan drew 938 entities
  at 80 fps, against PC's 190 at 268 fps. perf shows draw submission only, nothing of the pools, the IPLs or the scan
  (0.4 ms). Most of the extra was small LOD-less things far away. With the 4 px / 16 px rule: 473 entities, 120 fps
  (4.0 without the fog setting: 332, 151 fps).
- `TheCamera.LODDistMultiplier` is 1.0 while the level's IPLs load, so the big-building test in
  `AddBuildingInstancesToWorld` doesn't depend on the setting.

**Next**
- The plant manager's range for procedural objects (#5729's follow-up), if the user wants it.
- Not checked: the Windows exes (the same code).
