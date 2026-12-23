# 2026-12-23: Car Spawn Distance and Pedestrian Spawn Distance, on a Draw Distance page (spawn1, #5824)

The user's request, right after Render Scale (#5816): "can we come up with two more sliders? 1. car spawn distance 2.
npc spawn distance". Not everyone has the hardware, but the options should be there. Then the layout: "maybe we can
create a new section 'draw distance' and inside the three settings", "the new page should be inside graphics". Draft
for the user to test first.

**Before (PC's, in our `src/` as in Android's).**

- Cars (CCarCtrl): random cars made 160 m away on screen (`CAR_GEN_ONSCREEN_DIST`) and 38 m off screen, found by a
  walk of at most 30 road nodes and 230 m along the roads; one made on screen nearer than 150 m (the camera 120 m) is
  thrown away; removed past 170 m (on screen: faded out) or 45 m off screen (`PossiblyRemoveVehicle`). The on-screen
  ones times `TheCamera.GenerationDistMultiplier` (1, or 70/FOV zoomed in), never the Draw Distance setting. Drawn to
  212 m (`ms_vehicleLod1Dist`); parked cars within 160 m (`CCarGenerator::CheckIfWithinRangeOfAnyPlayers`). Counts:
  `MaxNumberOfCarsInUse` 12 (x1.7 on a big road), the zone's popcycle count, 45 random cars.
- Peds (CPopulation): a ring 42.5-50.5 m on screen and 15-25 m off screen, removed past 54.5/65 m (25 m off screen
  once unseen), all times `PedCreationDistMultiplier` (1 to 1.5 with the player's car's speed). Drawn to 85 m times the
  Draw Distance (`ms_pedLodDist`). Counts: `MaxNumberOfPedsInUse` 25 and the zone's popcycle counts, which **count the
  cars' drivers and passengers** (every CPed is added in its constructor).

**Done.**

- Display > Graphics' first row is now **Draw Distance** (`FED_DDP`), which opens a page of the same name in both menu
  styles (the PS2 style's sub-pages list has it): PC's Draw Distance slider (moved off Graphics, its gta_sa.set value
  and behaviour unchanged), **Car Spawn Distance** (`FED_CSD`) and **Pedestrian Spawn Distance** (`FED_PSD`, "PED SPAWN
  DISTANCE": the long form ran into the value column in PC's style), 100% to 300% in steps of 25 (300% the user's later request: "can we go to 300% too?"). Back returns to
  Graphics' row. No Restore Defaults (as Graphics since #5817). Texts: sa_data_files#22, pinned.
- sa.ini `[Display] CarSpawnDistance` and `PedSpawnDistance` (1.00 to 3.00, default 1.00), read once, written by the
  rows at once, used from the next frame.
- `CCarCtrl::GetCarSpawnDistScale`: every car distance above times it (the top-down camera's 70 m stays), the road
  walk's nodes and length too, the vehicles' drawn distance, the parked cars' range (past PC's only while 30 vehicle
  slots are free) and the paths' streaming radius round the player (max of PC's 350 m and the removal range + 30 m).
- `CPopulation::PedCreationDistMultiplier` is times `GetPedSpawnDistScale`, so every ped creation and removal
  distance (gangs, attractors, the too-close-on-screen tests) follows; the peds' drawn distance too.
- Counts: times the scale squared (the area of the ring), so the density per area is PC's: `ScaleCarCount` for the
  car limits (to 70 cars on the roads), `ScalePedCount` for the ped limits and the popcycle's per-kind ped numbers (to
  110). Because PC counts car occupants as peds, `ScalePedCount` counts the population's peds in vehicles each frame
  and scales only the on-foot share: what PC would have in cars is those in cars now over the car scale squared, the
  rest is on foot and gets the ped scale squared, then the occupants are added back. At 1 and 1 every count is PC's.
- Limits: the scales only reach as far as what's drawn (the removal distance within the time cycle's far clip and the
  near scan, `CRenderer::ms_fSectorScanDist`), 1 off the main map. A car past PC's range isn't made while the ped pool
  has fewer than 24 free slots. A random car that went to physics past PC's range where the map's collision isn't
  loaded (tested a car a frame in eight) keeps PC's removal range, so it fades out instead of falling through.

**Learned.**

- PC's cars never followed Draw Distance: at 4.0 the city is drawn a kilometre out and the traffic ends at 160-212 m.
- The vehicle and ped pools (110, 140) stay PC's: the saves (and the scripts' variables in them) hold pool handles, so
  a slot past PC's could make a save PC can't load. They are the real limit: the counts reach their ceilings (70 cars,
  110 peds) from about 1.9, so at 3.0 the extra ring is sparser than PC's density. The task and event pools fill with
  the peds (a full one is a crash: New returns NULL) and aren't saved: 1500 and 600 (PC 500, 200).
- At 3.0 the cars go to 510 m: the paths load within the removal range + 30 m (540 m: up to 3x3 of the 750 m regions
  instead of PC's 2x2).

**Checked.** The x86-64 Linux port, Vulkan on the RX 5700 XT, 1280x720, the user's sa.ini (Draw Distance 4), a copy of
the user's first save, a scratch scene hook (fixed camera, noon, clear, the population on) logging counts, the frame
rate and when each random car or ped starts or stops being drawn. Numbers in pull request #5824. The menu in both
styles at 2560x1440 and 1280x720 (Spanish, German). macOS (arm64) built on the user's Mac.

**Next.** The user tests it (draft). Keeping PC's density past about 1.9 would need larger vehicle and ped pools, whose
handles are in the saves and the scripts' variables.
