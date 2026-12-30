# 2026-12-30: cast2, CPedIntelligence::GetNearbyPed and GetNearbyVehicle (#6074)

**Done.** One of #6074's later-pass items: a typed accessor for the entity scanners' nearby peds and vehicles.

- **The accessors** (PedIntelligence.h, defined in PedIntelligence.cpp, which has both classes complete):
  `CPed *GetNearbyPed(int32 i)` and `CVehicle *GetNearbyVehicle(int32 i)`.
  - They return the ped scanner's or the vehicle scanner's entry `i` as the ped or vehicle it is. Each scanner
    only scans its own sector lists.
  - `GetNearbyPeds()` and `GetNearbyVehicles()`, the `CEntity **` arrays, stay as they are for the code that passes
    the whole array on (the sexy ped and vehicle scanners, `IsTargetBlocked`).
- **The users:** 22 casts of an array entry are gone, in Events.cpp, PedIntelligence.cpp, PlayerPed.cpp,
  TaskAttack.cpp, TaskBasic.cpp, TaskCar.cpp, TaskGangs.cpp, TaskGoTo.cpp, ShotInfo.cpp and script6.cpp (the
  nearby-ped loop of a script command, not its parameter decoding).
  - Where a loop held the entry as a `CEntity *` and cast it to a second, typed local, the loop now has one typed
    local, named after the old typed one.
- **Not changed:** Camera.cpp's three uses are in Core, which #6118 is changing; they can follow once it merges.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over Task, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless pixel
compare against main, through the no-audio wrapper.
