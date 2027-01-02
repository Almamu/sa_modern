# The settings: `sa.ini`

Every setting the game keeps is in one text file, `sa.ini`, in the user folder (#5664, the maintainer's decision of
2026-12-13). The same file and keys on every platform:

| platform | the user folder |
|---|---|
| Windows | `%GTASA_USER_DIR%` (#6241, for test runs), else `Documents\GTA San Andreas User Files` (or where README's "Windows: the user files" says: the game's `data`, the shell's Documents or `%LOCALAPPDATA%`) |
| Linux | `$GTASA_USER_DIR`, else `$XDG_DATA_HOME/gtasa-pc`, else `~/.local/share/gtasa-pc` |
| macOS | `$GTASA_USER_DIR`, else `~/Library/Application Support/gtasa-pc` |

On Windows, when the chosen user folder has no `sa.ini`, the first one found in the other folders the game looks in is
copied there at start, else the first `gta_sa.set`, which the import below then reads (#6217); the originals stay where
they are. The saves stay where they were, in the same folder, and F12's screenshots go in its `Screenshots` folder (#5829,
README's "Screenshots: F12"; there's no setting for them).

## What it replaced

PC kept the menu's settings and the controls in `gta_sa.set`, a binary file (`CMenuManager::SaveSettings` and
`LoadSettings`, `CControllerConfigManager::SaveSettings` and `LoadSettings`), and the builds added their own settings in
the registry (`HKCU\Software\Rockstar North Ltd\GTA:San Andreas`, osw.cpp's `ReadRegistryValue` and
`WriteRegistryString`) or, on Linux and macOS, in `settings.ini` (`[GTA:San Andreas]`).

**The import.** A start that finds no `sa.ini` makes one from those: `gta_sa.set` (if it's there, read with PC's own
checks: a damaged one gives the defaults, as PC's did) and every value of the registry key or of `settings.ini`. After
that only `sa.ini` is read and written: `gta_sa.set`, `settings.ini` and the registry values are left as they were, and
the game no longer writes them. Deleting `sa.ini` imports them again at the next start; deleting all of them starts
from the defaults. The file is written once the game first saves a setting (every start does, early), so `gta_sa
--diagnose` alone doesn't make it.

**What isn't kept any more**: `gta_sa.set`'s version and three check bytes (a text file has no need of them), and the
number of the RenderWare subsystem it was saved on, which PC read and never used. The resolution was a number in the
display's mode list; `sa.ini` keeps its size, which every display and renderer understands (a `gta_sa.set` imported
alone keeps its number as `[Port] ImportedVideoMode` until the first start finds its size).

## Editing it

- Edit it while the game isn't running: the game reads it once, at the start, and writes it whole when a setting
  changes (to `sa.ini.new`, then renamed over `sa.ini`, so a crash or a full disk while writing leaves the old file).
- `key=value`, one a line, under `[Section]` headers; `;` or `#` starts a comment line. Sections and keys are found
  whatever their case. Booleans are `0` or `1`.
- A value the game can't read (not a number, outside the range below, an unknown key name in a binding) is replaced by
  its default, and the game says so on its output (stderr; on Windows the log `GTASA_PORT_LOG` names), for example
  `sa.ini: [Audio] SfxVolume=999 isn't a number from 0 to 64; the default is used`.
- Comments, blank lines, lines that aren't settings and keys the game doesn't know are kept where they are when the
  game writes the file again. A key the game adds goes in its section, in this page's order, with a comment line above
  it.
- A file that isn't text at all (it has a NUL byte) is renamed `sa.ini.bad`, and the game starts from the defaults.

## The keys

### `[Display]`

The menu's places (#5683; #6026's, the user's layout of 2026-12-29): Options > Display Setup (the PlayStation 2
style's Display tab) leads to seven pages:
- **Screen**: Renderer, Monitor, Resolution, Display Mode, Render Scale, Vertical Sync, Frame Limiter, Frame Pacing,
  Start-up Window. macOS has neither Renderer nor Start-up Window.
- **Graphics**, the picture's quality: Shadow Quality, Particle Quality, Vegetation, Reflections, Cloud Quality, Texture
  Filtering, Mip Mapping, Anti Aliasing, Smooth Gradients.
- **View Distance**: Draw Distance, Draw Into Fog, Grass Distance, Car Spawn Distance, Pedestrian Spawn Distance,
  Streaming Memory.
- **Visual Style**, the look's choices: PS2 Visuals, Vector Map and Icons.
- **Interface**: Brightness, Subtitles, Menu Style, Language.
- **HUD**: HUD Mode, Radar Mode, Legend, HUD Aspect, HUD Scale.
- **Other**: Discord Presence, Skip Intro, Traffic Variety, Keep Traffic When Turning, Store Gallery Photos, Performance
  Overlay.

Interface's Subtitles leads to the **Subtitles** page (Subtitles, Size, Colour, Background, Opacity). Interface, HUD,
Subtitles and Other have their own Restore Defaults; Screen, Graphics, View Distance and Visual Style have none (#5817,
the user's request). In the PlayStation 2 style the pages have no Back row (#6026, as the PS2's): Escape, the pad's
Triangle (Y) or the right mouse button goes back.

**Graphics Preset** (#6026; the user's table, 2026-12-29), Graphics' first row: it sets every row of Graphics and View
Distance at once, and nothing else (not Screen's, not Visual Style's PS2 Visuals or Vector Map and Icons). Left and
right choose a preset, and Enter or a click applies it, as Anti Aliasing's row does. It has no key of its own: the row
shows the preset the settings are, or **Custom** when they're none of them. **Medium (Original)** is PC 1.0 at Visual FX
Very High with PC's other defaults, but for one deliberate exception: Smooth Gradients is on (the user's choice). A new
sa.ini starts at it. PC's lower FX levels are Low and Very Low; High,
Ultra and Max go past what PC had.

| row | Very Low | Low | **Medium (Original)** | High | Ultra | Max |
|---|---|---|---|---|---|---|
| Shadow Quality | Disabled | Low | Medium | Medium | High¹ | Very High¹ |
| Particle Quality | Very Low | Low | Medium | High | High | High |
| Vegetation | Off | Low | Medium | Medium | Medium | Medium |
| Reflections | Very Low | Low | Medium | High | High | High |
| Cloud Quality | Very Low | Low | Medium | Medium | Medium | Medium |
| Texture Filtering | Off | Off | the card's most | the card's most | the card's most | the card's most |
| Mip Mapping | On | On | On | On | On | On |
| Anti Aliasing | Off | Off | Off | MSAA 4X | MSAA 4X + FXAA | MSAA 8X |
| Smooth Gradients | Off | Off | **On**³ | On | On | On |
| Draw Distance | 0.925 | 1.0 | 1.2 | 1.8 | 2.8 | 4.0 |
| Draw Into Fog | Off | Off | Off | On | On | On |
| Grass Distance | Off | Off | Off | 100% | 200% | 300% |
| Car / Pedestrian Spawn Distance | 100% | 100% | 100% | 100% | 150% | 300% |

¹ The shadow map (#6025); a renderer that can't draw it (PC's Direct3D 9) draws Medium's. ³ Medium's one exception to PC's look (the user's
choice, 2026-12-30): PC drew an 8-bit frame, with colour bands in the sky and in gradients.

