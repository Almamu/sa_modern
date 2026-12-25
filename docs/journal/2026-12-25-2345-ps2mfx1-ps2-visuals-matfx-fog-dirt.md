# 2026-12-25: PS2 Visuals: MatFX, fog, mipmaps, alpha test, dirt, particle fog (ps2mfx1, #5791)

#5791's MatFX, fog, mipmap, alpha ref, dithering, water pipe, dirt, clothes pipe, particle fog and default pipeline
rows, under the PS2 Visuals row (#5855, off by default). A draft for the user to test.

**Done** (CPU-side, so D3D9, Vulkan, GL ES 2 and Metal share it; off, PC's paths):
- **Draw-last objects fog** (`RenderReallyDrawLastObjects`): the list (only `MI_GRASSHOUSE`, the polytunnels near the
  Truth's farm and at -1130, -1090) is drawn with the fog off, as the PS2's (0x292910). PCSX2 shows them dark and crisp
  in fog, PC pale.
- **Additive particles and fog** (`FxEmitterBP_c::Render`): the PS2's rule. A particle is fogged only when its blend
  isn't additive (SRCALPHA, ONE), it isn't flat, and the time cycle's fog start is negative (the foggy, cloudy and
  sandstorm weathers): `AddPS2SpriteCorners`' `useFog` and its fog start test (0x3C49A0, checked in the object's
  disassembly: `m_CurrentColours + 0x48`, the PS2's fog start). The issue's row had it backwards. PC fogs no particle
  here: the fog is already off by `g_fx.Render` (RenderReallyDrawLastObjects turns it off). So the change is that smoke
  and dust fade into the fog in those weathers.
- **Fix, both styles (#5749), split out as #5952:** a near draw-last entity's translucent texels were drawn in the
  next frame. That's what left the near polytunnels' plastic fogged under PS2 Visuals, so this row's look needs #5952.

**Decided, not ported:**
- **Dirt texture generation: nothing to change.** The PS2's code builds 16 palettes from the grunge brightened by 64,
  and the first push ported that (levels blended toward white by (15 - level) / 15). The user saw the PS2 Visuals car
  almost clean where PCSX2's had as much grime as PC's. Rechecked in the running game:
  - The palette in memory (`gDirtTexture`'s raster, 0x12EBB50 in that session) is the code's: banks of
    [lighter 0-7, darker 0-7, lighter 8-15, darker 8-15], darkest entry 0x40, the brightened black.
  - But the GS's CLUT offset (TEX0.CSA = dirt level) on that 8-bit texture doesn't give the slices that layout
    suggests. PCSX2's sill darkens smoothly with the level: 0, 4, 8, 12 and 15 measured, no odd/even steps.
  - It darkens as much as PC's: the sill's mean at level 8 / level 0 is 0.935 on the PS2 and 0.942 on PC, and at
    level 15 / level 0 it's 0.893 against 0.892.
  So the PS2 shows PC's dirt, and the port keeps PC's textures. The dirt level was read back as the one set (15) on
  both sides.

- **MatFX env-map blend, env UV generation, bump-map pass:** nothing the PS2 shows uses RenderWare's generic MatFX.
  `CAtomicModelInfo::SetAtomic` / `SetAtomicPipeCB` on the PS2 give every atomic that isn't a building, vehicle or CCPC
  one `SetDefaultAtomicPipeline` (no MatFX; skinned ones keep theirs, and no ped has MatFX). PC's generic-MatFX objects
  are building-pipe objects in the PS2's own DFFs, so their PS2 look is the building env-map and UV-animation rows
  (ps2bld1's group). Those objects are circusconstruct03, the _lvs props, cj_ind_light, the waterfalls and neons,
  cj_sphere_tv and others. The PS2 DFFs carry right-to-render pipeline 0x53F20082 with materials 0x53F20083 /
  0x53F2008F; PC's have no CBPC plugin.
- **MatFX dual-pass blend table:** no SA model uses the dual pass (0 of PC's gta3, gta_int and player DFFs).
- **Default atomic pipeline choice:** see MatFX; on PC the same models keep their DFF's pipeline. Routing PC's
  generic-MatFX objects into the building pipe belongs with the building env-map rows.
- **Fog computation** (per vertex on the PS2, per pixel on PC; same linear formula in eye depth): hardware limitation
  (user, 2026-12-25), PC's precision kept.
- **Mipmap selection:** the GS picks the level from 1/Q alone, `log2(w) + K` (K = -4 from the TXDs' 0xFC0), with no
  texel density. That's the GS's limitation, so PC's derivative LOD is kept: hardware limitation.
- **Dithering/colour depth:** 32-bit drawing, 16-bit interlaced output: hardware limitation.
- **Alpha ref scale:** the ref is mapped the same (`ref * 0.50196` into the GS's 0-128). Read from the running game,
  the PS2's TEST_1 is GEQUAL 0x40 with AFAIL FB_ONLY: translucent texels are drawn without writing depth, nothing is
  discarded. That's the trick #5749's alpha-edges pass already does on PC (opaque texels with depth, the rest after
  without). The main map's ref 140 is #5943's. Nothing more to change.
- **Water drawn by VU1 im3D pipe:** the waves and the d^2 fade are #5943's. The pipe's GEQUAL 0x40 FB_ONLY test only
  stops depth writes, and the water is drawn with depth writes off on both. Nothing to change.
- **Skinned "car" pipe used for player clothes:** a packed-vertex skinned PDS pipe (`vu_005DD5B0`, the vehicle
  program with skinning), lit by the same lights with no env map or specular. It was the PS2's speed path, the look is
  PC's skin pipe's: hardware limitation.

**Checked.**
- PCSX2 2.8.2 (Vulkan, 3x internal), its headless output grabbed with grim at 1440x1080 (4:3). The F8 screenshot
  hotkey gave nothing in this run.
- Polytunnels: a fixed camera at (-1055, -1125, 136) looking at (-1084, -1090, 129), noon, weather 9 (FOGGY_SF). The
  port's scene hook used the same camera, FOV 70, 1440x1080, Vulkan.
- Dirt: ps2veh1's Stretch state, white, dirt level 15, its fixed camera, against the port's scene with the same car.
- Smoke: `smoke50lit` placed by the scene hook in the same fog, port only. No particle source can be placed in the PS2
  scene.
- The x86-64 port builds with `-DGTASA_PORT_WERROR=ON`, clang-tidy is clean on the changed units, and
  `tools/format.py --check` passes. Windows x64 and x86 build on the laptop, not run. The Mac was unreachable.
