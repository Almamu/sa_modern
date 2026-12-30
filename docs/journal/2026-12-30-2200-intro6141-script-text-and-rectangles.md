# 2026-12-30: script text lines and rectangles past the frame's lists (#6141)

**Done.** The per-frame `IntroTextLines` (96) and `IntroRectangles` (128) were written at
`NumberOfIntroTextLinesThisFrame` / `NumberOfIntroRectanglesThisFrame` with no test against their sizes, so a script
that drew more in one frame wrote past them. The same family as #6100, #6134, #6137 and #6140, but these are draw
lists, not handles: what doesn't fit is dropped.
- `CTheScripts::GetIntroTextLineThisFrame` and `GetIntroRectangleThisFrame` (script.cpp) give the entry the next line
  or rectangle is set up in, or nullptr once the frame's list is full. Every write goes through them: `DISPLAY_TEXT`,
  `DISPLAY_TEXT_WITH_NUMBER`, `_WITH_2_NUMBERS`, `_WITH_FLOAT`, the `SET_TEXT_*` settings (scale, colour, justify,
  right justify, centre, wrap, centre size, background, proportional, font, draw before fade, drop shadow, edge),
  `DRAW_SPRITE`, `DRAW_RECT`, `DRAW_SPRITE_WITH_ROTATION`, `DRAW_WINDOW` and `SET_SPRITES_DRAW_BEFORE_FADE`
  (script4/6/8/10/11/12.cpp). The counters only move when an entry was written, so they stop at 96 and 128; the
  commands still read all their parameters, so the script goes on at the right place.
- `CFont`'s script measures (`GetCharacterSizeFromScript`, `GetStringWidth`'s script path, used by `GET_STRING_WIDTH`
  and its kin in script13.cpp) read the line being set up at the counter too: past the end once the list was full.
  They read it through `ScriptTextLineThisFrame` (font.cpp), the frame's last line when the list is full.
- Android bounds `DISPLAY_TEXT` and its forms at `< 96` (script4/6/11/13.cpp) but not the settings or the
  rectangles, and skips the parameters when full.
- The lists aren't saved (`CTheScripts::Save` doesn't write them), and the drawing (`CHud::DrawScriptText`,
  `DrawScriptSpritesAndRectangles`, `ScriptRectanglesCoverScreen`) and the per-frame clear (`CTheScripts::Process`,
  under `USE_TEXT_COMMANDS`) walk the whole lists, never past them. The sizes stay PC's: no script of PC's comes near
  them, and raising them is the limits plan's to decide (#6063) with mods in mind.
- In PC's layout (and the port's .bss) each counter follows its list, so the first entry past the end is the counter.
  The 97th line's `SET_TEXT_SCALE` writes 0.35f over `NumberOfIntroTextLinesThisFrame` and `UseTextCommands`: the
  counter becomes 0x3333 and the following lines go about 870 KB further on. The 129th rectangle's window type (3)
  resets its counter to 3, its other fields overwrite `ScriptSprites`' first texture pointers.

**Not done.** Other script tables written without a test, found while checking (not fixed here):
`CTheScripts::AddToSwitchJumpTable` (script11.cpp) writes `SwitchJumpTable` at `NumberOfEntriesInSwitchTable` with no
test against `NUM_SWITCH_JUMP_TABLE_ENTRIES`; `LOAD_SPRITE` and the sprite commands take the sprite's index from the
script (`ScriptParams[0] - 1`) with no test against `NUM_SCRIPT_SPRITES`.

**Checked.**
- Stress (scratch hook on the scene hook, never committed), Linux port i386 headless (Xvfb, bwrap with no input devices
  and no /run/user, the game folder read-only, scratch HOME/XDG/GTASA_USER_DIR, audio off), grove-hud: every frame a
  scratch script run through `ProcessOneCommand` (`USE_TEXT_COMMANDS`, 170 `DRAW_RECT`, 150 lines of `SET_TEXT_SCALE`,
  `SET_TEXT_COLOUR`, `DISPLAY_TEXT_WITH_NUMBER`), the bytes past the lists compared with the ones before its first frame.
  - main: the lines' counter ended at 13161, `UseTextCommands` 2 became 0xb3, 1458 of 4080 bytes changed 884 KB past
    the lines (inside `gaInstanceMatrices`); the rectangles' counter ended at 45, the rectangles past 128 replaced the
    frame's 4th to 45th, and `ScriptSprites[0-4]` were overwritten.
  - here: the counters ended at 96 and 128, nothing past either list changed but the counters; lines 0 to 95 and the
    first 128 rectangles were drawn.
- Pixels against main: grove-hud with no script text, and the stress within the lists (90 lines, 120 rectangles):
  24 and 13 pixels of 480000 differ, all around CJ (his idle animation, `rand()`); the HUD, text and rectangles match.
- `ctest`: 13 of 14, `crash_notice` failing in this sandbox as on main (its xdg-open stand-in finds no `mv`).
  `save-roundtrip.py codec` and `codec --ps2`: 51 blocks of 3 saves, the same as main's.
- `tools/format.py --check` (clang-format 21.1.8) on src/Game/Control and src/Game/Renderer.
