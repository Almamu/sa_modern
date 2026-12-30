# 2026-12-30: script passenger seats, tyre wheels, kill counts and car generator models outside their tables (#6181)

**Done.** What #6179's journal listed as left over: script commands that index a table with a value the script gives,
unchecked. Same form as #6160, #6171 and #6179: one helper per table on its owner, and a value outside it is ignored.
A value read is 0, a handle is -1, and everything else does nothing. Every command still reads all its parameters
(and its plate label), so the script stays in step.
- **`GET_CHAR_IN_CAR_PASSENGER_SEAT`: `CVehicle::IsPassengerSeatValid`.** A seat outside the vehicle's
  `m_nMaxPassengers` gives no ped (-1). PC read `pPassengers[seat]` with no test at all.
- **`BURST_CAR_TYRE` and `FIX_CAR_TYRE`: `CDamageManager::IsWheelIndexValid`.** A wheel other than 0-3 does nothing.
  PC passed it on: `BurstTyre`'s `uint8` made -1 wheel 255, written past `CDamageManager::m_Wheel` (or a bike's
  `m_nWheelStatus`), and `FixTyre` wrote anywhere. A bike's wheels 2 and 3 still fold onto 0 and 1 as on PC. The
  piece types `BurstTyre` also takes (13-16, for collisions) aren't script wheels and are left out too; no script
  passes one.
- **`GET_NUM_OF_MODELS_KILLED_BY_PLAYER`: `CDarkel::IsKillCountIndexValid`** (new): the model is a model id
  (`CModelInfo::IsModelIndexValid`) below `DARKEL_NUM_MODELS`, and the player `CWorld::IsPlayerIndexValid`. Outside
  them the count is 0. **`RESET_NUM_OF_MODELS_KILLED_BY_PLAYER`** tests the player with `CWorld::IsPlayerIndexValid`:
  PC's player 2 cleared the next model's player-0 counts (the table is `[model][player]`), and 1000 wrote past it.
- **`CREATE_CAR_GENERATOR` and `CREATE_CAR_GENERATOR_WITH_PLATE`: `CTheCarGenerators::IsGeneratorModelValid`** (new):
  -1 (a random car) or a model `CModelInfo::IsVehicleModelType` names a vehicle. Any other makes no generator, and the
  command gives -1, the handle a full table gives, which `SWITCH_CAR_GENERATOR` and the others already skip (#4427).
  `CreateCarGenerator`'s own test (PC's) only keeps the models from 400 to 630; 612-614 have no model info and
  615-630 are trees. A generator switched on near the player took that model info as a vehicle's in
  `CheckIfWithinRangeOfAnyPlayers`. That model is saved, so the test is at the command: nothing invalid reaches the
  save, and neither the save code nor its format changes. #6065's end-of-save record for generators past 500 (in
  other work) isn't touched. The map's generators (`CFileLoader::LoadCarGenerator`) go through `CreateCarGenerator`
  as before.
- `CVehicle::IsPassengerSeatValid`, `CDamageManager::IsWheelIndexValid` and `CModelInfo::IsModelIndexValid` are
  #6179's. #6179 wasn't merged when this started, so the first commit added them with exactly its lines; #6179 and
  #6171 merged meanwhile, main was merged in cleanly, and the helpers are main's now.
- **#6171's six model commands** (`TASK_USE_CLOSEST_MAP_ATTRACTOR`, `ATTACH_ANIMS_TO_MODEL`,
  `GET_USER_OF_CLOSEST_MAP_ATTRACTOR`, `ALLOCATE_STREAMED_SCRIPT_TO_OBJECT`,
  `SET_CHAR_USES_COLLISION_CLOSEST_OBJECT_OF_TYPE` in script12.cpp, `IS_LAST_BUILDING_MODEL_SHOT_BY_PLAYER` in
  script13.cpp) also test the model with `CModelInfo::IsModelIndexValid` once a negative id is turned into its
  object's model, and give #6171's result for a bad negative id. That catches a positive model past the table and a
  main.scm name no `.ide` has (its `Index` stays -1, which the attractor searches took as any model and
  `IS_LAST_BUILDING_MODEL_SHOT_BY_PLAYER` matched against the -1 of no building shot). The attractors' 0 (any model)
  is kept. Only `ALLOCATE_STREAMED_SCRIPT_TO_OBJECT` did harm with a positive one: it kept a script brain for the
  model cut to an `Int16`, a slot used for nothing; the others compare the model only.
