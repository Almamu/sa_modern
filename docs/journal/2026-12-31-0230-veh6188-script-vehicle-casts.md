# 2026-12-31: script vehicle commands test the vehicle's base type (#6188)

**Done.** What #6187's journal (#6185) found and left, and the rest of the kind: script commands that took any vehicle
as a `CAutomobile` (or, in `SET_CAR_TRACTION`, any non-car as a `CBike`) with no type test, so a bike, BMX, boat or
train got `CAutomobile`'s members written or read at their offsets. `grep` of `src/Game/Control` for casts to
`CAutomobile` and `CBike` gave 27 commands; each now tests `GetBaseVehicleType()`, #6187's test, and casts with
`AsAutomobile` / `AsBike` (#6074). No new helper: the test is one line, and `AsAutomobile`'s comment names it.
- **A car, or a vehicle built on one** (`VEHICLE_TYPE_CAR`: `CPlane`, `CHeli`, `CQuadBike`, `CMonsterTruck` and
  `CTrailer` all derive from `CAutomobile` and set no other base type), behaves exactly as before.
- **A bike or BMX** uses its own data where it has an equivalent: `SET_CAN_RESPRAY_CAR` sets
  `CBike::m_nBikeFlags.bShouldNotChangeColour`, and the Pay 'n' Spray (`garages.cpp`) reads that flag for a bike now
  (PC read and wrote the car's flag at +0x868, past the bike's 0x814 bytes, so the pair agreed only through the pool
  slot's spare bytes); `SET_CAR_TRACTION` sets `CBike::m_fExtraTractionMult` as it did. Nothing else has a bike
  equivalent (doors, boot, panels, nitro, heli and plane missions, taxi light, upside-down and visible damage flags,
  moving parts): those do nothing.
- **A boat or train** does nothing, but for doors: `OPEN_CAR_DOOR`, `OPEN_CAR_DOOR_A_BIT` and `CLOSE_ALL_CAR_DOORS`
  reached `CTrain::OpenDoor` through the vtable on PC, so a train's front doors moved. They still do, through the
  train's own `OpenDoor` (which tests its own frame), without the car-node read (`m_aCarNodes` at +0x648 is inside a
  train's `Door[]`). A boat's `OpenDoor` is CVehicle's empty one, and a bike's doors are all missing, as on PC.
- **Reads** on a vehicle not built on `CAutomobile`: `GET_DOOR_ANGLE_RATIO` and `GET_CAR_MOVING_COMPONENT_OFFSET`
  give 0.0; `IS_CAR_DOOR_DAMAGED` and `IS_CAR_TYRE_BURST` (boat, train) fail.
- **`GET_CAR_PITCH` and `GET_CAR_ROLL` give the real pitch and roll of any vehicle**: the user's choice, made after
  #6194 had merged with them giving 0 on a non-automobile, so it came in a follow-up pull request. `CAutomobile::GetCarPitch` and `GetCarRoll` read only the matrix, so PC's values on a bike, boat or
  train were already right, through the cast. Their sums are CVehicle's now (`GetMatrixPitch`, `GetMatrixRoll`, the
  same operations), `CAutomobile`'s two call them (their only callers were these commands), and the commands call
  them on any vehicle with no cast.
- Every command still reads all its parameters. Each fix has a comment saying what PC did. Nothing touched is saved.
  Android has the same code; no other source was used.
- The commands: `POP_CAR_DOOR`, `FIX_CAR_DOOR`, `OPEN_CAR_DOOR`, `GET_CAR_ROLL` (script9.cpp); `POP_CAR_BOOT`,
  `CLOSE_ALL_CAR_DOORS`, `SET_HELI_ORIENTATION`, `CLEAR_HELI_ORIENTATION`, `PLANE_GOTO_COORDS` (script7.cpp);
  `OPEN_CAR_DOOR_A_BIT`, `CONTROL_CAR_DOOR`, `GET_DOOR_ANGLE_RATIO`, `IS_CAR_DOOR_DAMAGED`,
  `CONTROL_MOVABLE_VEHICLE_PART`, `GET_CAR_MOVING_COMPONENT_OFFSET` (script12.cpp); `DAMAGE_CAR_PANEL`,
  `DAMAGE_CAR_DOOR`, `GET_CAR_PITCH`, `HELI_LAND_AT_COORDS` (script10.cpp); `SET_TAXI_LIGHTS`, `SET_CAN_RESPRAY_CAR`
  (script3.cpp); `SET_UPSIDEDOWN_CAR_NOT_DAMAGED`, `SET_CAR_TRACTION`, `IS_CAR_TYRE_BURST`, `HELI_GOTO_COORDS`
  (script6.cpp); `SET_CAR_CAN_BE_VISIBLY_DAMAGED` (script11.cpp); `GIVE_NON_PLAYER_CAR_NITRO` (script13.cpp).
- Left as they are: `SET_TARGET_CAR_FOR_MISSION_GARAGE` (the garage keeps the pointer only, compared and destroyed as
  a vehicle), `IS_CAR_IN_WATER` (tested for the Vortex model), `PLANE_STARTS_IN_AIR`'s hydraulics (the Hydra), and
  `CREATE_RANDOM_CAR_FOR_CAR_PARK` (a switch on the type).

**How it was checked.**
- Stress run: a scratch hook in `CTheScripts::Process` (never committed) waited from the 300th script frame of a new
  game until the nine models were streamed in (car 400, Dodo 593, Maverick 487, quad 471, Monster 444, NRG-500 522,
  BMX 481, Speeder 452, Streak 538; a forked child has no CD stream thread, so the parent loads them), then ran 29
  forms of the 27 commands on each, 261 tests a run, on main and on this branch (main merged in after #6187 landed),
  twice each. The Linux port, i386, headless (null renderer and audio), in bwrap with the game read-only, no input
  devices, no /run/udev or /run/user, no network, scratch HOME/XDG/GTASA_USER_DIR, audio off. Each test in a forked
  child (20 s alarm, the crash handler reset): `CreateCarForScript`, the bytes past the vehicle's class up to the pool
  stride (0xa18) filled with 0x41 as a slot's last vehicle might leave them, the command through `ProcessOneCommand`
  on a scratch script, then the stored value or compare flag, whether the program counter ended at the command's end,
  the bytes changed in the slot (inside the vehicle and past it), and a `PreRender` of the vehicle.
  - main: 10 crashes on a bike, BMX, boat or train (`POP_CAR_DOOR`, `FIX_CAR_DOOR`, `CONTROL_CAR_DOOR` on a bike and
    BMX; `GIVE_NON_PLAYER_CAR_NITRO` on all four, killing the spare bytes as particle systems), and
    `CONTROL_CAR_DOOR` of the boot on a boat in one run of two. The door commands wrote 1 to 8 bytes of a boat's or
    train's own members; the flag commands wrote +0x868, `SET_HELI_ORIENTATION` +0x954 and the heli and plane missions
    11 to 13 bytes, past the end of all four; `SET_CAR_TRACTION` wrote a boat's member and past a train's end; a bike's
    door angle read 1.0 and its door read as damaged.
  - Here: no crash on those four, nothing written but a bike's own respray flag and traction and a train's door angle
    (the same bytes as main), and the reads 0 or false. Both runs the same.
  - After the pitch and roll change, those two commands again on all nine vehicles, each tilted first by a
    different rotation: every value main's, bit for bit, the bike's, BMX's, boat's and train's included.
  - The car, plane, heli, quad and monster truck results (145 a run) are main's, line for line.
  - `POP_CAR_BOOT` on the plane, heli and monster truck crashes on main and here: `PopBoot` makes a matrix of
    `m_aCarNodes[CAR_BOOT]`, which those models don't have. A vehicle built on CAutomobile is left as it was; it's for
    its own issue.
- ctest: 12 of 13 in the headless build, `crash_notice` failing in this sandbox on main and here.
- `save-roundtrip.py codec` and `codec --ps2`: 51 blocks of 3 saves, the same as main.
- `tools/format.py --check` (clang-format 21.1.8) and `tools/check-system-calls.py` pass. Only the Linux i386 port was
  built locally; `gates` builds the rest.

**Next.** The same kind of cast to other vehicle classes, not done here:
- `CHeli`: `PLANE_ATTACK_PLAYER`, `PLANE_FOLLOW_ENTITY`, `HELI_ATTACK_PLAYER`, `HELI_FOLLOW_ENTITY`,
  `POLICE_HELI_CHASE_ENTITY`, `HELI_KEEP_ENTITY_IN_VIEW` (script10.cpp), `PLANE_ATTACK_PLAYER_USING_DOG_FIGHT`
  (script12.cpp), and `CAutomobile::TellHeliToGoToCoors`, which writes `CHeli`'s heights into any automobile;
- `CPlane`: `PLANE_FLY_IN_DIRECTION`, `SET_PLANE_THROTTLE`, `PLANE_STARTS_IN_AIR` (script10.cpp),
  `SET_PLANE_UNDERCARRIAGE_UP`, `GET_PLANE_UNDERCARRIAGE_POSITION` (script12.cpp), and `TellPlaneToGoToCoors`;
- `CTrain`: `GET_TRAIN_CARRIAGE`, `DELETE_MISSION_TRAIN`, `MARK_MISSION_TRAIN_AS_NO_LONGER_NEEDED`,
  `SET_MISSION_TRAIN_COORDINATES` (script10.cpp), `HAS_TRAIN_DERAILED` (script12.cpp), `SET_TRAIN_FORCED_TO_SLOW_DOWN`,
  `FIND_TRAIN_DIRECTION`, `IS_NEXT_STATION_ALLOWED`, `SKIP_TO_NEXT_ALLOWED_STATION` (script13.cpp), `SET_TRAIN_SPEED`,
  `SET_TRAIN_CRUISE_SPEED`, `GET_TRAIN_CABOOSE` (script9.cpp);
- `CBoat`: `ANCHOR_BOAT` (script4.cpp);
- the Pay 'n' Spray writes `CAutomobile::m_BlowUpTimer` into a bike (`garages.cpp`, marked "original bug");
- `POP_CAR_BOOT` on a vehicle with no boot frame (above).
