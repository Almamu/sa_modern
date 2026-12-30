# 2026-12-30: script checkpoints past a full table (#6135)

**Done.** `CTheScripts::AddScriptCheckpoint` had the full-table write that `AddScriptSearchLight` (#6100) and
`AddScriptEffectSystem` (#6134) had: #4427 put the bound ahead of the read, but nothing tested what the loop found, so
with every slot in use the new checkpoint went into the entry past the table's end, and its marker was placed.
- A full table now gives -1, the scripts' "none", before anything is made: no unique id is taken and no marker is
  placed, so nothing is left that no script could delete. `CREATE_CHECKPOINT` stores the -1 and, in a mission, adds it
  to the cleanup list, which leaves it alone; `DELETE_CHECKPOINT`, `SET_CHECKPOINT_COORDS`, `SET_CHECKPOINT_HEADING`
  and the mission cleanup all go through `GetActualScriptThingIndex`, which gives -1 for it.
- `NUM_SCRIPT_CHECKPOINTS` goes from 20 to 32, `CCheckpoints`' own size (`MAX_NUM_CHECKPOINTS`). Only the scripts place
  checkpoints, so each script checkpoint keeps a marker of its own. More would not help: `CCheckpoints::PlaceMarker`
  takes a farther checkpoint's marker when it has none free, so a script slot could end up pointing at another
  checkpoint's marker, and deleting it would delete that one. A `static_assert` keeps the table within it. The table
  isn't saved (`CTheScripts::Save` doesn't write it), so the save format doesn't change; ids keep the slot in their low
  16 bits, so 32 fits.

**Not done.** `CTheScripts::AddScriptSphere` (script4.cpp) has the same missing found test: a 17th sphere is written
past `ScriptSphereArray`. Outside this issue, so only noted here.

**Checked.**
- Stress (scratch hook in the scene hook, never committed), on grove-noon, Linux port i386 headless (Xvfb, bwrap with no
  input devices and no /run/user, scratch HOME/XDG/GTASA_USER_DIR, audio off): 48 type-0 tubes added through
  `AddScriptCheckpoint`, then each deleted by its id as `DELETE_CHECKPOINT` does.
  - main: slots 0 to 19, then ids 20 to 47 all in slot 20, past the end. In the port's .bss that entry overlies
    `NumberOfScriptCheckpoints` and the first entry of `ScriptSequenceTaskArray`: the counter was reset to 2 by each
    one, sequence task 0 was marked in use (its `bUsed` byte became 0x1c) with a reference index of 0. Deleting by id
    reached 21 of 48, the counter wrapped to 65279, and 12 tubes stayed in the scene for good (12 of `CCheckpoints`' 32
    still in use).
  - here: 32 in slots 0 to 31, 16 refused (id -1). The bytes past the table were unchanged. All 32 were deleted by
    their ids, the counter went back to 0 and no checkpoint was left in use.
- `ctest`: the same as main (13 of 14; `crash_notice` fails on both in this sandbox). `save-roundtrip.py codec` and
  `codec --ps2`: 51 blocks of 3 saves, the same as main's.
- `tools/format.py --check` (clang-format 21.1.8) on src/Game/Control.
