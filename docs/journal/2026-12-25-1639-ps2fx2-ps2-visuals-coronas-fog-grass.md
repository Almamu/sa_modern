# 2026-12-25: PS2 Visuals, second group: coronas, light fog, grass, waves, bright lights (ps2fx2, #5791)

The rest of #5791's "Post effects, shadows, coronas, clouds and water" section, under the PS2 Visuals setting that
#5855 added (off by default; off, every path is PC's).

**Done** (all CPU-side, through RenderWare's sprites and render states, so D3D9, Vulkan, GL ES 2 and Metal share it):
- **Coronas** (`CCoronas::Render`):
  - no depth test for a corona that checks its line of sight (PC turned it on for every textured corona);
  - the sprite turns by 20 / z, and a light registered with a white core gets the PS2's (a tenth of the size, grey
    100, turning 30 / z);
  - the fog grows the width as well as the height;
  - the lens flare sprites are drawn whatever vehicle, ped or object stands in front (PC tested a line of sight for
    each);
  - the headlight spectrum flares are 4 times PC's size;
  - the PS2's sprite shape (below).
- **Point light fog** (`CPointLights::RenderFogEffect`, the round lights): colour 16 (always foggy lights) or 0 plus
  I x colour at intensity 255, linear in I, where PC's is I x colour at intensity I; the PS2's sprite shape.
- **Grass** (`CGrassRenderer::DrawTriPlants`, `SetupRanges`): the PS2's 5 m / 78 m, each plant's alpha times
  (far^2 - d^2) / (far^2 - close^2) clamped to 0-1, d its own 3D distance; a triangle goes once all of it is past
  the far distance. PC's near limit (1 m) stays: "Grass near cull" is another row.
- **Water** (`FindWaveMultiplierFromDistToCam`): the waves scale by max(0, 1 - (d / 48)^2), d across the ground.
- **Renderer:** the main map's alpha test ref 140 isn't set.
- **Physical:** `GetLightingFromCol` takes the ambient after the brightness setting.

**Learned.**
- **The PS2's sprites turn the other way.** Its sprite program (`vu_005CB3C0`, AtomicMaterialPipelines.dsm) lays a
  sprite's width along (cos a, sin a) on the screen, y down; CSprite's `RenderOneXLUSprite_Rotate_Aspect` and
  `RenderBufferedOneXLUSprite_Rotate_Dimension` lay it along (cos a, -sin a). A PS2 angle a is CSprite's -a, so the
  coronas turn by -20 / z here.
- **"Clouds: low-cloud roll sign" is the same look.** The PS2 passes -ms_cameraRoll to its program and PC +ms_cameraRoll
  to CSprite: with the turn the other way round, both turn the low clouds the same way. Nothing to change.
- **The PS2's sprites are round on its picture.** The program offsets the corners in pixels of the 640 x 448 screen
  (times the depth), the half width and height equal (`640 * 70 / FOV * size` for a corona, `448 * 70 / FOV * size` for
  a light's fog). CalcScreenCoors' scales are the screen's width and height over the depth, so PC's coronas are 4:3
  ovals and its fog sprites flatter still (0.7 high). Under PS2 Visuals a corona is `640 / 448` higher than PC's and a
  fog sprite `448 / 640` as wide, with no 0.7: the issue's row read "drop the 0.7", which leaves it 1.4 times too big.
  The PS2's sun in PCSX2 is about as high as wide on its 4:3 picture.
- **The PS2 never uses its cutscene shadows.** `CCutsceneMgr::ms_useCutsceneShadows` is in .sbss (false) and the only
  write is `false` (CutsceneMgr_overlay.cpp); the decompilation is whole (no asm left). So `CreateCutsceneObject` never
  gives an object a `CCutsceneShadow`, `StoreCutsceneShadow` is never reached, and every cutscene ped gets
  `StoreVisiblePedShadow`, the round blob. "Shadows: cutscene shadow store parameters" changes nothing a PS2 shows: not
  done. The user's decision (2026-12-25): match the PS2 only where its look was deliberate; a lower-quality result is
  most likely the PS2's hardware, so PS2 Visuals keeps PC's real-time cutscene shadows, and both shadow rows stay
  unported ("not ported: hardware limitation" in #5791).
- **Bright lights: draw distance, not ported** under the same rule: the PS2's fixed 60 m only cuts the range, where
  PC's follows the Draw Distance. It was in the first push and is reverted.
- **The world filter does nothing visible.** PCSX2 frames with `gWorldFilterEnabled` (0x6685DC) 1 and 0, the same
  camera: 570 of 327,680 pixels differ, a one-pixel fringe along the sky's edges (the sky is drawn over itself
  stretched by one pixel of 640, Z-tested to the far plane the pre-pass writes) and CJ's breathing. At PC's
  resolutions it is under a pixel. Not ported.
- **The headlight flares are fires'.** On PC only `CFireManager`'s big fires register `FLARETYPE_HEADLIGHTS`, and the
  spectrum flares need rain or fog (`HeadLightsSpectrum`), so that row has no picture.
- **PS2 references:** PCSX2 2.8.2 (Software renderer, the PAL ISO, ps2fx1's PINE helper) at Grove Street: the sun at
  17:00-18:00 (to the south, about 15-30 degrees up), a street lamp at midnight in fog (weather 9), and the world
  filter pair at noon.

**Checked.**
- Linux x86-64, Vulkan and GL ES 2: the scene hook's frames (headless sway, scratch HOME/XDG/`GTASA_USER_DIR`, no input
  devices), PC and PS2 Visuals, 1024x768.
- Windows x64 and x86 built and linked on the laptop (`tools/windows.py`), not run (D3D9 takes the same sprites and
  states); the Mac (arm64) built the hooked port and gave the Metal frame. Vulkan, GL ES 2 and Metal give the same
  frame.
- The x86-64 port with `-DGTASA_PORT_WERROR=ON` builds; clang-tidy finds nothing in the changed units.
- The fog lamp against PCSX2: the glow on the house front and round the lamp head, and the corona's white core, come
  close to the PS2's; PC's has neither.
- The sun behind a bus: PC hides it and its flares; PS2 Visuals draws the core and the flares over the bus.
- The ambient row shows only with the brightness lowered (at the default 256 both ambients are equal), and then mixed
  with #5855's time cycle, so it has no picture of its own.

- **1:1 PS2 references** (the user's follow-up): PCSX2's Vulkan renderer at 3x internal resolution (2048x1536 from the
  PAL frame), brought to 1440x1080; the port's columns at 1440x1080 from the camera position and forward the PS2 had
  just before its shot (read back over PINE), FOV 70 in both.

**Next.** The other sections of #5791 (vehicles, buildings, grass textures,
particles).
