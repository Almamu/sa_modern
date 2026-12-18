# 2026-12-17: vehicle windows disappear at some camera angles (#5741)

**Reported** by the user on Vulkan (RADV, 2560x1440, Draw Distance 4, DrawDistanceToFog 1): car windows and the Hydra's
canopy disappear now and then, only at some angles.

**Cause**
- `CVisibilityPlugins::m_alphaEntityList` holds PC's 200 entities: the faded ones (`bDistanceFade`, their last 20 m),
  the draw-last ones and the vehicles, sorted by distance.
- With #5729's Draw Distance above 1.8, the near scan reaches further and several hundred entities fade at once: in Grove
  Street at Draw Distance 4, up to about 730 wanted a place. `InsertEntityIntoSortedList` then fails for whatever comes
  after the 200th, whatever its distance.
- A vehicle that doesn't get a place is drawn straight away in `CRenderer::RenderEverythingBarRoads`' loop, where the
  alpha test reference is 140 outdoors, not `RenderEntity`'s 100. Its alpha atomics (`RenderAlphaAtomics`) are drawn
  with it, and the windows' alpha is under 140, so they're discarded whole. A faded entity that doesn't get a place is
  drawn whole, at that reference too.
- Whether the list fills depends on how many faded entities are in view, so on where the camera looks.
- Not the renderers: GL ES and Vulkan both show it, and the scratch trace shows the reference at 140 on exactly the
  frames where the windows are gone.

**Fix:** the list holds as many as the render lists can give it (`MAX_VISIBLE_ENTITY_PTRS + MAX_VISIBLE_LOD_PTRS`), and
PC's 200 more for the draw-last ones (`CVisibilityPlugins::Initialise`).

**Checked** (x86-64 Linux port, RX 5700 XT, offscreen at 1024x768, MSAA 4x, FXAA, Smooth Gradients; scratch scene hook
with an orbit of the camera round the vehicle, 16 angles x 5 distances, and a scratch per-frame trace; never committed):

| build | frames with the list full (of 80) | most wanted |
|---|---|---|
| before #5735 (309d3aa16) | 1 | 233 |
| main, Draw Distance 1.8, DrawDistanceToFog 0 | 3 | 340 |
| main, Draw Distance 4, DrawDistanceToFog 0 | 59 | 615 |
| main, Draw Distance 4, DrawDistanceToFog 1 | 65 | 720 |
| main + #5736 | 66 | 733 |
| **this fix** (Infernus, Admiral at night, Hydra; Vulkan and GL ES) | **0** | 733 |

PC's 200 overflowed now and then even at 1.8 (PC's own latent bug); #5729's larger Draw Distance made it the rule.
The frame rate at a view where the list overflowed is unchanged (111 → 115-118 fps).
