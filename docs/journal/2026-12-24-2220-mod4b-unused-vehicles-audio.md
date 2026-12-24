# 2026-12-24: unused locals and statics in Vehicles and Audio (mod4b, #5854 phase 4)

**Done.** clang's `-Wunused-variable`, `-Wunused-but-set-variable`, `-Wunused-const-variable` and
`-Wunused-private-field` are gone from `src/Game/Vehicles/` and `src/Game/Audio/` (x86-64 build with the phase-4
warning set: none left there).

- Unused locals and file-scope statics deleted, with the comments that only explained them as DWARF or matching
  leftovers ("unused: libGTASA's DWARF (…, const 0)", the `.data` gaps named `*_UNUSED*`, the ranges nothing reads).
- Calls with effects stay as plain statements: `ProcessBuoyancy`'s `GetRandomNumberInRange(128, 160)` (it moves the
  random sequence on), `sscanf` in `WaterLevelInitialise`, `GetNearestCarDoor` in the train's door code,
  `NormaliseAndMag` in the vehicle light code. Pure ones (the time cycle's colour getters, `GetZoneInfo`,
  `GetColModel`, `GetModelInfo`, the pad's getters) went with their variables.
- `CAEPedlessSpeechAudioEntity::SoundPtrs` keeps its place (the class's layout), marked `[[maybe_unused]]`.
- **Behaviour change (garbage read):** `CAutomobile::TankControl` declared a second `ShotOrigin` in the branch for a
  tank without a `misc_c` frame, which hid the outer one, so the shell started from an uninitialised vector. The inner
  declaration is now an assignment. Only a tank model without that frame (a modded Rhino) takes that branch.

**Next.** The other warnings of the area (sign compares, fall-throughs, switch defaults, the uninitialised reads),
then Core and Control's unused locals, then clang-tidy's findings.
