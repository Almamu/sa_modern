# 2026-12-24: unused locals and statics in Core and Control (mod4b, #5854 phase 4)

**Done.** clang's `-Wunused-variable`, `-Wunused-but-set-variable` and `-Wunused-const-variable` are gone from
`src/Game/Core/` and `src/Game/Control/` (x86-64 build with the phase-4 warning set: none left there).

- Unused locals and statics deleted, with the comments that only explained them as DWARF or matching leftovers.
  Dead computations whose results nothing read went too (`CCarCtrl`'s second link-direction sets and lane offsets,
  `CCamera::CamControl`'s boat and arrest-cam distances, the cleared-and-never-read camera statics, `CPools`'s pool
  counts).
- Calls with effects stay as statements: the script readers (`ReadInt*FromScript`, `GetIndexOfGlobalVariable`,
  `GetPointerToScriptVariable`), `strtok` in the shop loader, `sscanf`, `AddEvent`, `StartNewScript`,
  `RpWorldAddCamera`, and the random draws (`CCarAI::TellOccupantsToLeaveCar`, `Process_DW_PlaneCam2`'s sign), which
  move the random sequence on.
- **PC quirk kept, issue #5890:** `CCarAI::TellOccupantsToLeaveCar` adds up a staggered delay for each passenger and
  never passes it to `CTaskComplexLeaveCar`, so they all get out at once. The delay variable is gone; the random draws
  stay, with a comment pointing to the issue.
- `COMMAND_CAN_CHAR_SEE_DEAD_CHAR` ignores its ped type parameter (PC's and Android's alike): now said in a comment,
  no issue opened, as Android has the same and the scripts' intent isn't known.

**Next.** The area's other compiler warnings, then clang-tidy's findings.
