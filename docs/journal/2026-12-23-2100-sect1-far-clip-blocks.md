# 2026-12-23: no flat blocks with straight edges past the far clip from high up (#5814)

**Done**
- The user, from a San Francisco rooftop at about 235 m at dawn (06:33, CLOUDY_SF to SUNNY_SF), looking east-north-east
  over the bay: "you can clearly see straight edges of geometry that line up with the different pieces of the map".
  It isn't the dawn water mist (#5811).
- **Reproduced** at the exact camera from the user's capture (`user-spots/dd1`): x86-64 Linux port, Vulkan,
  2560x1440, the user's sa.ini graphics, the weather blend held at 7 to 5 at minute 33. It was run headless on the
  RX 5700 XT, under the GPU lock.
  - Flat, fog-coloured shapes with straight, stepped edges lie over the bay's far side, between the water and the pink
    band at the horizon.
  - With only `DrawBeyondFarClip=0`, the frame is PC's: one even line where the far clip cuts the ground. So it isn't
    the streamed IPLs, the scan distances, the streaming memory or FogDrawPixels.
- **Cause: #5796's DrawBeyondFarClip (#5781).**
  - While the scene is drawn, the far plane goes just past the farthest map entity drawn (`CRenderer::NoteFarthestDrawn`).
  - A scratch probe at the spot: the far clip is 768 m, and the farthest entity drawn reaches 1314 m. That one is a
    LOD tile 1180 m away with a 135 m radius, past the far clip plus its radius. It's drawn because PC's height LOD
    scale (`ms_lowLodDistScale`) multiplies big LODs' ranges when the camera is high, and PC's far plane then hid it.
  - Everything up to that plane was drawn whole, in the fog's colour: the far shore's LOD tiles, and the seabed tiles
    past the water's own blocks (the water is scanned at PC's far clip in `CWaterLevel::ScanThroughBlocks`).
  - From above, all of it lies below the horizon, over the water and the sky's bottom, which aren't the fog's colour.
    Each tile's outline shows.
  - Hiding the five farthest LOD tiles (a scratch hook) took away the upper slabs. The stepped line under them is the
    water's block edges against the seabed.
- **Fix:** only an entity whose bounding box rises above the camera's eye level counts for the far plane's reach.
  - The cut #5781 mended is a gap in something seen against the sky: a tower's far part sliced off, from the Doherty
    garage. Only what reaches above the horizon can show that.
  - Seen from above, the far clip cuts the ground in one line, as on PC.
  - The box's eight corners are transformed only for an entity that would raise the reach, so the cost is a handful a
    frame.

**Learned**
- At the spot with the fix, the reach is 763 m, under the far clip, so the far plane stays PC's and the frame is PC's.
- **Doherty garage** (camera 38 m up, looking at downtown, CLOUDY_SF noon, far clip 1150 m): the reach is 1341 m
  with and without the fix. The towers rise above the eye, so #5781's view keeps its far plane.
- The camera climbing 220 m to the spot at 8 m/s: no frame of the fix's climb shows the slabs. Main's shows them as
  the camera rises over the roofs.
- **Tried and dropped:** leaving out entities whose bounding box lies wholly past the far plane by depth (PC's far
  plane would hide all of them). Nothing at the spot is: the farthest tiles are at the screen's side, where their depth
  is under the far clip although they're 1078 m away. So it changed nothing.
- **Still possible:** at ground level, when a tower takes the far plane past the far clip, the ground near the horizon
  out to it is drawn in the fog's colour too. That's as #5796 had it, and it's seen edge-on there.

**Done, after the user's first test** ("the missing map blocks do show now, but the cutoff of the fog is pretty
obvious")
- **Why anything past the far clip shows at all.** From 105 m up, `CClouds::RenderSkyPolys` draws the sky below the
  horizon in exactly the fog's colour, and the world at the far clip is wholly fogged. So nothing should show. Two
  things drawn without the scene's fog did, and each ended at the far clip in a straight line:
  - **The water's dawn mist** (`CWaterLevel::RenderWaterFog`, 05:00 to 07:00). Its white layers reached the far
    plane unfogged, over water that's pure fog colour there. A scratch switch that skips it left the 06:33 bay
    seamless. Fix: each volume is drawn in 64 m cells, and each corner's alpha is scaled by what the scene's linear
    fog leaves at its depth. That combines with #5813's thinning with height (merged meanwhile), and the cells wholly
    past the fog's end are left out (this replaces #5781's 32 m cut and its stepped edge).
  - **The low clouds** (`CClouds::Render`). They're additive sprites 40 to 100 m up and 800 m out, drawn before the
    world with no depth test. From the roof they lie below the horizon, so the world hides them out to the far clip
    and they show only past it: a pale band with the far clip's line along its top.
    - The user's live capture: 01:20, during an EXTRASUNNY_COUNTRYSIDE to CLOUDY_SF blend. A pure CLOUDY_SF gives
      them no Cloudness, so a sweep of 19:00 to 02:00 in CLOUDY_SF alone showed no cut, in main, the draft or PC.
    - At dawn they're the pink band the far LOD tiles stood out against.
    - Skipping `CClouds::Render` (a scratch switch) removes the cut. Fix: each fades out as the camera rises above
      it, gone 60 m above. From the ground they're PC's.
- **The sun's reflection** (`CCoronas::RenderSunReflection`): a 1.5 km strip of light added to the water with the fog
  off, cut at the far plane in a straight line (the user at 07:41, SUNNY_SF: an orange band in the pale fog). Each
  vertex's colour is now scaled by what the scene's fog leaves at its depth. Nearer than the fog's start it's PC's.
- **Not ours: the fog lifting when looking straight down** (the user, FOGGY_SF). `CTimeCycle` raises
  `m_FogReduction` while the camera's forward z is under -0.9, opening the far clip to 650 m. Main, this PR and
  `DrawBeyondFarClip=0` give the same frames. Left as PC has it.
- **The eye-level rule stays.** With #5796's far plane for everything and the mist fixed, the far LOD tiles still
  showed over the low clouds at dawn.

**Next:** the user tests the draft (#5815).
