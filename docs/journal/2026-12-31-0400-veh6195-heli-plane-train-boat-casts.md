# 2026-12-31: heli, plane, train and boat script commands test the vehicle's type (#6195)

**Done.** What #6194's journal (#6188) found and left: script commands that cast to `CHeli`, `CPlane`, `CTrain` or
`CBoat` with no type test, `POP_CAR_BOOT` on a model with no boot, and the Pay 'n' Spray's `m_BlowUpTimer` on a bike.
Same form as #6194: a wrong type does nothing, or reads 0, -1 or false, and every command still reads all its
parameters. Based on the pitch-and-roll follow-up of #6188 (#6197's branch, veh6188b), which wasn't merged yet. Each fix has a
comment saying what PC did. Nothing touched is saved. Android has the same code; no other source was used.
- **Flight heights.** `PLANE_ATTACK_PLAYER`, `PLANE_FOLLOW_ENTITY`, `HELI_ATTACK_PLAYER`, `HELI_FOLLOW_ENTITY`,
  `POLICE_HELI_CHASE_ENTITY`, `HELI_KEEP_ENTITY_IN_VIEW` and `PLANE_ATTACK_PLAYER_USING_DOG_FIGHT` cast to `CHeli`
  and set `m_MinHeightAboveTerrain`; PC's scripts give the `PLANE_` ones planes. `CHeli` and `CPlane` keep
  `m_LowestFlightHeight` (+0x9a8) and `m_MinHeightAboveTerrain` (+0x9b0) at the same offsets, so on PC a plane got
  its own field through the heli cast. Both stay valid: the commands take a heli or a plane
  (`CVehicle::IsHeliOrPlane`) and write through `CAutomobile::SetMinHeightAboveTerrain`, which picks `AsHeli` or
  `AsPlane`; any other vehicle does nothing (no mission set). `TellHeliToGoToCoors` and `TellPlaneToGoToCoors` write
  their heights through the same helpers (and `SetLowestFlightHeight`), so a car, quad or monster truck given
  `HELI_GOTO_COORDS`, `HELI_LAND_AT_COORDS` or `PLANE_GOTO_COORDS` still gets the mission as on PC, and nothing
  written past its end (car, monster truck) or into its own members (a quad's).
- **Plane only:** `PLANE_FLY_IN_DIRECTION` (its `m_FlightDirectionAvoidingTerrain` is a heli's
  `m_bStopFlyingForAWhile` and swat bytes), `SET_PLANE_THROTTLE` (a heli's `m_fThrottleControl`),
  `PLANE_STARTS_IN_AIR` (a heli's search light; the Hydra's hydraulics line is inside the test), and
  `SET_PLANE_UNDERCARRIAGE_UP` (`SetGearUp` reads `pFlyingHandling` and sets `Damage`'s four wheels).
  `GET_PLANE_UNDERCARRIAGE_POSITION` gives 0 (wheels down) on anything else.
- **Train only** (`GetBaseVehicleType() == VEHICLE_TYPE_TRAIN`, `AsTrain`): `GET_TRAIN_CARRIAGE` and
  `GET_TRAIN_CABOOSE` give -1 on anything else, `HAS_TRAIN_DERAILED`, `FIND_TRAIN_DIRECTION` and
  `IS_NEXT_STATION_ALLOWED` fail, and `DELETE_MISSION_TRAIN`, `MARK_MISSION_TRAIN_AS_NO_LONGER_NEEDED`,
  `SET_MISSION_TRAIN_COORDINATES`, `SET_TRAIN_FORCED_TO_SLOW_DOWN`, `SKIP_TO_NEXT_ALLOWED_STATION`, `SET_TRAIN_SPEED`
  and `SET_TRAIN_CRUISE_SPEED` do nothing. `DELETE_MISSION_TRAIN` and `MARK_..._NO_LONGER_NEEDED` keep their test of
  an empty handle.
- **`ANCHOR_BOAT`** takes a boat only (`AsBoat`).
- **`POP_CAR_BOOT`**: `CAutomobile::PopBoot` returns when `m_aCarNodes[CAR_BOOT]` is null. PC made a matrix of the
  null frame: a crash on the plane, heli and monster truck tried.
- **The Pay 'n' Spray** resets a bike's own `CBike::m_BlowUpTimer` (+0x7bc) and a car's as before. PC wrote the car's
  (+0x8e4) past the bike's end, marked "original bug" in the code. Not exercised at run time here: the respray needs the
  player driving a bike into a garage; the change is the type test and the bike's own member.

**How it was checked.**
- Stress run: the same scratch hook as #6194 (never committed): the nine vehicles (car 400, Dodo, Maverick, quad,
  Monster, NRG-500, BMX, Speeder, Streak) streamed in by the parent before any fork, then each command form on each in
  a forked child, the pool slot's spare bytes filled with 0x41, the command through `ProcessOneCommand`, and a
  `PreRender` and a `ProcessControl` of the vehicle after. 26 forms of these commands and 4 of #6194's
  (`POP_CAR_BOOT`, `HELI_GOTO_COORDS`, `HELI_LAND_AT_COORDS`, `PLANE_GOTO_COORDS`), plus #6194's own forms again, on
  main and on this branch, twice each. The Linux port, i386, headless, in bwrap with the game read-only, no input
  devices, no /run/udev or /run/user, no network, scratch HOME/XDG/GTASA_USER_DIR, audio off.
  - main: of the 201 tests of a command on the wrong kind of vehicle, 23 crashed (`IS_NEXT_STATION_ALLOWED` on the
    five automobiles; `SKIP_TO_NEXT_ALLOWED_STATION` on all eight non-trains; `SET_PLANE_UNDERCARRIAGE_UP` both ways
    and `SET_TRAIN_SPEED` on a bike and BMX; `GET_TRAIN_CARRIAGE`, `GET_TRAIN_CABOOSE` and `DELETE_MISSION_TRAIN` on
    a boat; `ANCHOR_BOAT` on a BMX) and 119 more wrote into the vehicle or past it; `DELETE_MISSION_TRAIN` deleted
    the car, plane, heli, quad, monster truck, bike and BMX; `GET_PLANE_UNDERCARRIAGE_POSITION` read the spare bytes
    (12.08); a bike read as derailed. `POP_CAR_BOOT` crashed on the plane, heli and monster truck.
  - Here: those 201 no crash and nothing written; `POP_CAR_BOOT` nothing on those three; the heli and plane missions
    on a car, quad or monster truck as main's but for the heights.
  - Valid kinds (heli or plane for the heights, plane, train, boat) and every other #6194 form: main's results, but
    for `GET_TRAIN_CABOOSE`'s handle and `DELETE_MISSION_TRAIN`'s freed memory, which differ from run to run on main
    too.
  - On main and here alike, the test's own: `POLICE_HELI_CHASE_ENTITY` with no target (-1, -1) crashes the heli's
    `ProcessControl`, and `SKIP_TO_NEXT_ALLOWED_STATION` on a lone derailed train made by `CreateCarForScript` never
    returns (the 20 s alarm). PC's scripts give the chase a target and skip on a train on its track.
- ctest: 12 of 13 in the headless build, `crash_notice` failing in this sandbox on main and here.
- `save-roundtrip.py codec` and `codec --ps2`: 51 blocks of 3 saves, the same as main.
- `tools/format.py --check` (clang-format 21.1.8) and `tools/check-system-calls.py` pass. Only the Linux i386 port was
  built locally; `gates` builds the rest.

**Left.** `CAutomobile`'s own `static_cast<CPlane *>(this)` reads of `m_fThrottleControl` (Automobile.cpp) are game
code, not script commands, and weren't looked at here.
