# 2026-12-23: the park's shadows on the Queens tunnel's road, through the ground (#5788, second part)

**Done**
- After #5800 the user still saw shadows in the tunnel that shouldn't be there, among them one in both halves of
  #5800's own evidence video at about 10 s: dark diagonal bands on the left wall and thin lines across the road.
  That frame is the walk's 7th second, the player at about (-2441, 220, 18), the trench between the park's tunnel
  and King's.
- With a scratch switch skipping `RenderStencilShadows` the bands and lines go (and nothing else changes), so they
  are PC's stencil shadows (on with VisualFXQuality medium or better, the user's is very high). A scratch list of the
  stencil shadow objects there: a row of eleven park fences (`DYN_MESH_05`, model 1468) along y 250.5 at z 35.4, a
  telegraph pole (1308), a lamp post (1226), oaks (705) on the park at z 34-38, and SF's overhead wires (10706,
  10709). The road is at z 18.
- Cause (`src/Game/Renderer/StencilShadows.cpp`, the building volume builder): a building's or object's shadow volume
  is its shadow mesh pushed `STENCIL_SHADOW_BUILDING_EXTRUDE` (60) times the light vector away; that vector is
  (2 x the shadow's front, -1.5) (`CGame::Process`), so about 150 m long and 90 m down. A stencil shadow darkens
  every surface inside its volume, with nothing in between tested, so the park objects' shadows went through the
  park's ground and the tunnel's roof onto the walls and road 16 m below.
- PC has it: the cl 13 non-matching exe (D3D9) under wine, at the same spot, shows the same bands and lines. Android
  has no stencil shadows. The same at DrawDistance 1.8 with DrawDistanceToFog 0 (the stencil shadows' range is a fixed
  50 m from the camera, which is also why they come and go as the camera moves).
- Fix: each point of a building's volume is pushed only until it is 2 m below the object's floor (never further than
  PC pushed it). The floor is the lowest point of its shadow mesh, or the ground under the mesh's middle
  (`CWorld::FindGroundZFor3DCoord` from just above that point) if lower, so wires and signs that don't reach the
  ground still shade the street under them. The volume stays closed (each point has one far point), its far end lies
  under the ground the object stands over, and nothing below it is darkened. Vehicles' volumes (5 or 40 times) are
  unchanged.
- After: at the 10 s spot the frame is the same as with stencil shadows off (the park's bands, lines and the big pale
  V at the tunnel's start all gone; CJ's own shadow stays). The King's crossing at 12:00 is unchanged (11 pixels
  differ in a 960x540 frame).

**Correction to #5800's entry**
- #5800's journal and wiki said the big pale V and the darker band across the trench's road were the road model's own
  colours, because they stayed with the static and stored shadows off. They are these stencil shadows: with
  `RenderStencilShadows` off they go too. The stencil shadows weren't switched off in that test.

**Decided**
- The volume's far end at a horizontal floor under the object, rather than a line test per point: a per-object
  floor costs one ground test each time the volume is rebuilt (each object every 4th frame), keeps the volume
  closed, and keeps a shadow on the ground the object stands over as PC drew it. A shadow cast down a slope further
  than 2 m below the object's floor is cut there, and a rooftop object's shadow no longer falls past the roof's edge
  to the street.
