# 2026-12-30: script pads, gang weapons, negative model ids, the mission count and player 2's null ped (#6161)

**Done.** The rest of what #6158's journal listed: more tables the scripts index with values they give, unchecked.
The same family as #6100-#6160, and #6160's form: each table's bound is one helper on its owner, and a value outside
it is ignored (a test fails, a value read is 0, a handle -1, everything else does nothing; a command still reads its
later parameters, so the script stays in step).
- **The pads: `CPad::IsPadIndexValid`.** 13 commands took `CPad::GetPad(ScriptParams[0])` with no test against
  `Pads`' 2 entries: `IS_BUTTON_PRESSED` and `GET_PAD_STATE` (through `GetPadState`, checked at the command with the
  script's full value, not its 16-bit truncation), `SHAKE_PAD`, `APPLY_BRAKES_TO_PLAYERS_CAR`,
  `SET_DRUNK_INPUT_DELAY`, `GET_POSITION_OF_ANALOGUE_STICKS`, `IS_PLAYER_CONTROL_ON` and the six
  `SET_PLAYER_*_BUTTON`s (enter car, fire, duck, jump, vital stats, cycle weapon). `IS_PLAYER_PRESSING_HORN` and
  `MAKE_PLAYER_SAFE_FOR_CUTSCENE` index the pads by their player, which the player test already bounds.
