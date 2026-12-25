# 2026-12-24: clang-tidy's bugprone/misc/performance findings in Core, Control, Vehicles and Audio (mod4b, #5854 phase 4)

**Done.** The non-analyzer findings of the gate's clang-tidy config in mod4b's area (the analyzer's come next, by
folder), all behaviour-neutral:

- `misc-definitions-in-headers` (43): the lookup tables of `Audio/PC/*Speech.h`, `Pain.h`, `RadioLookup.h` and
  `Core/StatsDisplayList.h`, each included by one unit, are `inline` variables (same names, same data).
- `bugprone-too-small-loop-variable` (22): loop counters as wide as their bound (`Int32` for the sound manager's
  channel loops, the radio's history, the garages' collision spheres, the path regions, the pickups' messages, the
  script's long text labels; `UInt32` for the static channel's loop slots and the heli's search lights). The values
  are small counts either way. `garages.cpp:364` is left for #5899, which changes that line.
- `bugprone-unhandled-self-assignment` (3): `CPointRoute`, `CPatrolRoute` and `CVehicleAnimGroup` copy only when the
  source is another object (a self-copy was a no-op anyway).
- `misc-redundant-expression` (4): `CCamera::CamControl`'s Obbe-cam test listed `MODE_PED_DEAD_BABY` and
  `MODE_PLAYER_FALLEN_WATER` twice (the repeats went); `Process_DW_HeliChaseCam`'s `camId` is 0 with a comment
  instead of `MODE_DW_HELI_CHASE - MODE_DW_HELI_CHASE`; `UserSettings`' finite tests use `isfinite` for `x - x == 0`.
- `bugprone-pointer-arithmetic-on-polymorphic-object`: `CVehicle::RemoveWinch`'s rope ID is written as the byte
  offset PC's `this + 29` gives (29 vehicles on), with a comment (it never matches `UpdateWinch`'s ID; nothing calls
  `RemoveWinch`).
- `bugprone-undefined-memory-manipulation`: `CopyToMatrixSerialize`'s source cast to `const void *`.
- `bugprone-not-null-terminated-result`, `clang-analyzer-unix.Stream`: `UserSettings`' file read stops at the first
  short read, and the NUL test is `std::string::find`.
- NOLINT with a reason where PC's form is the point: `bugprone-parent-virtual-call` (6: the BMX, heli and plane skip
  their parent class's `ProcessControl`/`PreRender`/`Render` as PC does), `misc-unconventional-assign-operator`
  (`CAESound`'s PC signature), `performance-unnecessary-copy-initialization` (the two `CFontDetails` snapshots in
  `Render2dStuff`, which must be copies), `misc-confusable-identifiers` (`SND_BANK_SCRIPT_HEI`, the DWARF's name).

**Next.** clang-analyzer's findings in the area (115), by folder.
