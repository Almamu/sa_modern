# 2026-12-28: F12's help box wraps the screenshot's name inside the box (#5995)

Reported by iamkovshevoy, with the cause and the fix.

**Done**
- `src/Game/Core/Screenshot.cpp`, `ScreenshotShowSaved`: the copy of the file name the help box shows has its `_` turned into spaces before `AsciiToGxtChar`. The file keeps its name (`gta-sa_YYYY-MM-DD_HH-MM-SS.png`, `_2`... for more than one in a second).

**Learned**
- The game's font has no `_`: it draws as a gap, so the name looked like `gta-sa 2026-12-28 02-10-38.png`, but `CFont::ProcessCurrentString` only breaks a line at a real space (`GetNextSpace` stops at ' ', '\0' or '~'). The whole name was one word, wider than the help box's wrap, so it ran past the box's right edge.
- Spaces look the same as the font's missing `_` and give the line breaks: after `gta-sa`, after the date, or after `Captura guardada:` in Spanish.
- Checked headless (x86-64 Linux port, Vulkan, 1280x720, the scene hook's test pad, a copy of a save loaded, scratch HOME, XDG folders and GTASA_USER_DIR, no input devices), before and after: English with a plain name, and Spanish with a second shot in the same second (`..._2.png`, the longest name). Before, the name ran about 80 (Spanish) to 160 (English) pixels past the box; after, it's inside it on two or three lines.

**Decided**
- Not a general change to CFont (breaking a word longer than the line) or clipping the box. PC's own texts are written to wrap at their spaces, so a change to CFont's wrapping would touch every text for this one case, and a clipped box would hide part of the name. The name is the only text the game builds with `_` in it.
