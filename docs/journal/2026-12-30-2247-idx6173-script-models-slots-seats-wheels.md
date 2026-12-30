# 2026-12-30: script model ids, object names, weapon slots, seats and wheels outside their tables (#6173)

**Done.** The rest of what #6161's journal listed: script commands that index a table with a value the script gives,
unchecked. Same family as #6100-#6171 and the same form: one helper per table on its owner, and a value outside it
is ignored. A test fails, a value read is 0, a handle is -1, and everything else does nothing. Every command still
reads all its parameters (the checks come after `CollectParameters` and after any text label), so the script stays
in step.
- **Negative model ids: `CTheScripts::IsUsedObjectModelValid`**, added here identically to #6171 (its declaration in
  script.h, its definition and the `portlog.h` include in script5.cpp), so the two merge cleanly in either order. The
  22 other `UsedObjectArray[-model]` sites now test it first: `CREATE_OBJECT`, `CREATE_PICKUP`, `REQUEST_MODEL`,
  `HAS_MODEL_LOADED`, `MARK_MODEL_AS_NO_LONGER_NEEDED`, `CREATE_OBJECT_NO_OFFSET`, `CREATE_PICKUP_WITH_AMMO`,
  `SET_VISIBILITY_OF_CLOSEST_OBJECT_OF_TYPE`, `SWAP_NEAREST_BUILDING_MODEL` (both models), the six vehicle-mod
  commands, `IS_CLOSEST_OBJECT_OF_TYPE_SMASHED_OR_DAMAGED`, `SET_USES_COLLISION_OF_CLOSEST_OBJECT_OF_TYPE`,
  `IS_MODEL_IN_CDIMAGE`, `GET_MODEL_DIMENSIONS`, `HAS_OBJECT_OF_TYPE_BEEN_SMASHED` and `DOES_OBJECT_HAVE_THIS_MODEL`.
- **Positive model ids: `CModelInfo::IsModelIndexValid`** (0 to `NUM_MODEL_INFOS` - 1). It is tested wherever the
  script's model indexes the model infos or the streaming's table:
  - after the negative id is turned into its object's model at the sites above that index a table. A name main.scm
    gives that no `.ide` has leaves its `Index` at -1, which PC then used as a model;
  - `CREATE_CAR`, `CREATE_CHAR`, `CREATE_CHAR_INSIDE_CAR`, `CREATE_CHAR_AS_PASSENGER`, `CREATE_CHAR_AT_ATTRACTOR`,
    `CREATE_SWAT_ROPE`, `IS_MODEL_AVAILABLE`, `GIVE_REMOTE_CONTROLLED_MODEL_TO_PLAYER`, `IS_THIS_MODEL_A_CAR`,
    `_BOAT`, `_PLANE`, `_HELI`, `CREATE_EMERGENCY_SERVICES_CAR`, `GET_CAR_MODEL_VALUE`, `SET_PLAYER_MODEL`,
    `CUSTOM_PLATE_DESIGN_FOR_NEXT_CAR`, `CUSTOM_PLATE_FOR_NEXT_CAR`;
  - `ATTACH_ANIMS_TO_MODEL`, in `ScriptAttachAnimGroupToCharModel` and
    `AddToListOfSpecialAnimGroupsAttachedToCharModels`. Those are functions, not the command's case, which #6171
    changes. The list is saved; its layout and the save code are unchanged, it only stops listing a bad model.
  - The sites that only compare the model with an entity's (the closest-object searches, `DOES_OBJECT_HAVE_THIS_MODEL`,
    the old model of the building swap) need only the negative test.
  - `IS_THIS_MODEL_A_BIKE` is a stub on PC that reads no parameter; it is left as it is.
- **Object names:** `ReadObjectNamesFromScript` cuts main.scm's count to `NUM_USED_OBJECTS` and logs it. The lines
  are #6174's (#6065, open), copied word for word so that the two merge cleanly. #6174 also grows the array to 4096,
  and `IsUsedObjectModelValid` follows it. `NumberOfUsedObjects` isn't saved, so it is cut too: that also bounds
  `UpdateObjectIndices`, which wrote past the array after it.
- **`GET_CHAR_WEAPON_IN_SLOT`: `CPed::IsWeaponSlotValid`.** The script's slots count from 1; outside 1 to 13 it gives
  0 for the type, the ammo and the model.
- **`IS_CAR_PASSENGER_SEAT_FREE`: `CVehicle::IsPassengerSeatValid`.** PC tested only `m_nMaxPassengers`, so a negative
  seat read before `pPassengers` (and was "free" whenever that memory was 0).
