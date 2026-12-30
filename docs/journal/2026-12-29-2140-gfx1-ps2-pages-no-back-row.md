# 2026-12-29: the PS2 menu style's Display pages have no Back row (gfx1, #6026)

**Done.** In the PlayStation 2 menu style, `PS2Respace` (Frontend_PS2.cpp) now leaves the Back row out of Display's
pages: Screen, Graphics, View Distance, Interface, HUD, Subtitles and Other. The PS2's own pages have none either (the
user's choice, 2026-12-29, after checking the PS2's menu). Going back works as before:
- Escape or the pad's Triangle (Y), through PC's input;
- the right mouse button, which is new: in this style the left button had only the Back row to click.

The page's helper ("ESC BACK", with the pad's glyph) stays. PC's list style keeps its Back rows.

**Why.** Graphics has nine rows, and placing them 25 apart from 130 put Back at 370, drawn over the tabs' first row at
383. #6026's ten-row Graphics page needs the room as well. A first version closed the rows up instead; the user
preferred no Back row.

**Checked.** Nothing selects a page's Back row by its index: the pages' children go back to the rows they came from,
and the Restore Defaults questions keep PC's places. Linux x86-64 port, Vulkan, 1920x1080, headless, with a scratch
hook that opens each page (never committed). Before and after shots of Graphics and HUD are in the pull request, and
Escape, the right button and the pad's Triangle each go back from a page.
