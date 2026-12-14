# 2026-12-14: HUD Aspect and HUD Scale on Display's new HUD page (hud1, #5554 follow-up)

The user, 2026-12-14: "we should also add a setting for the 4:3 aspect ratio for the HUD and a scale option for users
with bigger monitors". Draft for the user to test first.

**Done.**

- **One mechanism: each HUD element's anchor.** ws2's 2D transform (#5573, `CSprite2d::BeginCentred43`) mapped every
  2D vertex's x through `x * scale + offset`; it now maps y too (`ScreenY`, 1 and 0 but for the HUD). Inside the
  transform, `CSprite2d::SetHudAnchor(across, down)` names the screen place an element is laid out from (a corner, an
  edge's middle or the screen's middle), and the element, still laid out as PC's on the stretched 640 x 448 screen, is
  drawn HUD Scale times its size around that anchor, the anchor being the 4:3 box's (HUD Aspect 4:3) or the screen's own
  (Widescreen). Left-anchored elements go to the screen's left edge, right-anchored ones to its right edge, the middle
  is the box's middle either way, and every element keeps its 4:3 shape (the box's x scale). `ClearHudAnchor` goes back
  to the plain box, unscaled. Both flush the font buffer first, since text goes through the transform when it's drawn.
  The layout code (wraps, widths, the help box, the radar) is untouched, so it stays coherent at any scale.
- **The anchors** (`CHud::Draw`, `CHud::DrawAfterFade`, `Render2dStuff`):
  - top left: the help box (and its stat bars), the replay's "REPLAY";
  - top right: the player info (clock, weapon, ammo, health, armour, breath, money), the wanted stars, the mission
    timers and counters, the rampage's timer and kills (`CDarkel`);
  - bottom left: the radar (and the altimeter), the vital stats box, the trip skip;
  - bottom right: the vehicle and area names, the mission title;
  - bottom middle: the subtitles and mission text; top middle: the radio station's name;
  - the middle: the odd-job texts, "Mission passed", "Wasted" / "Busted", the garages' messages;
  - the plain 4:3 box, unscaled: the crosshairs and scopes (on the aim, and inside the scopes' black surround drawn
    outside the transform), the scripts' 2D (`DrawScriptText`: their rectangles, sprites, windows, menus and text,
    minigames' screens among them: the scripts place them against each other), the special effects' 2D, the 3D
    markers. The menus and loading screens use the box without anchors, so neither setting touches them.
- **The subtitles' box** sits between the radar and the right edge; under HUD Scale it keeps those gaps at their scaled
  size, so the text wraps to a box that much narrower (or wider) in its own scale and never runs over the bigger radar.
  At 100% it's PC's box.