**What needs a restart** (#6026). Every row of Display's pages is used at once, except two that the game reads only at
the start: Screen's **Renderer** (RenderWare's driver is picked before the menu) and **Monitor** (the display is opened
with the device). On leaving the Screen page with either of them different from the one in use, the menu asks "These
changes take effect after a restart. Restart now?" (restart1; `FED_RSQ`, or in a game `FED_RSW`, which adds "All
progress since the last save game will be lost."), No first, in Quit Game's form, in both menu styles (in the PS2
style's Display tab, as Restore Defaults' question). **Yes** saves `sa.ini` and ends the game as Quit Game does (the
game, the audio, the device and its window, gtasamf), then starts it again with the same executable, command line and
starting folder, which takes the saved choices without the start-up window: on Windows a new process
(`CreateProcess` of the exe with `GetCommandLine`), which waits for the old one to end before its single-instance
check, as the start-up window's renderer restart does; on Linux and macOS the same process, `exec`'d again
(`/proc/self/exe`, or the `.app`'s executable). **No** (or Back) goes on to Display, and the menu says "A restart is
required for all the changes to take effect" (`FED_RST`): in PC's helper text's place, or above the PS2 style's tabs;
the same choices don't ask again, only say that, until one changes. The question is asked from the pause menu too,
where a game is lost as Quit Game loses it: gtasamf's Mods window says itself what of a mod applies at the next start
(its data files), and doesn't ask. Skip Intro and Start-up Window are about the start itself, so they say nothing. The rows without a menu
place below (the streaming's, the fog's, `LogFile`...) are read at the start too, unless their line says otherwise.

| key | meaning | values | default | was |
|---|---|---|---|---|
| `Renderer` | Screen's Renderer (#6026; needs a restart): the renderer, the device selection's choice (Windows: Direct3D 9, Direct3D 11, Direct3D 12, OpenGL, Vulkan, the Direct3D 11 and 12 rows only in a build that has them, #6018, #6019) | `d3d9`, `d3d11`, `d3d12`, `opengl`, `vulkan` (Windows); `gles2`, `vulkan` (Linux); `metal` (macOS) | the first the build has | registry/settings.ini `Renderer` |
| `WindowMode` | Screen's Display Mode (#5808): how the Resolution is shown, changed at once (also by Alt+Enter, between `windowed` and the full screen it came from). `fullscreen`: PC's (Windows changes the display's mode to the Resolution; Linux and macOS cover the desktop with it scaled, as they always did). `borderless`: a window without borders over the whole monitor at the desktop's own mode, never a mode change; the game is drawn at the Resolution and scaled to the monitor with its aspect kept (the default Resolution, the desktop's, is 1:1). On Linux and macOS the same as `fullscreen`. `windowed`: a window with its borders that can be sized and maximised, first with the Resolution's size as its client area (no larger than the monitor's work area) in the middle of the monitor, or where it was last (`[Port] WindowRect`); the game is drawn at the window's own size in pixels | `fullscreen`, `borderless`, `windowed` | `fullscreen` | new |
| `Display` | Screen's Monitor (#5683; needs a restart): the display (adapter) the game opens on, from the next start | `0` the first, `1` the second... | `0` | registry `Adapter` (Windows), settings.ini `Display` |
| `Resolution` | Screen's Resolution: the screen's mode | `<width>x<height>x<depth>`, one the display has, e.g. `1920x1080x32` | the desktop's size | gta_sa.set's mode number; settings.ini `VideoMode` |
| `SkipDeviceWindow` | Screen's Start-up Window (Show or Skip), and the device selection window's "Don't ask again" box (Windows and Linux; macOS has no window): the start takes the saved `Display`, `Resolution` and `Renderer` without the window. It comes back, with the box still checked, after a crash (the renderer didn't finish starting, or a new crash report), when what was saved isn't there (the display, the mode, the renderer, or the renderer didn't start), and when Shift or a pad's Back (Select) is held as the game starts (Shift: Windows, and Linux on X11/XWayland; on SDL's Wayland driver only the pad) | `0` show the window, `1` skip it | `0` | new |
| `FrameLimit` | Screen's Frame Limiter; the menus (the main menu and the pause menu) are held at 120 fps at most whatever it says, or at it where it's lower (#6000) | `25`, `30`, `60`, `90`, `120`, `140`, `300`, `0` (none) | `30` | gta_sa.set's on/off (on is 30) and the registry's `FrameLimit` |
| `VerticalSync` | Screen's Vertical Sync | `1` waits for the refresh (no tearing), `0` doesn't | `1` | registry/settings.ini `AllowTearing` (its opposite: `1` was off) |
| `FramePacing` | Screen's Frame Pacing (#5683): a frame starts once the last one is shown (Vulkan's present wait; Direct3D 11's and 12's frame-latency object, docs/direct3d.md) | `0`, `1` | `0` | `FramePacing` |
| `Brightness` | Interface's Brightness | `0` to `384` | `256` | gta_sa.set |
| `DrawDistance` | View Distance's Draw Distance (#5824: Graphics' row before): how far each thing of the map is drawn, as a scale on its own range from the game's data (a lamp post's, a house's, a detailed building's before its low-detail stand-in, its LOD, takes over), and so how far detailed models reach. #5729: PC's slider stopped at 1.8; past it the slider goes on in steps of 0.05 (#6026; 0.2 before), on a slider 1.52 times PC's length, and the near sector scan reaches 300 m × the value / 1.8. #6067: past 1.8 the yellow cones over the doors you can enter (the burglary houses' too) show out to 40 m × the value / 1.8 as well (89 m at 4.0; PC's 40 m), growing in over the last 15 m instead of popping in. With `DrawDistanceToFog` on it still counts: each thing is drawn to whichever is further, its own range × this or the point where the fog hides it, so it decides how far the detailed models (in place of their LODs) and the things whose own range reaches past the fog point are drawn; nothing is drawn less far with the fog row on | `0.925` to `4.0` | `1.2` | gta_sa.set |
| `CarSpawnDistance` | View Distance's Car Spawn Distance (#5824): how far out the traffic and the parked cars appear and go, as a scale on PC's distances (cars made 160 m away on screen and 38 m off it, removed past 170 m, or 45 m off screen; drawn to 212 m; parked cars within 160 m), all of which it scales together (1 to 3), with the road walk that finds the places and the paths loaded round the player; the number of cars goes up with its square (PC's 12, or 20 on a big road, and the zone's count; 45 random cars at most), to 70 times the vehicle pool over PC's 110 (#6062: 162 with `PoolVehicles`' 255; with PC's pool the roads held as many cars per metre as on PC up to about 1.9, and were sparser further out). It goes only as far as the time cycle's far clip lets the cars be seen (in fog it stays PC's), and a car on its physics past PC's range where the map's collision isn't loaded is removed. Costs frame time: the cars' AI, physics and drawing (pull request #5824 has the measurements). Not the Draw Distance setting, which PC's cars never followed | `1.0` to `3.0` (the row steps by 0.25 and shows percent) | `1.00` | new |
| `PedSpawnDistance` | View Distance's Pedestrian Spawn Distance (#5824): how far out the people in the streets appear and go, as a scale on PC's distances (made 42.5-50.5 m away on screen and 15-25 m off it, removed past 54.5-65 m, or 25 m off screen; all up to 1.5 times further while the player drives fast; drawn to 85 m times Draw Distance), all of which it scales together (1 to 3); the number of peds goes up with its square (PC's 25 and the zone's count, which count the cars' drivers and passengers too: those are kept apart, so more cars don't leave fewer people on foot), to 110 times the ped pool over PC's 140 (#6062: 200 with `PoolPeds`' 255). As `CarSpawnDistance`, within the far clip | `1.0` to `3.0` (the row steps by 0.25 and shows percent) | `1.00` | new |
| `DrawDistanceToFog` | View Distance's Draw Into Fog (#5783; sa.ini only before; on Graphics until #5824). On, the map (trees, rocks, props, buildings, LODs) is also drawn out into the fog, each thing as far as it still shows through it, so things appear hidden in the haze instead of popping in in clear air. It costs frame time, as more is drawn: a flight over Los Santos at 2560x1440, Draw Distance 4, Vulkan on an RX 5700 XT averaged 136 fps off and 104 on and it loads the map's sections further out. Off is PC's: each thing to its own range × `DrawDistance`. The change shows at the next frame, no restart. #5729: drawn out to where it's 4 pixels on screen through the fog (16 for a detailed model in place of its LOD), at most to the far clip, where the time cycle's fog is whole; the map's streamed IPLs load as much further out; the fog and the far clip stay PC's | `1` on, `0` PC's: each model's own range × `DrawDistance` | `0` (#6026: the Medium preset's; `1` before) | new |
| `DrawBeyondFarClip` | (no row) #5781: what crosses the far clip (big buildings and LODs, which are drawn while their centre is within the far clip plus their size) is drawn whole, in the fog's colour past it, instead of cut off there with a straight edge that shows the sky. While the scene is drawn, the camera reaches just past the farthest thing drawn (at most 700 m past the far clip), and the fog stays whole at PC's far clip on every renderer: it's never longer than PC's. Nothing more is drawn; the effects and the 2D keep PC's far plane and fog | `1` on, `0` PC's: cut at the far clip | `1` | new |
| `FogFadeInMs` | (no row) #5782: the map's things (buildings, trees, rocks, props, LODs) fade in over this many milliseconds of the game clock the first time they're drawn after being out of their range or with their model not loaded, through PC's own fade (the one a newly loaded model has), so they don't pop in when you move fast. What was in range already doesn't fade in when the camera turns to it, comes out from behind something or cuts (a jump of more than 25 m); a detailed model fading in keeps its LOD drawn behind it until it's whole. Peds and vehicles don't | `0` to `5000`; `0` PC's: no fade in time (a newly loaded model's own 0.64 s stays) | `500` | new |
| `FogFadePercent` | (no row) #5782: with `DrawDistanceToFog`, a thing fades out over this percentage of its draw range before the point it stops being drawn, instead of PC's 20 m, so at speed or far out it comes out of the fog slowly; it's never drawn further out | `0` to `50`; `0` PC's 20 m | `10` | new |
| `FogDrawPixels` | (no row) #5782: with `DrawDistanceToFog`, how many pixels a thing still shows through the fog where it starts to be drawn (#5729's was 4): lower draws things deeper in the fog, where it hides more of them, and costs more frame time. A detailed model in place of its LOD stays at 16 | `0` to `16`; `0` everything to the far clip | `3` | new |
| `GrassDistance` | View Distance's Grass Distance (#5824; no row before). #5777: with Draw Distance above PC's 1.8, the grass is made and drawn further out (PC's 60 m, faded out by 80 m, on the ground within 100 m) by the setting over 1.8, 2.2 times at 4.0, fading out over a fifth of its range at the edge, and thinned out with distance past PC's 60 m; the procedural objects (bushes, rocks) stay PC's. It costs frame time: a countryside drive at 2560x1440 on an RX 5700 XT went from 158 to 153 fps on Vulkan and from 211 to 194 on GLES2. #5824: a multiplier on that, 1 to 3 (so at Draw Distance 1.8 and below too), the ground triangles at most 500 m out and never past the far clip (the collision cache follows them, PLANTMGR_COLENTITY_RANGE at least; 4096 triangles, 120 cached ground entities). A value from before, `1`, means the same as then | `0` PC's (the row's Off), `1.0` to `3.0` (the row steps by 0.25 and shows percent) | `0` (#6026: the Medium preset's; `1.00` before) | new |
| `FixAlphaEdges` | (no row) #5749: the soft, partly see-through edges of textures with alpha (plants, bushes, grilles, glass) are drawn after the rest of the scene (the vehicles and the sorted see-through things included), so they blend with what's really behind them instead of hiding it: the blue outline round the cactus in Cut Throat Business's last cutscene, and a car behind the bushes outside Denise's house. Everything in interiors; on the main map what's within 40 m of the camera. With multisampling (Antialiasing 2 and up) on Vulkan, OpenGL and Metal those edges use alpha to coverage, so overlapping leaves show each other in any order; Direct3D 9 and no multisampling draw them blended in two steps. Fading things, and the whole frame while a mirror or reflective floor is in view, are drawn as PC drew them | `1` on, `0` PC's | `1` | new |
| `VisualFXQuality` | No row since #6026: PC's Visual FX Quality, its one setting for everything below, which #6026 split into Graphics' rows. Written as the FX level they're closest to, for the builds from before. A sa.ini without the keys below (one from before #6026, or an imported `gta_sa.set`) gets them from this once, exactly: Very High → every one at Medium; High (PC's default) → Shadow Medium-Low, the rest Medium; Medium → Low; Low → Very Low (Vegetation Off). The old `ShadowQuality`'s `0` and `1` are kept, and its `2` (as Visual FX decides) takes this. A new sa.ini starts at Very High: every one Medium | `0` low, `1` medium, `2` high, `3` very high | `3` (since #6026; PC's was `2`) | gta_sa.set |
| `ShadowQuality` | Graphics' Shadow Quality (#6025; #6026's levels, the user's 2026-12-29: PC's Visual FX levels are Medium and below), used at once: the shadows of things (peds, vehicles, objects, poles). `0` Disabled: none of them (the world's baked lighting, the light pools of headlights, lamps, fires and pickups, blood, scorch marks and the scripts' shadows stay); `1` Very Low: PC's blobs under peds and vehicles, and the poles' and objects' shadows (PC at Visual FX low); `2` Low: and the vehicles' stencil shadows (FX medium); `3` Medium-Low: and the player's real-time shadow (FX high, PC's default); `4` Medium: and every ped's (FX very high); `5` High (#6025): the sun's (the moon's at night, a near-vertical light indoors) shadow map, on the ports' renderers (Vulkan, OpenGL ES 2, Metal, Direct3D 11 and 12), cascaded (smap7): a box over the first slice of the view and a cascade to 160 m (4096x4096) and two softer ones beyond (2048x2048), sharp to about 350 m and blurred from there to where the time cycle's fog ends, the far ones drawn in turns (about 320 MB of GPU memory, 480 MB with Smooth Gradients' 16-bit targets but on GL ES); what the scene draws casts into it (in the far cascades a loaded building, else its LOD, every size; the farthest the buildings and LODs alone; indoors only the player), but not lit windows, neon and spray tags (#6206), nor signs, lettering and paint lying flat on a wall or the ground (#6235), and everything 3D (the world, peds, vehicles, the mirror's image) receives it, but water, sky, clouds, particles, decals and light pools don't. Within its nearer cascades there are no stencil, real-time, blob or projected pole shadows; the light pools stay; `6` Very High: the map sharp out to the fog (every cascade 4096x4096, drawn every frame) and a near cascade over a 32 m box ahead of the camera (0.78 cm a texel, so the slim parts of a palm leaf's shadow, wires and fence mesh near the player stay whole), with soft edges that widen with the caster's height over the ground; it costs more GPU time and about 770 MB (1150 MB with Smooth Gradients' 16-bit targets but on GL ES). On Direct3D 9 the row still says High or Very High, but the game draws Medium's shadows (Direct3D 11 and 12 draw the map since #6223). Map shadows by the moon start at 20:00 (fully at 20:30) and end before 02:30. A value from before #6026 (no `ParticleQuality` key) is read on the old scale: `2` (followed Visual FX) as `VisualFXQuality` says, #6039's `3` and `4` as `5` and `6`; a `5` or `6` there is this scale's (smap7: it was dropped) | `0` to `6` | `4` | new |
| `ParticleQuality` | Graphics' Particle Quality (#6026), used for the effects made after the change, as on PC: `0` Very Low: half the rate, half the particles skipped, the wheels' dust and sand on 1 frame in 4 (8 far off or with no player vehicle) (PC at Visual FX low); `1` Low: 0.75 of the rate, a quarter skipped, the wheels' on 1 frame in 2 (4) (FX medium); `2` Medium: all of them (FX high and very high); `3` High, the port's: and the wheels' dust and sand on every frame (with PS2 Visuals, the PS2's own frames stay) | `0` to `3` | `2` | new |
| `VegetationQuality` | Graphics' Vegetation (#6026), used at once: the grass. `0` Off: none (PC at Visual FX low); `1` Low: to half its range (FX medium); `2` Medium: its whole range (FX high and very high). The procedural objects (bushes, rocks) stay, as on PC. `GrassDistance` scales the range on top of it | `0` to `2` | `2` | new |
| `ReflectionQuality` | Graphics' Reflections (#6026), used at once: `0` Very Low: a 512x256 mirror buffer (PC at Visual FX low); `1` Low: 1024x512 (FX medium); `2` Medium: and the cars' specular pass on their low-detail models too (FX high and very high); `3` High, the port's: a 2048x1024 mirror buffer, sharper mirrors and reflective floors | `0` to `3` | `2` | new |
| `CloudQuality` | Graphics' Cloud Quality (#6026), used at once: the share of the volumetric clouds drawn. `0` Very Low: half (PC at Visual FX low); `1` Low: 66% (FX medium); `2` Medium: all (FX high and very high) | `0` to `2` | `2` | new |
| `Anisotropy` | Graphics' Texture Filtering (#6026), used at once (on the textures loaded already too): the textures' anisotropic filtering. `0` the graphics card's most (PC at Visual FX high and very high); `1` none (FX low and medium); `2`, `4`, `8`, `16` that many, at most the card's. Where the renderer has anisotropic filtering: Direct3D 9 does; the Linux and macOS renderers have none so far, as with PC's Visual FX | `0`, `1`, `2`, `4`, `8`, `16` | `0` | new |
| `Antialiasing` | Graphics' Anti Aliasing's multisampling: the row's entries Off, FXAA, MSAA 2X, 4X, 8X and 4X + FXAA set it and `FXAA` (#5683); a level with no entry shows as the one below it | `1` none, `2` to `4` (PC's), `8`, `16` (as far as the card has them) | `1` | gta_sa.set |
| `FXAA` | Graphics' Anti Aliasing's FXAA (its FXAA entries) | `0`, `1` | `0` | `FXAA` |
| `SmoothGradients` | Graphics' Smooth Gradients | `1` on, `0` PC's 8-bit frame | `1` (on at the Medium preset too: #6026's one exception to PC's look) | `SmoothGradients` |
| `ReShade` | No menu row (#6241): ReShade (embedded), [reshade.md](reshade.md): ReShade's effects, its overlay (`[Bindings]`' `RESHADE_OVERLAY`, Home) and its add-ons on the Vulkan renderer (Linux x86-64 and Windows) and Direct3D 11 and 12 (Windows), its own settings in the user folder's `reshade/`; read at the start. Off, nothing of it is loaded | `0`, `1` | `0` | new |
| `PS2Visuals` | Visual Style's PS2 Visuals (#5791), used at once: `1` takes the PlayStation 2's (PAL v1.03's) look where it differs from PC's, a group of #5791's rows at a time. So far: the time cycle's colours are `timecycp.dat`'s (the PS2's file, which PC 1.0 ships too), and the post effects are the PS2's: the colour filter on every frame with its maths (the frame times colour 1 / 128, plus the frame half a pixel over times colour 2 / 128 at alpha / 128), each effect seeing the ones before it, night vision's and infrared's PS2 tints and passes, the PS2's brightening grain (64x64, masks 16 and 24, new at 25 a second), its speed blur (alpha 48, strips stretched down, whole-pixel shake), underwater ripple (no green, 0.63 of the frame), CCTV lines (a quarter black), radiosity on with a real bright pass, and its stream.ini's `pe_` values. Works on every renderer (D3D9, Vulkan, GL ES 2, Metal) | `0` (PC's), `1` | `0` | new |
| `VectorArt` | Visual Style's Vector Map and Icons (#5977), used at once: `1` draws the radar map (the radar, the frontend map and the menu's small map) and the icons (blips, the HUD's sprites, the weapon icons, the radio logos) from `vector/`'s SVG files at the size they're shown, in place of PC's bitmaps; a copy in the user folder's `vector/` is drawn in place of the game folder's. Without `vector/`'s files each is drawn from PC's texture. Turning it off frees what it made. [vector-art.md](vector-art.md) | `0` (PC's), `1` | `1` | new |
| `RenderScale` | Screen's Render Scale (#5816): the 3D scene and its post effects are drawn at this times the screen's size, then filtered to it (each pixel the average of the scene's pixels under it above 1, so a factor such as 1.5 is as exact as 2; bilinear below 1), and the HUD, the menus and the text are drawn over it at the screen's size, so they stay sharp. Above 1 is supersampling (smoother edges, fences and wires; costs frame time and video memory, about the scale squared), below 1 is cheaper and softer. A scale the graphics card can't have (its largest image side, or more than half its video memory) keeps the scale with fewer Anti Aliasing samples first, then the largest step that fits, said in the log. Changes show at the next frame. [linux-port.md](linux-port.md#render-scale) | `0.5` to `4.0` (the row steps by 0.25 and shows percent) | `1.00` | new |
| `MenuStyle` | Interface's Menu Style (#5680) | `1` the PlayStation 2's menu (tabs), `0` PC's menu | `1` | registry/settings.ini `MenuStyle` |
| `MipMapping` | Graphics' Mip Mapping | `0`, `1` | `1` | gta_sa.set |
| `Subtitles` | Subtitles' Subtitles (the cutscenes' subtitles) | `0`, `1` | `0` | gta_sa.set |
| `HUD` | HUD's HUD Mode | `0`, `1` | `1` | gta_sa.set |
| `RadarMode` | HUD's Radar Mode | `0` map and blips, `1` blips only, `2` off | `0` | gta_sa.set |
| `MapLegend` | HUD's Legend | `0`, `1` | `0` | gta_sa.set |
| `Widescreen` | PC's Widescreen row: kept, not used (the game is always widescreen, #5554) | `0`, `1` | `0` | gta_sa.set |
| `HudAspect` | HUD's HUD Aspect: where the HUD is on a screen wider than 4:3 (at 4:3 both are the same). The menus, the loading screens, the crosshairs and the scripts' 2D (minigames' screens among them) stay in the 4:3 box either way | `0` 4:3: in a 4:3 box in the middle (#5554); `1` Widescreen: each element at the screen's own edge (the radar at the left, the money and weapon at the right), at its 4:3 shape | `0` | new |
| `HudScale` | HUD's HUD Scale: the HUD's and the in-game text's size (the help box, the mission text and subtitles, the timers), each element scaled around the corner or edge it's placed from; not the menus (start-up and pause, both styles), the crosshairs, the scripts' 2D or the loading screens | `50` to `150` (percent; the row steps by 10) | `100` | new |
| `SubtitleSize` | Subtitles' Size: the subtitles' size, apart from HUD Scale, from the bottom's middle; the text wraps to the screen and keeps clear of the radar. The subtitles are the brief messages: the speech in cutscenes and in play and the mission text alike (one channel in PC's code) | `50` to `200` (percent; the row steps by 10) | `100` | new |
| `SubtitleColour` | Subtitles' Colour: the subtitles' text (highlighted words keep their colours; the black shadow stays) | `0` white (PC's), `1` yellow, `2` cyan, `3` green, `4` orange, `5` pink | `0` | new |
| `SubtitleBackground` | Subtitles' Background: a box behind the subtitles | `0` none (PC's), `1` black, `2` grey, `3` dark blue | `0` | new |
| `SubtitleOpacity` | Subtitles' Opacity: the background box's | `25`, `50`, `75`, `100` (percent) | `75` | new |
| `PerfOverlay` | Other's Performance Overlay (#6075): a panel of the frame's times and the game's limits on the right of the screen during play (not in the menus), in the game's font, placed and sized as the HUD is (HUD Aspect, HUD Scale), the same on every renderer. `[Bindings]`' `PERF_OVERLAY` key (F9) cycles it, and it's kept. **Simple**: the frame rate; the frame's time (averaged over a quarter of a second, the text's refresh) and the slowest frame of the last second; a graph of the last 120 frames (green to 60 fps, yellow to 30, red slower; lines at 60 and 30); the main thread's time for the frame (Idle's work to the swap, less its waits on the render queue's thread), the render queue's thread's (the time it wasn't asleep or in the swap; Direct3D 9 has none) and the GPU's, from the renderer's timestamps, read a frame or more later and never waited for (Vulkan and Direct3D 12 time the frame's command buffer; Direct3D 9 and 11, OpenGL and GL ES from the frame's first command to its last, so a frame the CPU holds back counts its wait too; Metal the frame's command buffer; "-" where the device has no timestamps).; and the GPU's memory, **VRAM** in use of its total, "-" for what the renderer can't tell, read four times a second, never waiting on the GPU (Vulkan: `VK_EXT_memory_budget`'s use and budget of the device-local heaps, else their size; Direct3D 11 and 12: DXGI's `QueryVideoMemoryInfo`, else the adapter's dedicated memory as the total; Metal: the device's allocated size of its recommended working set; GL: `NVX_gpu_memory_info` only, since `ATI_meminfo` has no total; Direct3D 9: no use, and the available texture memory as an approximate total). **Detailed**: and the streaming (#6066's figures: the memory budget, Auto's or `StreamingMemory`'s; what's loaded, in MB and as a part of the budget, yellow from 80% and red from 95%; the files asked for; the files evicted a second, and of those the ones asked for again within 5 s; the main thread's waits for a read a second, and their time a second), the process's memory (the platform layer's `psGetMemoryInfo`: what's resident, and the address space used of its size on the 32-bit builds), the renderer (its name, draws a frame, triangles a frame, instanced draws and their copies, the shadow map's casters and its time on the main thread and the GPU (GL, Vulkan, Direct3D 11 and 12), and the pipelines made at a draw a second and how many draws found theirs in the cache: Vulkan and Direct3D 12), and a second column of the pools and lists: each one's entries now, the most since the level was chosen, and its size, the most in yellow from 80% of the size and red from 95%. The lists are the frame's: the scene's render lists and alpha lists, the shadows stored for the frame's draw. Above the pools, the frame's **render stages** (stagetimes), in the order they're drawn, each one's time a frame on the main thread (**CPU**: its time in the stage, so the stages add up to the frame; the update's includes the game's own work, the present's the swap and the frame limit's wait), on the render queue's thread (**RT**, where the renderer has one: its time in the stage, less its sleeps) and on the GPU (from timestamps at each stage's start, read a few frames later, never waited for: Vulkan's `vkCmdWriteTimestamp`, Direct3D 12's timestamp query heap, Direct3D 11's and 9's `TIMESTAMP` queries inside a `TIMESTAMP_DISJOINT` one, OpenGL 3.3's `glQueryCounter`, GL ES's `EXT_disjoint_timer_query`; Metal can't time a stage, so it has no GPU column, nor does a device without timestamps), and the draws, averaged over half a second, the most expensive render stage (not the update nor the present) in yellow, and the frame's sums under them. The stages: **Update** (from the frame's start: the game's update, the render lists, PreRender), **Shadow map** (Shadow Quality High's caster passes, every cascade), **Sky, clouds** (the clear, the sky's polygons, the clouds and the horizon), **World** (the roads, buildings and objects, plants, breakable glass, a mirror's reflection), **LODs**, **Peds, vehicles** (the peds drawn among the buildings, the vehicles and peds of the sorted list, the weapons, the first-person car; the car shine, PS2 Visuals' too, is in each vehicle mesh's draws, so it's here), **See-through** (the sorted list's other entities, the alpha edges' second pass, the draw-last objects, and with PS2 Visuals the entities drawn with the PS2's alpha test, both passes), **Water**, **Shadows** (the stored and static shadows, the stencil shadows), **Effects** (birds, skidmarks, coronas, particles, rain, searchlights...), **Post effects** (CPostEffects' colour filter, radiosity, night and infrared vision, the speed and motion blur, Render Scale's filter), **HUD, 2D** (the HUD, the menus, the fade), **This overlay** (its own cost), **Present, wait** (the screen's last pass: the gamma ramp, FXAA and Smooth Gradients' dither, then the swap and the frame limit). A stage drawn in pieces (a ped among the buildings) has each piece's time; past 448 such pieces a frame the rest stay in the loop's stage. Off costs nothing: nothing is timed or counted but the draws, the GPU writes no timestamps, and each stage's place costs one test; the stages are timed only at Detailed (about 40 to 500 marks a frame, a timestamp each) | `off`, `simple`, `detailed` | `off` | new |

### `[Audio]`

| key | meaning | values | default | was |
|---|---|---|---|---|
| `SfxVolume` | SFX volume | `0` to `64` | `64` | gta_sa.set |
| `RadioVolume` | Radio volume | `0` to `64` | `64` | gta_sa.set |
| `RadioStation` | the station the radio is tuned to | `0` police, `1` Playback FM, `2` K-Rose, `3` K-DST, `4` Bounce FM, `5` SF-UR, `6` Radio Los Santos, `7` Radio X, `8` CSR 103.9, `9` K-Jah West, `10` Master Sounds 98.3, `11` WCTR, `12` User Track Player, `13` off | random (PC's) | gta_sa.set |
| `RadioAutoTune` | Radio Auto-Tune | `0`, `1` | `1` | gta_sa.set |
| `RadioEQ` | Radio EQ | `0`, `1` | `1` | gta_sa.set |
| `UserTrackAutoScan` | User Track Options' Automatic Media Scan | `0`, `1` | `0` | gta_sa.set |
| `UserTrackPlayMode` | User Track Options' Play Mode | `0` radio, `1` random, `2` sequential | `0` | gta_sa.set |
| `LastUserTrack` | the user track played last (the game's own) | a number | `0` | gta_sa.set |

### `[Controls]`

| key | meaning | values | default | was |
|---|---|---|---|---|
| `ControlMethod` | PC's Controller Setup > Configuration row, gone (#5954, the user's choice): read and not used, and written with the device in use so PC's file keeps its place. The control method is the device the first player used last: a pad gives the pad's camera and lock-on targeting, the keyboard or the mouse the mouse's camera and free aim, and the prompts name that device's buttons. It changes on a real input (a button, a stick past half, the mouse moved), not while the target button is held, and at most once every half second | `0`, `1` | `0` | gta_sa.set |
| `MouseSensitivity` | Mouse Settings' Mouse Sensitivity | above `0`, up to `0.005` | `0.000625` | gta_sa.set |
| `InvertMouse` | Mouse Settings' Invert Mouse Vertically, as the menu shows it | `0`, `1` | `1` | gta_sa.set (its opposite) |
| `SteerWithMouse` | Steer With Mouse | `0`, `1` | `0` | gta_sa.set |
| `FlyWithMouse` | Fly With Mouse | `0`, `1` | `1` | gta_sa.set |
| `MouseSmoothing` | milliseconds the mouse's movement is spread over (no menu row) | `0` (none) to `50` | `0` | `MouseSmoothing` |
| `InvertPadLeftX`, `InvertPadLeftY`, `InvertPadRightX`, `InvertPadRightY`, `InvertPadLeftAxis`, `InvertPadRightAxis` | Joypad Settings' inversions | `0`, `1` | `0` | gta_sa.set |
| `Vibration` | Controller Setup's Vibration | `0`, `1` | `1` | `Vibration` |
| `StickSensitivity` | Joypad Settings' Stick Sensitivity (#5954): the first player's right stick (the camera on foot and in a vehicle, and the aim) scaled by it; above 100 the full turn comes with less tilt, the top speed stays PC's (the stick's range) | `50` to `200` (percent; the row steps by 10) | `100` (PC's) | new |
| `PadBindingsSaved` | no menu row (#6048): written as `1` with `[Bindings]`, saying its `Pad:` entries are the ones set, so a pad control deleted in the menu stays deleted, every one of them included. A sa.ini without it (from before #6048) and with no `Pad:` entry at all gets the pad's defaults, as below | `0`, `1` | `1` (written with the controls) | new |

### `[Bindings]`

One line an action, named as the game names it (`e_ControllerAction`: `PED_FIREWEAPON`, `GO_FORWARD`,
`VEHICLE_ENTER_EXIT`...; every one of the 59 is written, the debug ones included). Its controls are listed in the
order the menu shows them, separated by commas, each one as:

- `Key:<key>` and `Key2:<key>`: the two keyboard keys an action can have (PC's `KEYBOARD` and `OPTIONAL_EXTRA_KEY`); a
  key alone, without `Key:`, is the first free one of the two;
- `Mouse:<button>`: `Left`, `Middle`, `Right`, `WheelUp`, `WheelDown`, `X1`, `X2`;
- `Pad:<button>`: a game controller's button, as an Xbox pad names them: `B`, `A`, `X`, `Y`, `LT`, `RT`, `LB`, `RB`,
  `Back`, `LS`, `RS`, `Start`, `DpadUp`, `DpadRight`, `DpadDown`, `DpadLeft` (SDL's pads give the game's `JOY1` to
  `JOY16` in that order); or `1` to `16` for another joypad's button numbers.

The pad's defaults are the PlayStation 2's standard layout (#5954): PC's own joypad defaults already were, in SDL's
PlayStation 2 adapter order (✕/A sprint and accelerate, □/X jump and brake, ○/B fire, △/Y enter and exit, R1 target and
handbrake, L1 action and secondary fire, L2/R2 weapons and look left/right, L3 crouch and horn, R3 look behind and
sub-missions, Select camera, the d-pad's group control, conversation and radio), and L1 also shows on Center Camera, as
on the PS2. They're set whether or not a pad is plugged in. A sa.ini from before #6048 (no `PadBindingsSaved=1` in `[Controls]`)
with no `Pad:` entry at all (saved with no pad plugged in) gets them; any `Pad:` entry is the player's own setup, kept
as it is (PC's untouched defaults gain the Center Camera entry). A sa.ini written since keeps its `Pad:` entries as
they are, none at all included: a pad control deleted in the menu stays deleted.

Keys: `A` to `Z`, `0` to `9`, the other characters as they are (`Space` and `Comma` by name), `Esc`, `F1` to `F12`,
`Ins`, `Del`, `Home`, `End`, `PgUp`, `PgDn`, `Up`, `Down`, `Left`, `Right`, `Num0` to `Num9`, `Num/`, `Num*`, `Num-`,
`Num+`, `Num.`, `NumEnter`, `NumLock`, `ScrollLock`, `Pause`, `Backspace`, `Tab`, `CapsLock`, `Enter`, `LShift`,
`RShift`, `Shift`, `LCtrl`, `RCtrl`, `LAlt`, `RAlt`, `LWin`, `RWin`, `Menu`; `#<code>` for any other code the game
keeps (a lower-case letter, a Latin-1 character such as `#233`). Nothing after the `=` unbinds the action. A line that
can't be read (an unknown name, a device given twice) keeps the action's default controls, and a missing line too.

`PERF_OVERLAY` (#6075) isn't one of the game's actions: it's the key that cycles the performance overlay (`[Display]
PerfOverlay`), Off, Simple, Detailed. Only its `Key:` and `Key2:` are taken (a mouse or pad button would be the
game's), it has no row in the Controls menu, and it's F9 when the line is missing (written then): a key PC's Controls
menu never lets an action take.

`RESHADE_OVERLAY` (#6241) isn't an action either: it's the key that opens and closes ReShade (embedded)'s overlay
while `[Display] ReShade` is on ([reshade.md](reshade.md#the-overlay)). Only its `Key:` and `Key2:` are taken, it has
no row in the Controls menu, and it's Home when the line is missing (written then, the first start with ReShade on).
The overlay sees it before the game does, and the game never gets it.

```ini
[Bindings]
PED_FIREWEAPON=Key:Num0, Key2:LCtrl, Mouse:Left, Pad:RB
VEHICLE_ENTER_EXIT=Key2:F, Key:Enter, Pad:Y
PED_JUMPING=Space
```

### `[Player2]` and `[Player2Bindings]`

The second player's pad in the PlayStation 2's two-player games (#5954), which Controller Setup shows with its Player row
on 2. Every pad is the first player's, with the keyboard and the mouse. At a `2 PLAYER` pickup, the pad that presses the
second player's Sprint button (his `PED_SPRINT` binding, PC's ✕ / A by default) becomes his until the game ends; the
first player keeps the other pad, or the keyboard and the mouse alone when there's only one. A game a script starts
without that press gives him the second pad, else the only one. His pad going away during a game pauses it, as on the
PlayStation 2.

| key | meaning | values | default |
|---|---|---|---|
| `InvertPadLeftX`, `InvertPadLeftY`, `InvertPadRightX`, `InvertPadRightY`, `InvertPadLeftAxis`, `InvertPadRightAxis` | his Joypad Settings' inversions | `0`, `1` | `0` |
| `Vibration` | his Controller Setup's Vibration | `0`, `1` | `1` |
| `StickSensitivity` | his Joypad Settings' Stick Sensitivity, as `[Controls]`' | `50` to `200` | `100` |

`[Player2Bindings]` is his pad's controls, one line an action as `[Bindings]`, with `Pad:` entries only (the keys and the
mouse are the first player's). Without it his are PC's joypad bindings.

### `[Game]`

| key | meaning | values | default | was |
|---|---|---|---|---|
| `Language` | Interface's Language: the game's language | `English`, `French`, `German`, `Italian`, `Spanish` (or `0` to `4`) | the system's, if its text is there | gta_sa.set |
| `SkipIntro` | Other's Skip Intro (#5683): skips the logos, the intro movie and the title at the start | `0`, `1` | `1` (since #5683; a `0` already there stays) | `SkipIntro` |
| `SavePhotosToGallery` | Other's Store Gallery Photos | `0`, `1` | `1` | gta_sa.set |
| `DiscordPresence` | Other's Discord Presence | `0`, `1` | `1` | `DiscordPresence` |
| `LogFile` | no menu row (#5733): `1` writes the game's log, the lines it writes on its output (stderr), to `gta_sa.log` next to `sa.ini`, made new at each start, from the start's first lines (kept in memory until `sa.ini` is read), 16 MB at most ([docs/linux-port.md](linux-port.md#the-log)) | `0`, `1` | `0` | new |
| `StreamingMemory` | View Distance's Streaming Memory (#6066), used at once: Auto, 512 MB, 1 GB, 2 GB or 4 GB (the 32-bit builds: Auto and 512 MB), and no graphics preset sets it (it's about the machine, and Auto suits every preset); a number sa.ini has that isn't one of those is shown as it is and steps to the next. The megabytes of the world's models (IMG data, as the game counts it: each file's sectors) kept loaded before the least used go. PC's 50 MB filled within about 20 s of moving, and models still in view were let go and read again. `auto`: sized from the machine and the images. It starts at 512 MB, or two fifths of all the images' files if that's more (a texture pack's are bigger), within what the free memory allows; once a second it grows by a quarter (at least 64 MB) when the streaming is short of it (8 or more files read again within 5 s of being let go, or nothing it could let go), up to the images' whole size and at most 4 GB (1 GB on the 32-bit builds), never into what the OS keeps (2 GB, or an eighth of the machine's memory if that's more: half of what's free above that, as each megabyte of IMG data costs one to two in memory) nor a 32-bit build's last 768 MB of address space; and it gives memory back, down to 256 MB, when free memory falls below three quarters of that headroom (or a 32-bit build's free address space below 512 MB). A number fixes it. A smaller budget is reached 16 MB a frame, the least used first, so a frame never stalls on it. The game's log says each change (`streaming: memory budget ...`), and `GTASA_STREAMING_TRACE=1` adds a line a second of what it let go. stream.ini's `memory` line, which PC overwrote, counts where it asks for more. An older sa.ini's `StreamingMemoryMB` becomes this key once: its `512` (the default every sa.ini had written) or a value it can't read becomes `auto`, a smaller value `512`, a bigger one the nearest of `1024`, `2048` and `4096`; the old key is removed | `auto`, or `50` (PC's) to `4096` (`512` on the 32-bit builds: the x86 Windows exe and the i386 port; a bigger number is taken as 512 there) | `auto` | `StreamingMemoryMB` (#5708: `50` to `1024`, `512` by default) |
| `StreamingVehicleModels` | no menu row (#5778, #6066): how many vehicle models stay loaded before the least used one goes (`desiredNumVehiclesLoaded`). The game wants 39 to 70 at once (the zone's car groups, the gangs', the car generators in range and what's in the world); at PC's 22, a parked car's or boat's model could go while its car generator waited for it, and two such generators in range took each other's model every few frames. A vehicle model asked for in the last second is no longer let go for another at the limit, at any value. stream.ini's `vehicles` line no longer counts (above 23 it turned PC's limit off, and the game hung at 50 loaded vehicle models). `auto`: one per 5 MB of the `StreamingMemory` budget, following it as it changes: 102 at 512 MB, every model from about 1060 MB (100 models are about 22 MB of IMG data; every vehicle model is 45 MB). An older sa.ini's `100`, the default before, becomes `auto` with the `StreamingMemoryMB` change above; another count is kept | `auto`, or `22` (PC's) to `212` (every vehicle model) | `auto` | new (#5778: `100` by default) |
| `TrafficVariety` | Other's Traffic Variety (#5807), used at once: `1` widens the random traffic's mix. PC streamed in one new car model of the zone's every 14 s (and one every 2.6 s only while fewer than 3 were loaded), and picked each new car by `vehicles.ide`'s frequency alone, whatever was already on the road, so on arriving somewhere the traffic came from 3 or 4 models, the most frequent and the player's own (it stays loaded while he drives it) among them. With `1`: a new model of the zone's every second while fewer than 16 are loaded, then one every 5 s with the zone's most used model that has no car in the world let go; and each random car's model picked by its frequency divided by the square of one more than its copies in the world, the player's vehicle counting as 4. The models still come from the zone's car groups (`cargrp.dat`, by `popcycle.dat`'s percentages); gangs', dealers', cops' and parked cars are PC's. 16 car models are about 4 MB of the `StreamingMemory` budget, inside `StreamingVehicleModels` | `0` (PC's), `1` | `0` | new |
| `KeepTrafficWhenTurning` | Other's Keep Traffic When Turning (#5851), used at once: `1` keeps the street you turned away from. PC removes a random car past 45 m as soon as it's off screen unless it was drawn in the last 3 s, and a random ped past 25 m unless it was on screen in the last 4 s (a cop 10 s), and makes new ones out of view (cars at 38 m, peds at 15-25 m), so turning the camera away with the mouse or the pad for more than 3 or 4 s and back showed other cars and people (the look-behind button kept them already). With `1`, a car or ped seen on screen keeps its full removal range (170 m, 54.5 m) for 20 s after it was last seen; a later keep time (a set piece's, a roadblock's) is never shortened; and once the player moves away from one (faster than 5 m/s, and it's behind his direction of travel) only PC's keep time counts, so the cars and peds he drives past don't hold the counts behind him. The counts stay capped as on PC: fewer new ones are made, and the pools see no more | `0` (PC's), `1` | `0` | new |
| `ShowMissingAssets` | no menu row (#5711, #5712): what's drawn for a file the streaming gave up on (missing, corrupt, cut short, or too big for its buffer). `1` draws a black and magenta checker for each texture of a TXD it gave up on, and a box with the word MISSING, the size of the model's collision bounds, for a building or object model (peds and vehicles have none: they aren't drawn). A texture a model names that its TXD doesn't have, which 1.0 has a few of, stays untextured as on PC | `0` (PC's: nothing), `1` | `1` | new |
| `StreamingBufferKB` | no menu row (#5712): the least size, in kilobytes, of the buffer the world's models are read into (half for each of the two reads in flight). It is never smaller than the largest file in the images, which PC's size was (2.59 MB with 1.0's data), so it can only make the buffer bigger | `0` (PC's) to `65536` | `0` | new |
| `PoolPeds` | no menu row (#6062): the ped pool's size, read at the start (the pool is made once and never moved). PedIntelligence has as many, and the point, patrol and node routes, the task allocators and the ped attractors follow it (PC's 64, 32, 64, 16 and 64 times this over 140, rounded up to 16: twice PC's at 255). Above PC's 140 the slots a save can name stay PC's: the scripts' peds take those first ([saves.md](saves.md#the-pools-sizes-6062)). At most 256, as the replay keeps a ped's slot in a byte | `140` (PC's) to `256` | `255` | new |
| `PoolVehicles` | no menu row (#6062): the vehicle pool's size, read at the start; the scripts' vehicles take PC's 110 slots first ([saves.md](saves.md#the-pools-sizes-6062)). At most 255, as the replay keeps a vehicle's slot plus one in a byte. Car Spawn Distance's most cars follow it (`CarSpawnDistance`) | `110` (PC's) to `255` | `255` | new |
| `PoolObjects` | no menu row (#6062): the object pool's size, read at the start; the objects a script makes take only PC's 350 slots, as the save holds the mission objects by slot ([saves.md](saves.md#the-pools-sizes-6062)), and the map's objects made from their dummies the slots above first. A slot is 412 bytes on the 32-bit builds | `350` (PC's) to `4000` | `1000` | new |
| `PoolEntryInfoNodes` | no menu row (#6062): the entries that link each ped, vehicle and object to the world's sectors it's in, read at the start: each entity in the world takes one for every sector list it's in (a big or long one several), and a full pool is a crash (`CPhysical::Add`'s new entry is made on NULL). Sized for the object pool: 600 objects more than PC's at Grove Street took 976 entries | `500` (PC's) to `20000` | `4000` | new |
| `PoolQuadTreeNodes` | no menu row (#6062): the nodes of the quad trees the map's IPLs, collision files and entry exits are found by, read at the start; a full pool is a crash too (a node made on NULL) | `400` (PC's) to `4000` | `600` | new |
| `StreamingBudgetMs` | no menu row (#5706): the milliseconds a frame may go on loading the world's models (both streaming channels, as many batches as finish, waiting for a read in flight while time is left) before it moves on. PC loaded one channel's batch a frame, so streaming ran at the frame rate and pop-in grew at low frame rates | `0` (PC's one batch a frame) to `50` | `3` | new |
| `SkyStreaming` | no menu row (#5704): whether models on screen are still asked for while flying high (in a vehicle more than 50 m over the ground and 10 m over the buildings). PC asked for none there, so trees and props, which have no LOD, stayed blank until the plane came down; `1` asks for those in the sectors ahead and close by (PC's priority sectors), not the rest of the wide view | `0` (PC's), `1` | `1` | new |
| `StreamingLookAheadMs` | no menu row (#5721): how far ahead in time, at the camera's current speed, models are asked for: the models in view of where the camera will be are streamed in too. PC asked for a model only once its entity was on screen within 300 m and within 50 m of its draw range, so flying or driving fast it came a fraction of a second before it was drawn | `0` (PC's) to `5000` | `2000` | new |
| `StreamingBigBuildingsInView` | no menu row (#5721): whether every big building and LOD on screen is asked for. PC asked only for those ahead (within 0.7 rad of the camera's heading) or within 283 m, so a distant one off to the side stayed blank until the camera turned to it | `0` (PC's), `1` | `1` | new |
| `StreamingKeepCurrentIpls` | no menu row (#5710): whether the map's sections (IPLs: buildings, props, trees) around a fast vehicle are kept loaded as well as those ahead of it. PC kept only those around a point 80 time steps of speed ahead (capped at 40 m going east or north), so above about 120 m/s going west or south the section the player was still in was dropped and loaded again, synchronously with the LOADCOL message, every frame for 7 to 12 frames at each section's edge | `0` (PC's), `1` | `1` | new |
| `StreamingPrefetch` | no menu row (#5705, improvement 9; the Linux and macOS ports only, the Windows exes ignore it): how many of the requested files nearest after each batch on the disk are hinted to the OS (`posix_fadvise` WILLNEED, macOS' `F_RDADVISE`) as the batch starts, so a slow disk reads them while it would otherwise wait for the next frame's batch. It changes nothing on an SSD or with the files in the OS's cache (mmap1's measurements on #5705); on a hard disk it about halves the entities drawn blank | `0` (PC's: nothing is read before it's asked for) to `64` | `8` | new |

### `[Port]`

What the game keeps for itself between starts, not settings:

| key | meaning |
|---|---|
| `RendererNote` | what the last start's renderer said (why it didn't start), shown under the device selection's lists |
| `RendererStarting` | the renderer a start is opening; still there at the next start, it stopped the game (#5601) |
| `CrashReportShown` | the newest crash report the player was told about |
| `ImportedVideoMode` | an imported `gta_sa.set`'s mode number, until the first start finds its size |
| `WindowRect` | the window's place when the Display Mode is `windowed` (#5808): `x,y,width,height`, the outer rectangle in pixels on Windows, the client area in SDL's units (points on macOS) on Linux and macOS; out of every display's bounds, it's not taken |

A setting a later build adds through the registry names (osw.cpp's `ReadRegistryValue`, the ports' `PortSettingsGet*`)
that this list doesn't name yet goes in `[Port]` under its registry name, and is imported from the registry or
`settings.ini` the same way.

## Where it is in the code

`src/Game/Core/UserSettings.cpp`'s `CUserSettings` (the file, the keys, the controls' text, `gta_sa.set`'s reader and
the import, with no game header: `port/linux/tests/user_settings.cpp` tests it, `ctest -R user_settings`);
`CMenuManager::SaveSettings` and `LoadSettings` (Frontend_PC.cpp) for the menu's settings; `WriteBindingsToUserSettings`,
`ReadBindingsFromUserSettings` and `LoadSavedControls` (ControllerConfig.cpp) for the controls; osw.cpp's
`ReadRegistryValue`, `WriteRegistryString`, `WriteRegistryDword` and `CUserSettings::ReadLegacySettings` (the registry,
read for the import only) on Windows, and `port/linux/platform/settings.cpp` (`PortSettingsGet*`/`Set*`, `settings.ini` for the
import) on Linux and macOS.
