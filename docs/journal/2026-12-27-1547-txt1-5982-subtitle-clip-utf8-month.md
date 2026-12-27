# 2026-12-27: #5982, subtitles cut off below 100% Subtitle Size, and a UTF-8 text's month blank in the save list

Reported by iamkovshevoy, with the causes, the numbers and both fixes worked out; checked and taken as they proposed.

**Done** (txt1):

- `CFont::PrintChar` clips the pen where it lands on the screen, through `CSprite2d::ScreenX` / `ScreenY` (the 4:3
  box and HUD Scale's and Subtitle Size's anchors), the transform the glyph's quad is drawn through. PC tested the pen
  as it was, which outside the transform is the same thing.
- `GxtCharToAsciiForSaveLoad` keeps bytes from 128 up (UTF-8's); only DEL (127) and `/`, `*`, `?` still become a space.
  Its loop also wrote its terminator one past its buffer with a string of 256 bytes or more: bounded. The date row is
  built with `snprintf` (a translated month may be longer than the row's 70 bytes).

**Cause 1:** `CHud::DrawSubtitles` (outside a cutscene) divides the subtitles' box width and its centre's offset from
the screen's middle by Subtitle Size, and `CHud::Draw` draws them through an anchor at Subtitle Size from the bottom's
middle. Below 100% the end of a long line is past `RsGlobal.screenWidth` before the transform, though on the screen
it's well inside it, so `PrintChar` dropped its last characters (the drop shadow, 2 to the right, first). At 2560x1440,
HUD Aspect Widescreen, HUD Scale 100%, Subtitle Size 80%, Hernandez's "Don't try and leave town, that would be a big
mistake." lost its "e." (the reporter counted 1660 of 8735 lines cut at 80%, 2879 at 50%). The cutscene branch is
centred on the screen's middle, so it only cuts a line wider than the screen at 100%.

**Cause 2:** `C_PcSave::CheckSlot` takes the month's name (`MONTH1`-`MONTH12`) through `GxtCharToAsciiForSaveLoad`,
which put a space for every byte from 127 up: PC's font codes for accents, now (#5865) every byte of a UTF-8
character. The date only goes into `CSaveSlotInfo::Date`, the save list's row (`GetSavedGameDateAndTime`); nothing of
it is written to a save, which stores the save time as its `SYSTEMTIME` and the mission name as a GXT key (#5884).

**Callers checked:** every glyph, the pad glyphs and the PS2 symbols go through `PrintChar`'s one test. The text is
queued and drawn later (`RenderFontBuffer`), but `SetHudAnchor` and `ClearHudAnchor` flush the buffer before they
change the transform, so the clip and the quad always use the same one. Outside the transform (pick-up text, credits,
a 4:3 or narrower screen) nothing changes. Inside it, the test is the screen's own edges now: in the plain 4:3 box a
glyph whose pen is past the stretched screen's edge is drawn at the side (the menus black their sides out after their
text, `drawMenu`), and under an anchor that scales up a glyph whose pen lands off the screen is skipped (it drew
nothing visible, but for one starting just left of the screen, which PC skips too at the screen's edge).

**Checked:** x86-64 Linux port, Vulkan, headless at 2560x1440, HUD Aspect Widescreen, HUD Scale 100%, with a scratch
hook (never committed) that shows the line as the subtitle every frame, main and the fix, with the English text and
the reporter's Russian one (their UTF-8 `american.gxt` and blackletter):

- outside a cutscene, at 50%, 70% and 80% the line was cut before (English "big m", "big mista", "big mistak";
  Russian "большой", "большой оши", "большой ошиб") and is whole after; at 90% and 100% it wraps to two lines, the
  same before and after;
- the cutscene branch at 50% (Russian) is the same before and after; the HUD's top right is the same; the menus (PC's
  style, the Game page) are the same pixel for pixel;
- the save list (PC's menu style, Load Game) with the Russian text's `MONTH1`-`MONTH12` set to Янв...Дек and three
  copies of `tests/saves/grove.b` dated 24 December, 3 September and 14 February (re-checksummed): before, "24  2026
  13:22:56"; after, "24 ДЕК 2026 13:22:56", "03 СЕН", "14 ФЕВ" (the menu's face upper-cases them). The page differs
  from main's only there. The PS2 style's Load row didn't open from the test pad's keys in these runs, so it wasn't
  captured; it shows the same `CSaveSlotInfo::Date`.

**Next:** nothing.
