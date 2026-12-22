# 2026-12-22: the vehicle limit in sa.ini (100), the pools under it, and the car generator fight (#5778)

**Done**
- sa.ini `[Game] StreamingVehicleModels` (docs/settings.md, no menu row): 22 (PC's) to 212 (every vehicle model),
  default 100 (the user's decision on #5705). `CStreaming::ChooseVehicleModelLimit` sets `desiredNumVehiclesLoaded`
  from `Init2`. stream.ini's `vehicles` line is now ignored (`ReadIniFile`): since #5719 a value above 23 turned the
  limit off.
- The sizes under the limit hold every vehicle model at once, so no setting can fill them:
  - `MAX_LOADED_CAR_GROUP_MEMBERS` 23 to 212 (Population.cpp checks it against `NUM_VEHICLE_MODEL_INFOS`);
  - `NUM_VEHICLE_STRUCTURES` 50 to 212;
  - `NUM_COLMODELS` 10150 to 15000 (every model info there is: 14874);
  - the car env-map and spec-map material pools 4096 to 16384;
  - `RemoveAllUnusedModels` tries every group member, not 50.
- The generator fight: `RequestModel` keeps the time each vehicle model was last asked for. At the limit,
  `RemoveLoadedVehicle(true)` passes over a model asked for in the last second. A model that comes in while asked for
  stays over the limit when nothing else can go (`ProcessLoadingChannel`).
- None of these is saved. The save and load code touches none of them, and a save made with all 212 vehicle models
  loaded loads in main's build and in this one.

**Learned** (veh1's harness rebuilt on mmap1's scratch trace, plus a vehicle trace; x86-64 port, RX 5700 XT, Vulkan
offscreen, the cheat1 save. 18 ten-minute runs each for main at 22, the fix at 22 and the fix at 100; 8 long sessions;
the save, new-game and mission runs.)
- **The fight.** At main's 22, Grove Street at 1 am let 431 vehicle models go a minute, 425 of them a car
  generator's (two NRG-500 generators about 370 m away, too far to see). The SF drive let 14 to 45 a minute go, the
  boats by the docks among them. With the fix, at 22 and at 100, no generator model is let go in any run, and the
  refusals stay at 0.
- **Not in the pictures.** At the docks, boat presence barely changed: 56 generator-with-boat samples before against
  62 after, in one pair of runs. The docks road doesn't see the boats. The visible change is the traffic mix.
- **The hang.** At limit 30 on main, the flight hung at 7.5 minutes, as veh1 found: 50 loaded, the group counting 23,
  the VehicleStruct pool 50/50, and the watchdog stack in `CVehicleModelInfo::SetClump` under
  `ConvertBufferToObject`.
- **At 100.** The 10-minute runs load 27 to 64 models (6 to 14 MB), against 22 (5.2 MB) at main. The 60-minute flight
  reached 100 at 48 minutes, then let models go at the limit. Its peaks: VehicleStruct 100, ColModel 10179, env-map
  6928 (PC's pool is 4096), spec 4027.
- **Every vehicle model at once** (Draw Distance 4, DrawDistanceToFog 1): ColModel 10232, env-map 12277, spec 7209,
  VehicleStruct 212, 45.4 MB.
- **Memory.** The pools add about 0.9 MB on x86-64 (ColModel 276 KB, structures 132 KB, the two material pools
  209 KB each, the request times 78 KB). They add a little less on the 32-bit builds. The models themselves count in
  `StreamingMemoryMB`'s budget: about 17 MB more at 100 than at 22, and 40 MB more with every model. The long
  flight's RSS was 336 MB at 22 and 359 MB at 100.
- **Frame times.** p50 and p99 match at 30 fps (33.3 / 33.4-33.5). At 144 fps p50 is 6.9 ms either way; the p99s
  are in the PR.
- **Stability.** No hang, no crash, and no pool came close to full in any run:
  - at 100: flights of 60 minutes (noon, 30 fps) and 45 minutes (1 am, 144 fps), and 28- and 30-minute drives;
  - at 212: a 45-minute flight and 30-minute SF and countryside drives;
  - the save made with 212 vehicle models loaded, then loaded by main's build and by this one;
  - a new game and RYDER2's start, at 100.

**Next**
- Nothing open here. An x86 Windows or i386 long session wasn't run: the fixed cost is under 1 MB, and the models
  stay inside the streaming budget.
