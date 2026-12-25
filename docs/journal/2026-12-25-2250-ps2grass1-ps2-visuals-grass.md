# 2026-12-25: PS2 Visuals, the grass group (ps2grass1, #5791)

The rest of #5791's "Grass" rows, under the PS2 Visuals setting (off by default; off, every path is PC's), on top of
#5943's fade. Plus "LoadScene plant update", fixed for everyone.

**Done.** Everything is CPU-side: RenderWare render states and the plants' material colours. So D3D9, Vulkan, GL ES 2
and Metal share the code, and no shader flag or kind was added.
- **Near cull** (`CGrassRenderer::DrawTriPlants`): PC's 1 m limit is dropped. The PS2 draws its plants up to the camera.
- **Ambient** (`CPlantMgr::UpdateAmbientColor`, `Render`): the time cycle's ambient times 1.0, with no floor, is added to
  each triangle's colour and clamped to 255, as the PS2 does. PC's (x2.5, +64) is computed but never used.
- **Intensity** (`DrawTriPlants`): each plant's colour is the triangle's times min(1, (intensity + r x intensity_var) / 256),
  with r random from 0 to 1. That's the PS2 program's `grass_place_plants`. PC multiplies the whole triangle by the
  intensity alone and never reads intensity_var.
- **Alpha and the alpha test** (`DrawTriPlants`, `Render`):
  - The PS2 sends its alpha byte (the plant's alpha times #5943's fade) as the vertex alpha. The GS takes that as
    0x80 = 1.0 (TFX MODULATE, then As / 0x80 in the blend), so on PC the alpha is twice the byte, clamped to 255.
  - The PS2's test is TEST_1 ATST GEQUAL, AREF 0x3F, AFAIL RGB_ONLY: a texel at or above the reference writes colour
    and depth, the rest blend their colour without depth.
  - On PC this is two draws for a plant whose byte reaches 0x3F. The first uses alpha test GE 126 with Z write on. The
    second uses ALWAYS with Z write off. With the depth test strictly less (D3DRS_ZFUNC) for all the grass, a texel the
    first draw wrote isn't blended again. This is Renderer.cpp's alpha-edges trick.
  - A plant below 0x3F has no texel that passes, so it gets one draw, as on PC. Most grass has an alpha of 40 to 70, so
    only sand, cornfield and the like get the second draw.
- **Culling** (`Render`): CULLNONE for the grass. The GS doesn't cull, so the PS2's blades show from both sides. PC
  draws them under CULLBACK.
- **Wind** (`CalculateWindBending`, `DrawTriPlants`):
  - the bend is (0.005 + 0.01 x Wind) x sin(t), with none of PC's steps or gust table;
  - each plant's variation is 1 + var x (2r - 1), not PC's 1 + var x r;
  - the bend is applied before the scale, so it grows with the plant's width (x scaleXY), as in `grass_emit_plant`.
- **Model sets** (`CPlantMgr::Initialise`, `SelectPlantModels`):
  - The PS2 loads grass0_ to grass3_ into two tables, so grass2_ overwrites grass0_ and grass3_ overwrites grass1_. It
    then hands the renderer slots 0, 1, 3 and one past the end. So sets 0, 1 and 2 draw grass2_, grass3_ and grass3_.
  - PC's grass1_ to grass3_ DFFs are byte-identical to the PS2's (MODELS/GRASS on the ISO), and to each other. So
    nothing ships.
  - The PS2 instances a model's first 32 strip indices as 8 strips of 4 (`InstanceGrassMesh`): 8 separate quads. As
    one RenderWare strip, grass1_ would join them with stray triangles. That's presumably why PC gives every set
    grass0_, a 32-vertex strip of 15 blades.
  - Under PS2 Visuals, grass2_ and grass3_ are loaded into the spare `PC_PlantModelsTab2`/`3` as 16-triangle lists of
    those quads (`copyAtomicGeometryPS2Quads`), and the sets are picked every frame. If they fail to load, PC's sets
    are kept.
- **LoadScene plant update** (`CStreaming::LoadScene`, unconditional): `CPlantMgr::PreUpdateOnceForNewCameraPos(posn)` at
  the end, as the PS2 does. PC left it out (it's only in the cutscene overlay). So after a teleport, a load or an
  entry/exit, the grass came in over the next frames: the collision cache does a full update every 32 frames, and a
  frame looks at an eighth of the triangles.

**Not ported.**
- **Grass textures: same pictures.** I decoded the PS2's `particle.txd` txgrassbig0/1 (PAL8, 64x256, GS-swizzled:
  uploaded as PSMCT32 32x128 with DBW 1, read back as PSMT8 TBW 2; CSM1 palette, alpha x2). They are PC's
  `plant1.txd` txgrass0_0-3 / txgrass1_0-3 stacked as a 4-row atlas. The mean difference is 4-5 of 255, which is DXT3
  noise. The filtering (LINEAR + WRAP) is the same too, and grass1_'s v stays in 0-1, so the atlas's rows don't bleed.
  Generating from PC's own files gives the same look, so nothing ships.
- **Grass generation path:** the PS2's VU1 scatter uses its own RNG (RINIT/RNEXT) and square-root barycentrics. That's
  the same uniform distribution as PC's folded s/t, with different numbers, and exact placements can't be matched. The
  48- vs 32-triangle buffer changes nothing on screen. No change.

**Learned.**
- **PCSX2 2.8.2 draws no PS2 grass at all.** I tried the Vulkan renderer at 3x and the Software renderer, the VU1
  interpreter, and the XGKick gamefix. The game does run the grass: `gGrassIdentityMatrix` is set, `PPTriPlantBuffer`
  fills with the right triangles (colour, alpha 46, counts), and the plant meshes are instanced. Even with every
  plants.dat entry poked to opaque white at 3x the height, nothing shows. So the grass rows have no PS2 column. The
  hillside image shows PCSX2's bare ground to make that clear.
- **Finding grass on the PS2:** reading `CPlantMgr::m_CloseLocTriListHead` (0x8407C0, CPlantLocTri 0x54 bytes: centre
  +36, max plants +64, surface +70, flags +72, next +76) over PINE gives the plant triangles around CJ (tools in the
  scratch folder).
- The issue's "Grass colour" row said PC lights the grass with RenderWare's lights. It doesn't: `loadGrassModelSet`
  clears rpGEOMETRYLIGHT and prelights white, so PC's grass is unlit already.

**Checked.**
- Linux x86-64, Vulkan and GL ES 2: a Vinewood hillside (962, -605) at noon and 20:30, plus a close-up, at 1440x1080.
  The camera was read back from PCSX2. Headless sway, scratch HOME/XDG/`GTASA_USER_DIR`, no input devices.
- The x86-64 port builds with `-DGTASA_PORT_WERROR=ON`, `tools/tidy.py` finds nothing in the four changed units,
  `tools/format.py --check` passes, and the i386 headless build links.
- Windows x64 and x86: built on the laptop with `tools/windows.py`.
- macOS wasn't reachable (the Mac timed out).

**Next.** The user tests the draft. The PS2 columns need either a PCSX2 that draws the grass or footage from real
hardware.