- **`IS_CAR_TYRE_BURST`: `CDamageManager::IsWheelIndexValid`.** A wheel other than 0-3 (or 4, any wheel) fails the
  test, on a bike and on a car: the car's `Damage.GetWheelStatus` read past `m_Wheel` too.
- Android has the same unchecked indices; no source but Android's was read.

**Checked.**
- Stress: a scratch hook at the start of `CTheScripts::Process` (never committed), the Linux port i386 built headless
  (null renderer and audio), bwrap with the tree and the game read-only but the run's folder, no input devices, no
  /run/udev or /run/user, its own network, scratch HOME/XDG/GTASA_USER_DIR, audio off, a new game
  (`GTASA_PORT_PLAY`), on its 300th script frame. The parent loaded models 400, 481, 7, 1220 and 1010, and made a
  Landstalker (one wheel burst), a BMX and a box. Each test ran in a forked child (20 s alarm) through
  `ProcessOneCommand` on a scratch script. It recorded whether the program counter ended where the encoded command
  ends, the compare flag, the stored values, and the bytes changed before, in and past `UsedObjectArray`, around
  `ms_modelInfoPtrs` and `ms_aInfoForModel`, and in the car, bike and player ped. A `NOP` baseline changed none.
  480 tests on each build:
  - **Bad values** (357 tests):
    - main: 121 crashed and 37 wrote outside a table. `REQUEST_MODEL`, `MARK_MODEL_AS_NO_LONGER_NEEDED` and the
      vehicle-mod pair wrote streaming info for -395 to INT_MIN, 20000 and 26000. With INT_MIN, `CREATE_CHAR` and
      the other ped commands made a CJ ped (model 0), and `SET_PLAYER_MODEL` changed CJ.
    - main: 51 gave wrong answers. `HAS_MODEL_LOADED` and `IS_MODEL_IN_CDIMAGE` were true for -395, and
      `CREATE_PICKUP` made a pickup for every bad id. `GET_CHAR_WEAPON_IN_SLOT` read slot 14 as 55, 6236160, 355. A
      negative seat was "free", on the car and the bike.
    - main: a names count of 396, 500, 1000 or 3000 crashed (an earlier run wrote 10,296 bytes past the array for 500
      without crashing).
    - Here: no crash, nothing written outside a table, and every script in step. A test failed, a value was 0, a
      handle -1.
    - The names tests changed only what main.scm names: entries 389 to 394 of the array, `NumberOfUsedObjects`
      (one byte) and `CModelInfo::ms_lastPositionSearched`, as the valid count does. An unforked run logged
      "main.scm: 500 object names, more than the 395 the game holds; the rest are left out".
  - **Valid values** (123 tests): the real model, -1, -100 and -394 for every model command, slots 1-13, seats 0-2,
    wheels 0-4, and names counts of 389 and 395. All gave main's results, command by command. Handles were compared
    by kind, since pool slots differ from run to run.
    - `CREATE_EMERGENCY_SERVICES_CAR` with model 400 changes 16 bytes of path state differently from one main run to
      the next. A second pair of runs matched.
  - Evidence: images/6173/6173-script-indices-stress.jpg in the wiki.
- `ctest`: 12 of 13 on both builds (`crash_notice` fails in this sandbox on both). `save-roundtrip.py codec` and
  `codec --ps2`: 51 blocks of 3 saves, the same as main's.
- `tools/format.py --check` (clang-format 21.1.8) and `tools/check-system-calls.py` pass. Test merges with #6171's
  and #6174's branches are clean.

**Not done.** More script commands with the same kind of unchecked value, found while checking (not fixed here):
- `GET_CHAR_IN_CAR_PASSENGER_SEAT` indexes `pPassengers[seat]` with no test at all (script6.cpp).
- `BURST_CAR_TYRE` and `FIX_CAR_TYRE` pass the script's wheel on untested (script7.cpp, script9.cpp).
- `GET_NUM_OF_MODELS_KILLED_BY_PLAYER` indexes `CDarkel::RegisteredKills[model][player]`, and
  `RESET_NUM_OF_MODELS_KILLED_BY_PLAYER` its player, untested (script3.cpp).
- `CREATE_CAR_GENERATOR(_WITH_PLATE)` keeps the script's model (-1 is a random car) for the generator to request
  later. That model is saved, so it needs its own look.
- After #6171 lands, `ATTACH_ANIMS_TO_MODEL`'s case and #6171's other five model sites in script12.cpp could test the
  positive model at the command, as here.
- A model id inside the table whose model info is null (an id no `.ide` defines) still crashes the commands that call
  through it, on PC as here.
