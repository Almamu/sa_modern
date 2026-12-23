# 2026-12-23: the grass reaches further with Draw Distance above 1.8, fading out at its edge (#5777)

**Done**
- The reporter's follow-up on #5777 (street lights popping in close by at Draw Distance 4): "the same issue also
  affects grass". The lights are #5799; this is the grass.
- **What PC did** (`CPlantMgr`, `CGrassRenderer`), whatever the Draw Distance:
  - the plants' triangles: the collision triangles of grass surfaces within `PLANTMGR_LOCTRI_RANGE` (100 m) of the
    camera, at most `MAX_NUM_PLANT_LOCTRIS` (256) of them;
  - the plants: drawn to `GRASS_FAR_ALPHA_DIST` (60 m, 30 m below the high effects quality), faded out over
    `GRASS_FAR_FADE_DIST` (20 m) past it, by the triangle's centre;
  - the procedural objects (procobj.dat's bushes, rocks, rubble) are made on the same triangles, within the same
    100 m.
  - At PC's 1.8 the hills around were drawn a few hundred metres out. At 4.0 (#5729) they're drawn much further,
    and the grass edge at 60-80 m showed as a band of bare ground beyond it.
- **Fix** (`CPlantMgr::GetRangeScale`, the setting over 1.8, at least 1, 2.2 at 4.0, at most 3.0 so the triangles
  stay within the collision cache's 340 m):
  - the triangles' range, the grass's far distance and its fade scale with it, so the fade stays a fifth of the far
    distance and ends a fifth short of the triangles' edge, as PC's;
  - past PC's far distance a triangle's plants thin out as (60 m / distance)², `GRASS_THIN_POWER`. Each plant is
    one draw, and out there a plant is a few pixels;
  - the procedural objects stay PC's: a triangle past 100 m is kept for its plants only, its objects made when it
    comes within 100 m and removed when it leaves, as PC's were. Their pools (512 objects, 150 dynamic ones, 200
    aligned) and CRenderer's `PROC_OBJECT_FADE_DIST` (#5782's fade-in at 70 m, with DrawDistanceToFog) stay as
    they were;
  - `MAX_NUM_PLANT_LOCTRIS` 1024;
  - sa.ini `[Display] GrassDistance` (on by default; 0 is PC's), in docs/settings.md.
  - At 1.8 and below everything is PC's.
  - PC's range test (any corner, the centre or a side's middle within range) is a helper now, `_IsLocTriInRange`,
    used for both ranges.

**Learned**
- **Harness:** as #5799's (journal 2026-12-23-0236-lite1-light-distance): the x86-64 port headless on the RX 5700
  XT at 2560x1440, the user's graphics settings (MSAA 4x, FXAA, Draw Distance 4, DrawDistanceToFog on), uncapped,
  3 minutes of fog1's countryside route (Red County, 45 m/s, noon), under the GPU lock. A scratch probe counted the
  triangles in use, the plants drawn and the procedural objects every frame.
- **Pools:** main used up to 239 of the 256 triangles on that drive (PC's was nearly full); scaled, 715. The
  procedural objects were the same with and without the change (at most 285, 5 dynamic).
- **Plants drawn a frame** (mean / most): main 1,031 / 2,760; full count to the scaled range 4,148 / 8,272; thinned
  linearly 2,451 / 4,883; thinned as the square 1,679 / 3,571.
- **Frame time**, fps (p50 ms):

  | | main | full count | linear | square (chosen) | square, range capped at 1.5 |
  |---|---|---|---|---|---|
  | Vulkan | 159.3, 158.4, 158.3, 158.5 | 122.2 (8.11), 112.7, 119.9 | 130.2 (a noisy run) | 153.3, 153.5, 153.4 (6.31) | 153.3 |
  | GLES2 | 203.5, 213.0, 208.6 | 160.4 | | 191.2, 195.9 (5.08, 4.95) | |

  Main's Vulkan p50 is 6.15 ms; with the change, 6.31. GLES2: 4.52-4.74 against 4.95-5.08.
- **Evidence** (wiki `images/5777/`, BEFORE on top): grass-oceanflats-drive.mp4, a drive along Ocean Flats' grass
  strip (the reporter's spot), and grass-oceanflats.png, a still from the strip's south end; the Fixes-Visuals entry
  "The grass ends close by at a high Draw Distance".
- **Builds:** the gates and the user's Mac (arm64).

**Decided**
- The square thinning: it costs about 3% on Vulkan and 8% on GLES2, against 23-28% for the full count. Capping the
  range at 1.5 with linear thinning costs the same and reaches less far.
- A sa.ini setting, as the cost is measurable on GLES2: `GrassDistance`, on by default as the reporter asked for
  it; off is PC's.
- The procedural objects stay PC's: their pools are fixed, and objects at the far edge would take them from near
  ones.

**Next**
- The user tests the draft.
