# 2026-12-23: the frame rate drops flying into the volumetric clouds (#5821)

**Done**
- **The user's drop** (2026-12-23: "the fps drops heavily that seems related to the clouds", "go up above the limit
  where they draw and be close to them"; then: "the clouds that appear from specific height while flying that are
  white"). It's PC's volumetric clouds, `CClouds::VolumetricCloudsRender`, drawn above 220 m
  (`VOLUMETRIC_CLOUD_SWITCH_HEIGHT`):
  - `VolumetricClouds_Create` makes a clump of five a frame while the camera moves, about 800 m ahead with ±200 m
    of random spread, until all 180 slots are used. A slot frees only when its cloud is 600 m behind. So the clouds
    come in banks: all 180 in a box some 400 m across, then nothing until the bank has gone by. It's the same at any
    frame rate (the clumps are spread by the random offset, not by the camera's travel).
  - Each cloud is three crossed quads up to 500 x 500 x 200 m. They're alpha blended into every pixel they cover,
    with no depth write and nothing culled by size or distance.
  - Flying into a bank, the quads (projected and cut to the screen, added up) covered the screen 80-115 times over.
- **Measured headless:** x86-64 port, RX 5700 XT (RADV), the user's sa.ini (2560x1440, MSAA 4x, FXAA, Smooth
  Gradients, Draw Distance 4). The camera flies north over Los Santos at 40 m/s. Worst one-second median frame time,
  main → fix:

  | Flight | main | fix |
  | --- | ---: | ---: |
  | Vulkan, 300 m, CLOUDY_LA noon | 40.5 ms | 11.5 ms |
  | GLES2, 300 m, CLOUDY_LA noon | 10.5 ms | 4.4 ms |
  | Vulkan, 400 m, CLOUDY_SF midnight | 33.9 ms | 11.4 ms |
  | Vulkan, 250 m, blend 13 → 7 at 18:30 | 29.7 ms | 16.8 ms |

  Clear of the bank, both are 2.3-3.4 ms. With the volumetric clouds skipped, the frame stays at 2.5 ms through the
  bank.
- **Fix (526d10e01):** a first pass measures each quad's share of the screen (its corners cut at a near plane,
  projected through the view window, cut to the screen). While the sum is over `VOLUMETRIC_CLOUD_MOST_SCREENS` (16),
  the quads largest on screen fade out down to it: full below a share limit, gone at twice it, the limit found by
  bisection. Of those gone whole, a fixed share by rank (golden-ratio steps of the quad's index) is drawn stronger by
  the same factor, at most `VOLUMETRIC_CLOUD_THIN_SCREENS` (8) more. That keeps the bank as white and textured as
  PC's. Quads with no alpha left aren't drawn (PC blended them anyway).
- **Evidence** in the wiki's `images/5821/`: the flight at 30 fps, main on top; the same frame inside a bank at
  2560x1440 (19 → 10.4 ms); frame time over the flight on Vulkan and GLES2.

**Learned**
- **Not #5796's or #5815's:** main and main + #5815 (`sect1-far-clip-blocks`) measured the same. #5796 limits the
  clouds to the fog's end, but `VOLUMETRIC_CLOUD_MAX_DIST` (600 m) is the nearer limit in these weathers;
  DrawBeyondFarClip=0 gave the same bank.
- **What a layer costs:** about 0.35 ms for a screen-covering quad on Vulkan with Smooth Gradients' R16G16B16A16 targets
  and 4x MSAA, against about 0.1 ms with 8-bit targets (SmoothGradients=0) or without MSAA (Antialiasing=1). The
  pair costs 3.5x either alone. RADV_DEBUG=nofmask or nodcc with 8-bit targets didn't slow it, and
  RADV_PERFTEST=dccmsaa didn't speed up the 16-bit one. GLES2 (radeonsi) with the same settings was 2.5x cheaper than
  Vulkan, about 0.12 ms a layer. Any other heavy blending (smoke, rain, the water's fog) pays the same 3.5x on Vulkan.
- **Tried and dropped:**
  - Fading clouds by their centre's distance against their size: the bank still covered the screen 45-60 times.
  - Fading quads by their own share of the screen: still 30-40 times.
  - A uniform veil for the faded quads' white: a flat grey wall where PC's is textured.
  - The global limit with the rank-picked quads drawn stronger is what kept the look.
- **The blend at 250 m** (13 → 7) costs 10-15 ms more with few volumetric clouds in view. That's something else at
  that height, likely the low clouds (`CClouds::Render`, #5815's) or the sky, not looked into here.

**Next**
- The user to try the draft: if the bank looks too thin or too harsh inside, the numbers to tune are
  `VOLUMETRIC_CLOUD_MOST_SCREENS` and `VOLUMETRIC_CLOUD_THIN_SCREENS` in `clouds.h`.
- The Vulkan renderer's 16-bit + MSAA blending cost, worth a look on its own (a 32-bit 10-bit format, or why RADV is
  slower than radeonsi here).
