# 2026-12-31: empty passenger seats, unnamed object ids, tyres and panels on bikes, the model-611 generator (#6185)

**Done.** What #6184's journal (#6181) found and left: script commands that read past what they were given, or took
a vehicle as the wrong kind. Same form as #6171, #6179 and #6184: a bad value gives -1, fails or does nothing, every
command still reads all its parameters, and every valid value behaves as on PC.
- **`GET_CHAR_IN_CAR_PASSENGER_SEAT` on an empty seat** gives -1 (no ped). PC passed the seat's `nullptr` to
  `CPool::GetIndex`, which read the ped pool's flags at a slot worked out from the pool's own address: a crash here on
  every empty seat tried, a garbage handle where the address happened to be readable. PC's scripts test
  `IS_CAR_PASSENGER_SEAT_FREE` first. A seat outside the vehicle is #6184's (`CVehicle::IsPassengerSeatValid`):
  both tests are one `if` since main was merged in.
- **`CTheScripts::IsUsedObjectModelValid`** is bounded by `NumberOfUsedObjects`, the names main.scm's header gives
  (already capped at the array's 4096 by #6174), not by the array. Since #6174 the array is bigger than main.scm's
  names, and an id past them read an entry no name was read into: `Index` 0, CJ's model. Every model command that
  takes a negative id goes through the helper, so all of them stop at the names. The game folder's main.scm here (PC
  1.0's) names 389, so -389 and beyond are refused; PC's own array of 395 let -389 to -394 through as model 0 too.
- **`FIX_CAR_TYRE`, `FIX_CAR_PANEL` and `POP_CAR_PANEL`** test the vehicle's base type. A car, or a vehicle built on
  one (`VEHICLE_TYPE_CAR`: quads, monster trucks, helis, planes, trailers), as before. A bike or BMX's tyre is mended
  in its own `CBike::m_nWheelStatus`, the bike's own data, with wheels 2 and 3 folded onto 0 and 1 as `BURST_CAR_TYRE`
  and `IS_CAR_TYRE_BURST` fold them; a bike has no panels, and a boat or train has neither, so those do nothing. PC
  wrote `CAutomobile::Damage` on a bike: the wheel's byte landed in `m_aBikeNodes[1]` or `[2]` (frame pointers) and a
  panel's in `m_aBikeNodes[5]`, and the burst tyre stayed burst. `POP_CAR_PANEL` wasn't in the issue but is the same
  cast, next to them. `FIX_CAR_TYRE` also takes #6184's wheel test (`CDamageManager::IsWheelIndexValid`, main's), with
  #6184's exact lines, so the bike's wheel can't index past its two. #6184 merged meanwhile, and main was merged in.
- **`-DGTASA_PORT_USERTRACKS=null`** builds again: `port/linux/stubs/usertracks_null.cpp` set `m_ThreadID`, which
  #6143 took out with PC's Win32 thread.
- Nothing touched is saved. Android has the same code; no other source was used.

**Learned: the model-611 generator's hang is the forked harness's, not the game's.** The port's CD stream reads on a
pthread (`port/linux/platform/cdstream_linux.cpp`), and `fork` copies only the calling thread, so in a forked child
`CdStreamSync` waits for a reader that isn't there. Any synchronous load hangs in a child: `LoadAllRequestedModels`
of model 402 with no generator at all, and generators of 401 (an ordinary car), 435, 584 and 611 whose model wasn't
loaded. #6184's 400, 481 and 522 were loaded already (its car, BMX and bike), and 611 wasn't. The game itself:
- a 611 generator processed in the child with its model loaded in the parent made its trailer (type 11) at once;
- in a normal headless run (no fork), the generator made next to the player and processed each frame asked for the
  model, the streaming thread loaded it, and the trailer was made 2 frames later on main and 45 here (the streaming's
  timing); the game ran on to frame 3000 and quit cleanly (main and here, exit 0);
- `DoInternalProcessing` has no loop, and a trailer is made like any other parked vehicle (`new CTrailer`), with no
  tractor needed. Nothing to fix.
- A generator left to the game's own `CTheCarGenerators::Process` in a new game doesn't run at all during the intro
  cutscene (`IsCutsceneProcessing`, about 3000 frames), so a test has to process it itself or wait.

**How it was checked.**
- Stress run: a scratch hook in `CTheScripts::Process` (never committed), at the 300th script frame of a new game,
  ran 60 tests on main and on this branch, twice each. The Linux port, i386, headless (null renderer and audio), in
  bwrap with the game read-only, no input devices, no /run/udev or /run/user, no network, scratch HOME/XDG/
  GTASA_USER_DIR, audio off. Each test in a forked child (20 s alarm, the crash handler reset), through
  `ProcessOneCommand` on a scratch script, recording the stored values, whether the program counter ended where the
  command ends, the bytes changed in the vehicle or `ScriptsForBrains`, and a `PreRender` of the vehicle after.
  - main: every empty seat (car 1 and 2, the bike's 0) crashed (a BMX's or boat's seat 0 is outside their seats,
    -1 since #6184); `ALLOCATE_STREAMED_SCRIPT_TO_OBJECT` -394, -395,
    -396, -1000 and -4095 kept a brain for model 0 and `CREATE_OBJECT` -394, -395 and -1000 made an object of model 0;
    `FIX_CAR_TYRE` on a bike or BMX wrote a byte of `m_aBikeNodes` (wheel 2 then crashed in `PreRender`) and left the
    tyre burst; `FIX_CAR_PANEL` and `POP_CAR_PANEL` on a bike or BMX wrote a byte of `m_aBikeNodes[5]`.
  - Here: empty seats -1, those ids no brain and no object (-1), a bike's tyres mended in `m_nWheelStatus`, panels on
    a bike, BMX or boat nothing; no crash, every script in step.
  - Run first on main before #6184 and this branch, then again on main with #6184 and this branch with main merged
    in: the same results, but for the BMX and boat seats above.
  - Valid values (seat 0 with its passenger, ids -1, -100 and 1220, `CREATE_OBJECT` -1, a car's tyres 0-3 and
    panels 0 and 4, a boat's tyres, generators of 400 and a preloaded 611): main's results, line for line (an object's
    and the passenger's handles differ from run to run on main too).
- ctest: 13 of 14 here (12 of 13 in the headless builds), `crash_notice` failing in this sandbox on main and here.
- `save-roundtrip.py codec` and `codec --ps2`: 51 blocks of 3 saves, the same as main.
- `tools/format.py --check` (clang-format 21.1.8) and `tools/check-system-calls.py` pass; the
  `-DGTASA_PORT_USERTRACKS=null` build links (main's fails on `m_ThreadID`). Only the Linux i386 port was built
  locally; `gates` builds the rest.

**Next.** More script commands take any vehicle as a `CAutomobile` with no type test in the command (all in
`src/Game/Control`): `POP_CAR_DOOR`, `FIX_CAR_DOOR` (script9.cpp), `POP_CAR_BOOT`, `CLOSE_ALL_CAR_DOORS`
(script7.cpp), `OPEN_CAR_DOOR_A_BIT`, `CONTROL_CAR_DOOR`, `GET_DOOR_ANGLE_RATIO`, `IS_CAR_DOOR_DAMAGED`
(script12.cpp), `DAMAGE_CAR_PANEL`, `DAMAGE_CAR_DOOR`, `GET_CAR_PITCH` (script10.cpp), `SET_TAXI_LIGHTS`
(script3.cpp), `GIVE_NON_PLAYER_CAR_NITRO` (script13.cpp), and `IS_CAR_TYRE_BURST` on a boat or train (script6.cpp).
Not tested here; left for their own issue.