- **The gangs.** `SET_GANG_WEAPONS` asks `CGangs::IsGangIndexValid` (#6160) first, with the script's full value
  (`SetGangWeapons` takes an `Int16`). `CGangs::Gang` is saved; its layout and the save code are unchanged.
- **The negative model ids: `CTheScripts::IsUsedObjectModelValid`** (-1 to -394; `-INT_MIN` is tested without
  negating it). `IS_LAST_BUILDING_MODEL_SHOT_BY_PLAYER` and script12.cpp's five model commands
  (`TASK_USE_CLOSEST_MAP_ATTRACTOR`, `ATTACH_ANIMS_TO_MODEL`, `GET_USER_OF_CLOSEST_MAP_ATTRACTOR`,
  `ALLOCATE_STREAMED_SCRIPT_TO_OBJECT`, `SET_CHAR_USES_COLLISION_CLOSEST_OBJECT_OF_TYPE`), as the issue scoped it.
  The other 22 sites of the same `UsedObjectArray[-model]` read are listed below, not fixed here.
- **The mission count.** `ReadMultiScriptFileOffsetsFromScript` reads at most `NUM_MULTI_SCRIPTS` (200) offsets and
  says in the log which missions it left out (`PortLogWarn`). `NumberOfMissionScripts` keeps main.scm's count: it is
  saved, and the missions past 200 are refused by `IsMissionScriptIndexValid` anyway.
- **Player 2 without a ped: `CWorld::HasPlayerPed` and `CWorld::HasPlayerClothes`.** Of #6160's 54 player commands,
  32 call through the player's `pPed`, null for player 1 in a single-player game; they now require the ped (for the
  three that take a negative index as the player in focus, only an index of 0 or more is tested). The four clothes
  commands (`IS_PLAYER_WEARING`, `GIVE_PLAYER_CLOTHES`, `GIVE_PLAYER_CLOTHES_OUTSIDE_SHOP`, `GET_CLOTHES_ITEM`) need
  `PlayerPedData.m_pClothes`, not the ped: the ped allocates it, and it stays after a two-player game's second ped is
  removed (`CGameLogic::Remove2ndPlayerIfPresent`), so they test that. The other 17 (score, wheelie stats, the
  player's own flags) never touch the ped and keep #6160's index test.
- Android has the same unchecked indices; no source but Android's was read.

**Checked.**
- Stress: a scratch hook at the end of `CTheScripts::Process` (never committed), the Linux port i386 built headless
  (null renderer and audio), bwrap with the whole tree read-only but the run's folder, no input devices, no /run/udev
  or /run/user, its own network, scratch HOME/XDG/GTASA_USER_DIR, audio off, a new game (`GTASA_PORT_PLAY`), on its
  300th script frame. Each test ran in a forked child (20 s alarm), through `ProcessOneCommand` on a scratch script,
  comparing the memory around the table before and after. 469 tests on each build.
  - **Pads** 0, 1, 2, 5, -1, -1000, 100000, the 13 commands. main: 15 crashed (`IS_BUTTON_PRESSED` and
    `GET_PAD_STATE` for -1, -1000, 100000, and every one of the 12 that touch the pad for 100000), 24 wrote a byte
    outside `Pads` (the 8 flag commands for 2, 5 and -1), `IS_PLAYER_CONTROL_ON` was true for 2, 5, -1 and -1000, the
    sticks for -1000 read 932,21513,16707,18515. Here: no crash, no byte outside, 0 for the values; 0 and 1 as main.
  - **Gangs** 0, 9, 10, 16, -1, -30, 1000. main: 10, 16, -1 and -30 wrote 3 to 10 bytes outside `CGangs::Gang`.
    Here: only 0 and 9 set (22/23/24, as main).
  - **Models** -1, -100, -394, -395, -400, -5000, -2147483647, INT_MIN, the six commands. main: past -394 the read
    came from past the table (zeros in this build, so model 0: `ALLOCATE_STREAMED_SCRIPT_TO_OBJECT` added a brain for
    it); -2147483647 made `IS_LAST_BUILDING_MODEL_SHOT_BY_PLAYER` true and crashed `ATTACH_ANIMS_TO_MODEL`. Here:
    ignored; -1, -100 and -394 as main.
  - **Missions**: main.scm's header in `ScriptSpace`, its count patched to 135, 200, 201, 300, 1000, then
    `ReadMultiScriptFileOffsetsFromScript`. main: 201 overwrote `MainScriptSize`, 300 wrote 197 bytes past the table
    (`NumberOfMissionScripts` itself became 22111), 1000 wrote 2081. Here: nothing past the table; an unforked run
    logged "main.scm: 300 missions, more than the 200 the game holds; missions 200 to 299 are left out".
  - **Players**, the 53 commands (and `CREATE_PLAYER` for the two-player setup) with 0, 1, 2, -3 in the new game, and
    with 0 and 1 after `CREATE_PLAYER 1` (a two-player game). main: with player 1 in the single-player game, 36 of the
    53 crashed (SIGSEGV through the null `pPed`, at 0x0 to 0x71c; main's crash handler then stalled in the forked
    child, so the alarm ended each), exactly the 36 now tested. Here: none crashed, `GET_PLAYER_CHAR` and
    `GET_PLAYER_GROUP` gave -1, `STORE_WANTED_LEVEL` and `GET_CLOTHES_ITEM` 0. Every other test (players 0, 2, -3, and
    both players of the two-player game) gave main's results, command by command. `BUILD_PLAYER_MODEL` for the second
    player of the two-player game hung in the forked child on both builds: it waits for the streaming thread, which
    fork doesn't copy (the harness's, not the game's).
  - Evidence: images/6161/6161-script-indices-stress.jpg in the wiki.
- `ctest`: 12 of 13 on both builds (`crash_notice` fails in this sandbox on both). `save-roundtrip.py codec` and
  `codec --ps2`: 51 blocks of 3 saves, the same as main's.
- `tools/format.py --check` (clang-format 21.1.8) and `tools/check-system-calls.py` pass.

**Not done.** Other script commands with the same kind of unchecked index, found while checking (not fixed here):
- `UsedObjectArray[-model]` at 22 more sites: `CREATE_OBJECT` (script.cpp), `CREATE_PICKUP`, `REQUEST_MODEL`,
  `HAS_MODEL_LOADED`, `MARK_MODEL_AS_NO_LONGER_NEEDED`, `CREATE_OBJECT_NO_OFFSET` (script3.cpp),
  `CREATE_PICKUP_WITH_AMMO`, `SET_VISIBILITY_OF_CLOSEST_OBJECT_OF_TYPE`, `SWAP_NEAREST_BUILDING_MODEL` (both models,
  script4.cpp), `GET_VEHICLE_MOD_TYPE`, `ADD_VEHICLE_MOD`, `REMOVE_VEHICLE_MOD`, `REQUEST_VEHICLE_MOD`,
  `HAS_VEHICLE_MOD_LOADED`, `MARK_VEHICLE_MOD_AS_NO_LONGER_NEEDED` (script9.cpp),
  `IS_CLOSEST_OBJECT_OF_TYPE_SMASHED_OR_DAMAGED` (script10.cpp), `SET_USES_COLLISION_OF_CLOSEST_OBJECT_OF_TYPE`,
  `IS_MODEL_IN_CDIMAGE`, `GET_MODEL_DIMENSIONS`, `HAS_OBJECT_OF_TYPE_BEEN_SMASHED` (script11.cpp),
  `DOES_OBJECT_HAVE_THIS_MODEL` (script13.cpp). `IsUsedObjectModelValid` is there for them.
- `ReadObjectNamesFromScript` reads main.scm's object-name count into `UsedObjectArray`'s 395 entries untested, as
  the mission count was (a modified main.scm only).
- `GET_CHAR_WEAPON_IN_SLOT` indexes `m_WeaponSlots[slot - 1]` untested (script7.cpp); `IS_CAR_PASSENGER_SEAT_FREE`
  tests only the seat's upper bound, not a negative seat (script6.cpp); `IS_CAR_TYRE_BURST` on a bike folds wheels 2
  and 3 but indexes `m_nWheelStatus` with any other value (script6.cpp).
- Positive model ids aren't tested against the model table anywhere in the scripts (another table).
