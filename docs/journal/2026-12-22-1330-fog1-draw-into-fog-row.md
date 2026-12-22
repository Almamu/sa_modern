# 2026-12-22: Display > Graphics' Draw Into Fog row, and plain help for it and Draw Distance (#5783)

**Done**
- The user asked: "expose the fog draw distance setting and make it a bit more obvious what exactly both do".
- New row: Display > Graphics' **Draw Into Fog** (On/Off), under Draw Distance. It sets sa.ini's `[Display]
  DrawDistanceToFog`, which was sa.ini-only since #5729.
  - `CRenderer::GetDrawToFog` / `SetDrawToFog` (Renderer.cpp, public now).
  - The row writes sa.ini at once (`UserSettingsSetNamed`) and takes effect at the next frame, with no restart.
    `SetupDrawDistances` reads it every frame for the fog draw distance, the scan's reach and the IPL load margin.
  - Graphics' Restore Defaults turns it back on.
  - The row is in the shared screen table, so both menu styles (PC's and the PS2's) have it.
- Label: FED_DTF ("DRAW INTO FOG"), a new key in sa_data_files, in all five languages (sa_data_files#19). The
  `datafiles/sources` pin is on that branch's commit until it merges.
- Help: the menu has no per-row help text, so the explanation is in sa.ini's comments (`UserSettingsKeys`) and
  docs/settings.md:
  - Draw Distance scales each thing's own range, so it sets how far detailed models reach.
  - Draw Into Fog also draws the map out into the fog, so things appear hidden in it. It costs frame time.
  - With Draw Into Fog on, the slider still matters. Each thing is drawn to whichever is further: its own range ×
    Draw Distance, or the point where the fog hides it. The slider decides how far detailed models (in place of
    their LODs) and things whose own range reaches past the fog point are drawn. With the row on, nothing is drawn
    less far than with it off.

**Learned**
- Draw Into Fog's cost, measured by fog1 (#5782's harness): an LS flight, 4 min at 60 m/s, 2560x1440, MSAA 4x + FXAA,
  Draw Distance 4, Vulkan on an RX 5700 XT, uncapped. Off: 135.7 fps, 207 entities drawn. On: 104.2 fps, 404 entities.

**Next:** the user tests the draft. sa_data_files#19 merges first, then the pin moves to its merge commit.
