# 2026-12-30: script switch cases past the table, sprite indices outside it (#6147)

**Done.** Two more script tables written without a test, found during #6141 (noted in #6146's journal). The same
family as #6100, #6134, #6137, #6140 and #6146.
- **The switch table.** `CTheScripts::AddToSwitchJumpTable` (script11.cpp) wrote each case at
  `NumberOfEntriesInSwitchTable` with no test against `SwitchJumpTable`'s 75 entries. `SWITCH_START` (7 pairs) and its
  `SWITCH_CONTINUED`s (9 each) are read one after the other in the same frame, and `UseSwitchJumpTable` then searches
  the table by halves for the value, so the table must stay in the cases' order (the compiler writes them sorted). The
  cases past a full table are now dropped: the first 75 stay in order, and a value whose case was dropped goes to the
  switch's default, as a value with no case does. Dropping keeps the search right; nothing is written past the end.
- **A switch with no cases** (`SWITCH_START` with a count of 0) now goes to its default at once. PC took
  `NumberOfEntriesInSwitchTable - 1` as a `UInt8`, 255, and searched entries 0 to 255, reading past the table (and
  could match a stale entry of an earlier switch: `ReinitialiseSwitchStatementData` clears the count, not the entries).
- **The sprite indices.** `LOAD_SPRITE`, `DRAW_SPRITE` and `DRAW_SPRITE_WITH_ROTATION` took the index from the script
  (`ScriptParams[0] - 1`) with no test against `NUM_SCRIPT_SPRITES` (128). Each now asks
  `CTheScripts::IsScriptSpriteIndexValid` (script.cpp), and does nothing for an index outside 0 to 127: no load, no
  rectangle, so no draw and no texture read outside the array. `LOAD_SPRITE` tests it after reading its label, so the
  script goes on at the right place. No other command takes a sprite index (`SET_SPRITES_DRAW_BEFORE_FADE` takes a
  flag; `DRAW_RECT` and `DRAW_WINDOW` store -1, which no sprite window type reads).
- **Sizes stay PC's.** Neither table is saved (`CTheScripts::Save` writes neither; a switch is read and used within
  one command run, and the sprites are textures loaded again by the scripts). The switch table could be raised, but
  no switch of PC's scripts reaches it: the largest in sa_scm_sources has 67 cases (`mobile.sc`), the next 56
  (`Dance.sc`). PC's scripts load far fewer than 128 sprites. Raising either is the limits plan's (#6063) to decide.
- Android has the same unbounded `AddToSwitchJumpTable` and sprite indices (script11.cpp:165, script4.cpp:1024).

**Not done.** Other script tables with the same missing check, found while checking (not fixed here):
- `LOAD_AND_LAUNCH_MISSION_INTERNAL` (script6.cpp) reads `MultiScriptArray[ScriptParams[0]]` with no test against its
  200 entries.
- `SHUFFLE_CARD_DECKS` (script8.cpp) takes the number of decks from the script: more than 6 make
  `CardStackSpacesAvailable` larger than `CardStack`'s and `CardStackAddresses`' 312 entries, which are then read and
  written past their ends.
- `SET_ZONE_GANG_STRENGTH` / `GET_ZONE_GANG_STRENGTH` (script10.cpp) index `aGangStrengths` by the script's gang with
  no test, and `GET_ZONE_GANG_STRENGTH` doesn't test the zone index for -1.
- Many player commands index `CWorld::Players` by `ScriptParams[0]` with no test (script3/4/7/10.cpp).

**Checked.**
- Stress (a scratch hook at the end of `CTheScripts::Process`'s per-frame clear, never committed; its buffers on the
  heap so none sat next to the tables), Linux port i386 headless (Xvfb, bwrap with no input devices, no /run/udev and
  no /run/user, the game folder read-only, scratch HOME/XDG/GTASA_USER_DIR, a short XDG_RUNTIME_DIR, audio off), a new
  game (`GTASA_PORT_PLAY`), from its 300th script frame: scratch scripts run through `ProcessOneCommand`.
  - Switch, 100 cases (values 0 to 99, each its own address, a default), tested with 10, 74, 75, 90, 99 and 150; the
    2048 bytes past the table compared before and after each.
    - main: 97 entries before the last `SWITCH_CONTINUED`, 141 bytes changed from the end to end+199: the 25 extra
      cases over `ScriptParams` (right after the table in the port's .bss, 128 bytes) and the 72 bytes after it
      (`AllScriptsRunning`'s and `ProcessOneCommand`'s "said" counters, `Process`'s `TimeStepFraction`, the scripts'
      timers' carried fraction, then the next statics). 90 and 99 found their cases past the end.
    - here: 75 entries, 56 bytes changed (end to end+71: `ScriptParams`' own 18 parameters, as any command writes); 10
      and 74 go to their cases, 75, 90, 99 and 150 to the default. An empty switch goes to the default.
  - Sprites: `LOAD_TEXTURE_DICTIONARY ld_beat`, then `LOAD_SPRITE 1, 129, 140, 0, -3` ("down"); then every frame for
    300 frames `DRAW_SPRITE 1, 201, 0` and `DRAW_SPRITE_WITH_ROTATION 300`.
    - main: 129 wrote the texture's pointer into `BuildingSwapArray[0].pBuilding` (right after the array); 0 and -3 over
      `NumberOfIntroRectanglesThisFrame` and `IntroRectangles[127]`'s last field (before it); 140 crashed:
      `ScriptSprites[139]` is `BuildingSwapArray[3].OldModelIndex`, -1, so `SetTexture`'s `Delete` called
      `RwTextureDestroy(0xffffffff)`, SIGSEGV at 0x53. Run again without 140: the four rectangles were added, and the
      draw of index -1 took the rectangles' counter (4) as a texture: SIGSEGV at 0x4 in `CVectorArt::SpriteRaster`.
    - here: no byte around `ScriptSprites` changed but `CommandsExecuted` (which every command counts); sprite 0 got
      the texture as on main; one rectangle a frame (sprite 0), drawn, 300 frames and no crash.
  - Evidence: images/6147/6147-switch-sprites-stress.jpg in the wiki.
- `ctest`: 13 of 14, the same as main's (`crash_notice` fails in this sandbox). `save-roundtrip.py codec` and
  `codec --ps2`: 51 blocks of 3 saves, the same as main's.
- `tools/format.py --check` (clang-format 21.1.8) on src/Game/Control.