- **Pad glyphs** (#5634) stay square: their width is narrowed by the x scale over the y scale.
- **Settings:** sa.ini `[Display] HudAspect` (0 4:3, the default; 1 Widescreen) and `HudScale` (50 to 150, 100 the
  default), written with their defaults when missing, read every frame through `GetHudWidescreen` /
  `GetHudScalePercent` (Frontend_PC.cpp), so a change shows at once. docs/settings.md has them.
- **The menu:** Display's Interface page already has seven rows, as many as the PS2 style's page fits, so Display leads
  to a fifth page, **HUD** (between Interface and Other), with HUD Aspect (4:3 / PC's FED_WIS "Widescreen"), HUD Scale
  (50% to 150% in steps of 10, round both ways, Enter steps right), Restore Defaults (4:3, 100%) and Back, in both
  styles (`PS2SubPages`). PC's Display page's Back moves down a row (290 to 315). Labels: sa_data_files' FED_HPG,
  FED_HAS, FED_HSC in all five languages (Almamu/sa_data_files#16, unmerged, pinned).

**Checked** on the x86-64 Linux port, headless (Xvfb, llvmpipe GL ES, scratch user and XDG folders, a short
`XDG_RUNTIME_DIR`, bwrap without input devices, `GTASA_PORT_SELECT=skip`), with a test hook on top of
`port/linux/tools/scene-hook.patch` (not committed): the Grove Street scene with an M4, two stars, a help box, mission
text and a mission timer; in the scene's car; aiming the M4 with the right mouse button. At 1024x768, 1280x720,
2560x1080 and 3840x1080, before (origin/main) and after, HUD Aspect 4:3 and Widescreen, HUD Scale 70, 100, 130 and
150%, English and Spanish.

- At the defaults (4:3, 100%) the frame is the same as before: 0.05% (1280x720) to 0.3% (2560x1080) of the pixels
  differ beyond 3%, in the sky and the trees (the dither, the clouds), none in the HUD.
- The aim: in every aiming run (2560x1080 4:3 100%, Widescreen 100% and 150%; 1024x768 4:3 70%), the hook logged the 3rd-person aim's ray (`Find3rdPersonCamTargetVector`'s target projected by
  `CSprite::CalcScreenCoors`) against the crosshair as drawn (`ScreenX`/`ScreenY` of its place): the same to 0.1 px in
  every run, e.g. 2560x1080 1323.2, 432.0 with either aspect and any scale (ws2's after value).
- The menus: both styles' Display page and HUD page, the rows stepping and Restore Defaults, sa.ini's keys after each.

## After the user's first test (2026-12-14)

The user's answers on the draft: HUD Mode and Radar Mode move to the HUD page; the crosshairs, scopes and scripts' 2D
stay unscaled; the menus scale too; and (a second request) "add support for color subtitles, background color for them
and make them independent of the hud size so the user can make them bigger if desired".

- **The pages.** HUD: HUD Mode, Radar Mode, Legend (it goes with Radar Mode: the map's legend), HUD Aspect, HUD Scale.
  Interface: Brightness, Subtitles (now a jump to the Subtitles page), Menu Style, Language. Subtitles (new, under
  Interface, drawn as the Display tab's page in the PS2 style): PC's Subtitles switch, Size, Colour, Background,
  Opacity. Each page's Restore Defaults resets its own rows (HUD Mode on, Radar Mode map and blips, Legend off, 4:3,
  100%; subtitles off, 100%, white, no background, 75%).
- **The menus' text at HUD Scale.** While `drawMenu` draws the front end, `CFont::SetScale`/`SetScaleLang` multiply
  every text's scale by HUD Scale (`CFont::ms_fFrontEndScale`): each text grows (or shrinks) at its own place, so the
  layout (rows, tabs, the map, the helper line and its pad glyphs) stays where it is, inside the screen. At 150% a row's
  value that would run into its label, or a centred row wider than the screen, is narrowed to fit (`FitMenuText`); the
  PS2 tabs' mouse boxes take the scaled height (the rows' hover bands and the tabs' widths already follow). The sprites
  (the cursor, sliders, the map's blips) and the loading screens keep their size.
- **The subtitles** (`CHud::DrawSubtitles`; they're the brief messages: speech in cutscenes and in play and the mission
  text alike, one channel in PC's code, so all share the settings):
  - Size 50% to 200%, independent of HUD Scale: `SetHudAnchor` takes the element's own scale, from the bottom's
    middle. The in-play box keeps its gaps to the radar and the right edge at HUD Scale's size and the text, at its own
    size, is centred in it and wraps to it; the cutscenes' box keeps its on-screen width. A subtitle that wraps to
    more lines than fit under its place is moved up until its last line is 8 above the screen's bottom
    (`SubtitleTopFitted`), so at 200% it stays on the screen; PC's, which fit, keep their place.
  - Colour: White (PC's 225, 225, 225), Yellow, Cyan, Green, Orange, Pink; the black drop shadow stays, and a text's
    own colour tokens (~r~, ~b~...) still colour their words.
  - Background: Off (PC's), Black, Grey or Dark Blue, a box as wide as a one-line subtitle (or the wrap's width) and as
    high as its lines, at 25%, 50%, 75% or 100% opacity.
  - sa.ini `[Display] SubtitleSize`, `SubtitleColour`, `SubtitleBackground`, `SubtitleOpacity`, applied at once.
- Labels: sa_data_files#16's FED_STP, FED_SSZ, FED_SCL, FED_SBG, FED_SOP and FED_CL0-8 in all five languages.

**Checked** (the same harness): the menus in both styles, English and Spanish, at HUD Scale 50, 100 and 150% (the
Display, HUD, Interface and Subtitles pages; the rows stepped, Restore Defaults and sa.ini's keys after each); the
subtitles in play and in a cutscene (the hook turns the borders on), English and Spanish, at 1280x720 and 1024x768:
sizes 50/100/200%, every colour, every background at 25/50/75/100%, and HUD Scale 150% with Subtitle Size 200%. At 150%
the PS2 pages' rows (25 apart) are close and its helper line squeezed, none overlapping; at Subtitle Size 200% a long
subtitle can reach the HUD's top right.