- Android has the same unchecked indices; no source but Android's was read.

**Checked.**
- Stress: a scratch hook at the start of `CTheScripts::Process` (never committed), the Linux port i386 built headless
  (null renderer and audio), bwrap with the game and the tree read-only, no input devices, no /run/udev or /run/user,
  no network, scratch HOME/XDG/GTASA_USER_DIR, audio off, a new game (`GTASA_PORT_PLAY`), on its 300th script frame.
  The parent made a Landstalker with a passenger in seat 0, a BMX and an NRG-500, and set a few kill counts. Each test
  ran in a forked child (20 s alarm, the game's crash handler reset so a crash is its signal) through
  `ProcessOneCommand` on a scratch script. It recorded whether the program counter ended where the encoded command
  ends, the compare flag and the stored values, and counted the bytes changed in `RegisteredKills` and 4 KB on each
  side, the three vehicles, the whole vehicle pool, and the generator table and 1 KB past it. Each generator made
  was then switched on and processed four times next to the player, and `CTheScripts::ScriptsForBrains` was counted
  for the six model commands. A `NOP` baseline changed none. 170 tests on each build, two runs each, on main with
  #6171, #6178 and #6179 merged:
  - **Bad values** (107 tests):
    - main: 20 crashed (SIGSEGV) and 4 hung. Every seat outside the vehicle crashed (INT_MIN wrapped to seat 0's
      ped). `FIX_CAR_TYRE` 100000000 and INT_MIN, a kill count of model 1000000000 or player 100000000, and reset
      player 100000000 crashed. Generators of 612-614 crashed once processed, 615 and 630 hung.
    - main: 15 wrote where they shouldn't. Seven `BURST_CAR_TYRE` wheels (4, -1, 100000000, INT_MIN on the car; 4,
      -1, 100000000 on the bike) changed 13 bytes of the vehicle as a real burst does, the wheel written past the
      wheels. Resets of player 2, 3, -1, INT_MIN and INT_MAX cleared other counts in the table, and 1000 changed 112
      bytes past it. Model 620 made a generator with a tree's model, with both commands.
      `ALLOCATE_STREAMED_SCRIPT_TO_OBJECT` with 20000, 26000, 100000 and INT_MAX kept a script brain. 19 in all.
    - The six model commands' 20000, 26000, 100000, INT_MAX, -395 and INT_MIN otherwise gave the same answers on main
      (#6171 already refused the negative ones).
    - Here: no crash, nothing changed, every script in step. Seats gave -1, counts 0, generators -1.
  - **Valid values** (63 tests: seats 0-2 on the car and 0 on the bike, wheels 0-3 on the car and the bike, both
    tyre commands, kill counts of both players, resets of players 0 and 1, generators of 400, 481, 522, 611 and -1
    with and without a plate, and the six model commands with 0, 7, 1220, -1 and -100): main's results, command by
    command. Two things vary from one run to the next on main
    itself: the random car a -1 generator makes (none, 529, 600) and the vehicle bytes a made car changes.
  - Found on both builds, not changed: `GET_CHAR_IN_CAR_PASSENGER_SEAT` on an *empty* valid seat passes `nullptr` to
    `CPool::GetIndex`, which crashed or gave a garbage handle depending on the heap. PC's scripts test
    `IS_CAR_PASSENGER_SEAT_FREE` first. A generator of model 611 (the utility trailer) hung the forked test on both
    builds.
- Save: a new game, both generator commands with 612, 615, 400 and -1, missions ended, saved, then loaded by each
  build and saved again. main's save holds 216 script generators, four of them with models 612 and 615, and 15 plates;
  this build's holds 212 (main's 208 and the four valid ones), all -1 or a vehicle, and 13 plates. Both are 0x31800
  bytes with the CARGENERATORS block in PC's form (its count, then 34 bytes a generator, then the plates). main and
  this build load either save and write it again in the same form.
- ctest: 12 of 13 on both builds (`crash_notice` fails in this sandbox on both). `save-roundtrip.py codec` and
  `codec --ps2`: 51 blocks of 3 saves, the same as main. `tools/format.py --check` (clang-format 21.1.8) and
  `tools/check-system-calls.py` pass. Only the Linux i386 port was built locally; `gates` builds the rest.
- Evidence: the wiki's `images/6181/6181-script-seats-tyres-kills-cargens.jpg`.

**Next.** The empty-seat `GetIndex(nullptr)` above, if it's wanted, and the 611 generator's hang.
