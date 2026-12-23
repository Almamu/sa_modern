# 2026-12-23: lamps in the park over the Queens tunnel lit the tunnel's road through the ground (#5788)

**Done**
- #5788 (drequivalent): "odd sharp misaligned shadows with no source" on the road at the Queens tunnel's entrance, San
  Fierro, at night (Linux x86-64), and the same kind of shapes appearing and disappearing at a King's crossing. In
  the reporter's videos they are pale, sharp-edged patches on the tunnel's road with no lamp or car near them.
- Found the place from the cull zones (`cull.ipl`'s no-rain boxes along the tunnel, (-2468, 187) to (-2401, 255)) and
  the reporter's pause-menu map. The tunnel runs under a park in Queens, its road climbing from z 8 to z 28 to the
  open trench that comes out near King's.
- A scratch dump of `CShadows::aStaticShadows` (each one's position, texture, depth, polygon count and the heights its
  polygons span), headless on the x86-64 port (scene hook, 00:00, SUNNY_SF), showed the patches are light pools:
  `SHAD_TYPE_ADDITIVE` static shadows with `shad_exp`, from the 2dfx lights of the park's path lamps
  (`Coronas.cpp`'s `StoreStaticShadow`, 16 m squares, depth 15 m). A lamp at (-2441.2, 228.7, 34.9) had polygons
  from z 18.4 to 33.2, one at (-2457.0, 212.9, 30.9) from 14.3 to 28.5: the park's ground and the tunnel's road
  16 m below it. `CastShadowEntityXY` takes every collision triangle of the square between the light's height and
  that height less the depth; nothing tests whether the light can see it, so the pool goes through the park's ground
  and the tunnel's roof and lands on the road, cut along its triangles and the tunnel's walls.
- PC has it: the cl 13 non-matching exe (PC's code, D3D9) under wine at the same scene showed the same pale patch on
  the road. Android's `CastShadowEntityXY` and `StoreStaticShadow` are the same (no line of sight either).
- Fix (`src/Game/Renderer/Shadows.cpp`, `RemoveLightPoolPolysOutOfSight`): after `GeneratePolysForStaticShadow`, for
  a light pool (`SHAD_TYPE_ADDITIVE`) each polygon is dropped when `CWorld::ProcessLineOfSight` from its centre (0.25 m
  up) to the light hits a building (see-through surfaces ignored) more than 2 m above the polygon and more than 1 m
  from the light (its own fitting: a lamp on a wall or under a roof). The dropped polygons go back to the free bunch
  list. After: the same lamps' polygons span z 27.6-33.2 and 22.6-28.5 (the park), nothing on the road below.

**Learned**
- The King's crossing in the second video is at about (-2248, 310): four traffic lights' pools and the 2dfx pools of
  their lamps, all on the road and pavements (z 33.2-35.5), none through anything. The coloured areas with straight
  edges there are those pools (16 m squares, the crossing's middle between them unlit): PC's look, not this bug. With
  the fix every pool there has the same polygons as before (ten pools, and a lamp's pool in CJ's house, logged).
- Not every sharp shape on that road is this. The big pale V across the open trench's road (and the darker band ahead
  of it), the most visible shapes in a drive up the road, stay with every static and stored shadow switched off
  (scratch switches skipping `RenderStaticShadows` and `RenderStoredShadows`), at 00:00 and at 12:00: they are the
  road model's own colours (its prelighting), map data, and PC's D3D9 frame has them too. Not changed here; a fix
  would be in the model, not the code.
- A first version dropped a polygon for any building on the way: at King's it cut 6 of a traffic light's 62 polygons
  and 10 of the 12 of the house lamp's pool (a kerb, furniture), visible changes to pools that were right. Only a
  cover more than 2 m above the polygon counts now, which keeps those whole and still catches the ground of a level
  above (16 m here).
- #5768 (more polygon bunches and static shadow slots) doesn't matter here: no shadow ran short in these scenes, and
  the polygons under the park were made whole, which is the problem.
- A pool all of whose polygons are hidden ends up with none, and like a pool that found no ground (PC's own case) is
  made again every frame while its light is in range; that's one line test per polygon, about 20 for a lamp.

**Decided**
- A line of sight per polygon, only for light pools, only when the pool is made (a kept pool isn't tested again):
  dark shadows (poles, blood, oil) and the per-frame shadows (cars, peds, headlights) are left as PC has them.
  Buildings only: cars, peds and objects (the lamp posts themselves) don't cut a pool.
