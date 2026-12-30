# 2026-12-30: explosions, searchlights and procedural objects past PC's sizes (lim1, #6063 part 3)

**Done.** The third part of #6063.
- **Explosions** (`MAX_EXPLOSIONS`) 16 -> 64. `AddExplosion` already refused when the table was full (#4427's bound
  first), so a full table makes no explosion, as before. The `UInt8` index APIs reach 64.
- **Script searchlights** (`NUM_SCRIPT_SEARCHLIGHTS`) 8 -> 64. `AddScriptSearchLight` wrote the new searchlight past a
  full table: #4427 moved the bound ahead of the read, but nothing tested what the loop found. It now returns -1, the
  scripts' "none". Every searchlight command and the mission cleanup already leave -1 alone
  (`GetActualScriptThingIndex`). Each searchlight's cone is the corona `534 + slot`, so the ids now run to 597. No other
  fixed corona id is in that range: the sun's are 1 and 2, the plane trails' 101 to 103, and the rest are addresses.
  Searchlights aren't saved.
- **Procedural objects** (`MAX_PROC_ENTITY_ITEMS`) 512 -> 8192, and the aligned ones' matrices
  (`MAX_PROC_ALIGNED_OBJECTS`) 200 -> 2048. A full pool places no more rocks, bushes or litter, as before. Each one is a
  building (from a pool of 32000) or, for a dynamic model, a temporary object, which has its own limit.
- **procobj.dat's table** (`MAX_PROC_SURFACE_INFOS`) 128 -> 256, with the bound `LoadDataFile` lacked: PC's file has 106
  entries, and more were written past the table. Past 256, the rest are left out with a log line.

**Not done.** `AddScriptEffectSystem` has the same full-table write as the searchlights had. It isn't one of #6063's
lists, so it's only noted here.

**Checked.**
- Headless pixel compare against main (x86 port, Xvfb, llvmpipe, scene hook) on grove-noon, skyline, car-close,
  shadow-noon and flamingo-envmap: |A-B| 0.0 to 0.9, within main's own run-to-run noise (tree sway, CJ's idle).
- Stress (scratch hook, never committed), on grove-noon:
  - 20 script searchlights: main crashed adding the ninth (SIGSEGV in `CEntity::CleanUpOldReference`); here all 20
    were made (ids 131072 to 131091).
  - 40 small explosions without damage every 60 frames round the player: 40 at once here (of 64), where main's table
    holds 16.
