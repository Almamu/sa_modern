# 2026-12-30: script effect systems past a full table (#6110)

**Done.** `CTheScripts::AddScriptEffectSystem` had the same full-table write that `AddScriptSearchLight` had before
#6100 (noted in lim1's journal, 2026-12-30-0610). #4427 had moved the bound ahead of the read, but nothing tested what
the loop found, so with every slot in use the new effect system went into the entry past the table's end.
- A full table now gives -1, the scripts' "none", as #6100 did for searchlights. The effect system commands
  (`PLAY_`, `STOP_`, `PLAY_AND_KILL_`, `KILL_FX_SYSTEM`, `KILL_FX_SYSTEM_NOW`, `ATTACH_FX_SYSTEM_TO_CHAR_BONE`) and the
  mission cleanup already leave -1 alone (`GetActualScriptThingIndex`).
- The refused effect system is killed there. Without a slot, nothing could ever kill it, so it would play until the
  game was closed. Every caller has already created it with `CreateFxSystem` and only stores the id after the call.
- `NUM_SCRIPT_EFFECT_SYSTEMS` goes from 32 to 64. The table isn't saved, so the save format doesn't change. Ids
  keep the slot in their low 16 bits (`SCRIPT_THING_INDEX_MASK`), so 64 fits.
- The searchlight and checkpoint comments said "as in AddScriptEffectSystem, no found test". They're reworded now that
  it has one.

**Not done.** `AddScriptCheckpoint` has the same missing found test (a full `ScriptCheckpointArray` is written past
its end). It's outside this issue, so it's only noted here.

**Checked.**
- Stress (scratch hook in the scene hook, never committed), on grove-noon, Linux port i386 headless (Xvfb, sandbox,
  audio off): 80 `riot_smoke` effect systems added through `AddScriptEffectSystem`, then each killed by its id, as a
  script's `KILL_FX_SYSTEM` does.
  - main: ids 32 to 79 all went into slot 32, past the end. That entry overlies `ScriptSearchLightArray[0]`, which
    became `01 00 31 00` plus a pointer (a searchlight marked in use). Killing by id reached 33 of 80. 47 smoke
    columns stayed in the scene, which no script or mission cleanup could kill.
  - here: 64 effect systems in slots 0 to 63, and 16 refused (id -1, killed). The bytes past the table were unchanged.
    Killing by id reached all 64, and no smoke was left.
- `ctest`: the same as main (13 of 14; `crash_notice` fails on both in this sandbox, where its `xdg-open` stub
  finds no `mv`). `save-roundtrip.py codec` and `codec --ps2`: 51 blocks of 3 saves, the same as main's.
