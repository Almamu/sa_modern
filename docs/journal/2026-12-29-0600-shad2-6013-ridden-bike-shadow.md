# 2026-12-29: the ridden bike is drawn into its rider's real-time shadow (#6013, shad2)

**The report.** Urshak84 (#6013, Windows 10, OpenGL): CJ's shadow on a motorbike floats beside the bike and is far
darker than the bike's own. The user, on Linux (Vulkan, PS2 Visuals on): not that dark, but it "still looks a bit
off when riding a motorbike".

**Cause: PC's own, the same on every renderer**
- With Visual FX Quality medium or better a bike's shadow is its stencil shadow: every bike model has shadow triangles
  in its collision, and `RenderStencilShadows` darkens wherever a volume is by an alpha of 50 × strength / 256 (about
  16 % at strength 219).
- The rider's shadow is PC's real-time ped shadow: `CPed::PreRender` keeps it in a vehicle only on a bike, a BMX or a
  quad (the player with Visual FX high, every ped with very high), and `CShadows::StoreRealTimeShadow` draws it with
  a MASKCOLOR blend at strength / 255 (measured about 45 % in the port's frames at 08:46 and 55 % in the report's).
- Its camera looks level along the sun's way, and `CastShadowEntityXYZ` lays the picture on the ground through that
  camera tilted by -45° with a 0.9 scale: a point p m up lands 1.2728 p out (√2 × 0.9) at any time of day, by height
  only, the depth along the light flattened. On a bike the torso is 1 to 1.5 m up, so the dark blob lands 1 to 2 m out;
  the legs don't survive the blur, and the bike's frame is only in the pale stencil shadow.
- Vulkan and GL ES 2 frames are the same; the code involved (`Ped.cpp`, `Shadows.cpp`, `RealTimeShadow.cpp`,
  `StencilShadows.cpp`, the time cycle's sun) is PC's. PS2 Visuals takes timecycp.dat's shadow strengths, which is
  why the user saw it paler. PC 1.0 under wine (the intro's BMX) shows the same pale stencil BMX shadow; wined3d drew
  no real-time ped shadow even on foot there, so the rider's part couldn't be compared.

**Done (option 1, the user's choice)**
- While the player rides a bike (`VEHICLE_TYPE_BIKE`, as its driver) and his real-time shadow is drawn, the bike is
  drawn into it and its stencil shadow left out: one shadow, of the rider's darkness, attached at the wheels.
- Cameras of its own (`CRealTimeShadow::m_RiddenBikeCamera`, its resample camera and the manager's blur camera), one
  power of two up (256 / 128), round a sphere of twice the rider's radius that holds the rider's sphere and the bike's
  collision sphere: a texel covers as much ground as in the rider's own shadow, so he keeps his resolution and blur.
- Its camera looks down the light's way at the slope PC's projection gives a ped (1.2728), and the ground takes the
  camera's own picture (a true projection), so the wheels' contact lands under the wheels whichever way the bike
  points.
- The swap crossfades over 0.4 s of game time, once he's seated and back once he's off: the bike's part of the
  shadow goes from nothing to the rider's darkness while its stencil shadow is drawn at the rest of its strength (in a
  pass of its own after the others, on a cleared stencil: `SetStencilShadowFade`). The rider's part keeps its darkness
  throughout, and at the start PC's look of him (0.9 as wide across the light, and PC's offset the light's way, about
  0.27 (1.1 r - his height)), going to the true projection as the bike comes in, so nothing jumps at either end.
- Everything else is PC's: NPC riders, parked or empty bikes, BMXs and quads keep their shadows, and with Visual FX
  medium (no real-time ped shadows) nothing changes.
- The scene hook got `$GTASA_SCENE_WARP`, `$GTASA_SCENE_RIDE`, `$GTASA_SCENE_MOUNT` and the multi-frame shots
  (`$GTASA_SCENE_SHOT_EVERY`, `$GTASA_SCENE_SHOT_COUNT`), docs/linux-port.md.

**Checked:** headless Linux port x86-64 (sway headless, bwrap, scratch user folders), Vulkan and GL ES 2, PS2 Visuals
on and off: a PCJ-600 and an NRG-500 at Grove Street at 07:00, 08:46, 13:00 and 23:00, the camera where the shadow
falls; getting on and off frame by frame; riding at 12 m/s on the airport's apron; Visual FX medium (unchanged) and
high (the player's shadow, so the change).

**Decided**
- A draft for the user to test: it changes how a ridden bike's shadow looks.
- The bike's part takes the rider's darkness, not the stencil shadow's 16 %: one shadow can't be two darknesses, and
  the rider's is what the player sees before and after getting on.

**Follow-up (the user's test of #6024): other shadows darkened during the crossfade**
- In the getting-on and getting-off video the overhead cables' shadows went darker for the 0.4 s of the crossfade and
  back. Measured on the cables' area at Grove Street (mean grey of a 300 x 160 box, x 1000): 494 throughout before;
  483 at the fade's start, back to 494 at its end, after.
- Cause: the second stencil pass (the fading bike alone) was meant to start on a cleared stencil, cleared by a rect
  that writes no colour and zero to the stencil. On the ports that left the stencil as the first pass had counted it,
  so the bike's pass darkened every other stencil shadow again by its fraction.
- Fix: the stencil is cleared with `RwCameraClear(Scene.camera, ..., rwCAMERACLEARSTENCIL)` (only the stencil: D3D9's
  `_rwD3D9CameraClear` and RWMBR's camera clear both take it). The cables' area is now 494 in every frame on Vulkan
  and 493 on GL ES 2, through getting on and off, and the bike's own shadow still crossfades.
