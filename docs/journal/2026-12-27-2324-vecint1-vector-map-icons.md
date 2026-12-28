# 2026-12-27: the radar map and the icons from SVG files (vecint1, #5977)

The user's goal: "start the work of integrating these SVGs in place of the game's original radar files". Two sets:
a vector map of the whole state, and icons v10 (blips, HUD sprites, weapons, radio logos; `icons-v10/svg/`). The user
will hand-edit the map, so the game takes the SVG itself, not a bitmap baked from it. Two candidate maps were made:
osamui1/vec1's styled OpenSanAndreasMap export and hdmap1's trace of a 6144 px map image (`hdmap/svg/gtasamap.svg`,
5787 filled outlines, 14 colours). **The user chose hdmap's, kept as it is** ("do not use our style, keep the SVG's",
2026-12-28): it ships with only its hidden reference layer (a link to the image) taken out, and the game draws it with
no recolouring of its own. The code takes any SVG in the 6000 x 6000 game-metre format.

**Decided** (the design was reported before the code and confirmed, 2026-12-27):
- One setting for the map and every icon (the user's choice): Display > Graphics > **Vector Map and Icons**, after PS2
  Visuals, `[Display] VectorArt`. Off while it was a draft; **on by default** once the user had tried it (the user,
  2026-12-28). A game folder without `vector/` draws PC's art, as with it off.
- **lunasvg 3.5.0** (MIT, with plutovg 1.3.1) as the renderer, vendored byte for byte. nanosvg was out (no `<use>`, and
  the icons have 114); resvg would need Rust on every platform. Before choosing, both sets were rendered with it in
  scratch and compared with Inkscape's renders: the same, hidden layers skipped, the CRASH1 filter, gradients, `<use>`
  and the map's even-odd fills and caps and joins all right.
- **No disk cache.** A lunasvg render walks the whole document whatever the output size, so a whole-map render costs
  little more than a tile. One-off timings in scratch (not a measurement), one core. The shipped map (hdmap's,
  rebuilt without road spikes: 9.0 MB, 6387 paths): parse 92 ms; the base level (one 1514 px render of the whole map,
  cut into tiles) 305 ms; the whole map at 1024 px 194 ms; a tile at 256, 512 and 1024 px 19.8, 24.2 and 37.0 ms on
  average (worst 27.2, 39.7, 76.8). Its first build (2.4 MB): 255 ms base, 7.3-15.0 ms a tile; the styler's map: 77 ms
  base, 11.5-20.2 ms a tile. The file shipped in the end is hdmap's optimised one (`gtasamap-opt.svg`, 5.7 MB, the
  same 6387 paths; its render at 2048 px differs from v2's by 0.06% RMSE): parse 65 ms, base 283 ms, whole map 191 ms,
  tiles 20.0, 20.8 and 31.8 ms on average (worst 36.6, 37.2, 80.9). All of it on the worker thread, with the nearest level drawn meanwhile: the frontend map at
  its closest zoom (about 20 tiles) is sharp within a second. One worker was kept; a second (its own document, 92 ms
  and the memory of another parse) could halve that if the user finds it slow. The user's edits show at the next start
  without a cache to invalidate.
- The map in CRadar's own 12 x 12 tiles: a base level of 128 x 128 tiles always there (the zoomed-out map and the
  fallback), detail tiles of 256/512/1024 (512 at most on 32-bit x86) asked for by their size on the screen, the
  latest 40 kept. A texel of gutter round each tile so the bilinear filter leaves no seams. The worker never touches
  RenderWare: the main thread makes the rasters.
- The icons replace a sprite's raster where it's drawn (`CSprite2d::SetRenderState`, the weapon icon, the rocket
  crosshair) by its texture's name (and dictionary, for names two share), so PC's textures are never swapped out or
  freed and turning the setting off draws them again at once.
- The shipped SVGs (`assets/vector/`, every archive's `vector/`) are the sources with their reference layers taken
  out (those hold PC's and Android's bitmaps, and the map's links the game's radar tiles); a copy in the user folder's
  `vector/` wins, so the user's hand-edited map needs no rebuild.
- Licences: hdmap's trace isn't derived from OpenSanAndreasMap, so no CC BY-SA file ships (it did while the styler's
  map was the candidate). The render it traces comes from a fan mod whose author is unknown (the user, 2026-12-28):
  the docs and the release notes say so and ask the author to open an issue to be credited. lunasvg's, plutovg's and plutovg's FreeType licence files ship; release.yml's archive check lists them.

**Done:**
- `thirdparty/lunasvg-3.5.0` (`tools/vendor-thirdparty.py` checks it), CMake's `gtasa_lunasvg`,
  `ide/vs2025/lunasvg.vcxproj` in the solution and referenced by gtasa.vcxproj, `tools/project.py`'s list.
- `src/Game/Renderer/VectorArt.{h,cpp}` (`CVectorArt`), its uses in `Radar.cpp` (DrawRadarSection,
  DrawRadarSectionMap), `Frontend.cpp` (the menu's small map), `hud.cpp`, `sprite2d.cpp`, `Game.cpp` (shut down at the
  end), and the setting (`Frontend_PC.cpp`, `Menus.cpp`, `UserSettings.cpp`). The row's label FED_VEC in five
  languages is sa_data_files#33.
- `docs/vector-art.md`, `docs/settings.md`, `docs/third-party.md`, the release notes' line.

**Learned:**
- `CSprite2d::SetVertices`' UV overload takes the corners as left/right at the rectangle's first y, then left at the
  second y before right (its third pair is the fourth vertex's): the first try had the frontend map's tiles sheared
  along their diagonals.
- 61 of icons v10's files give an id twice (a layer named as the `<defs>` group it draws with `<use>`: `frame`,
  `petals`, `trophy`...). Inkscape, browsers and resvg take the first element, lunasvg the last, so its `<use>` drew
  the layer itself or nothing: the race trophy and the map's you-are-here arrow came out black. The game renames the
  later ones before parsing (`FirstIdsWin`); every icon then matches Inkscape's render (RMSE under 1.5% at 128 px,
  but for fronten1_arrow, whose test render was stretched to a square). The source files could be fixed in icons v10.
- Both maps' SVGs are 6000 mm wide: lunasvg's `width()` is in pixels (22677), so the game scales the document's
  width to 6000 m rather than assuming the viewBox's units.
- PC's frontend map tiles are stretched to the screen's aspect (StretchX and StretchY differ at 16:9); the vector tiles
  follow the same rectangles.

**Checked:** see the pull request: headless i386 port (GL ES 2 on Xvfb, llvmpipe) with the scene hook and an
evidence hook of its own (not committed), scratch HOME, XDG folders and GTASA_USER_DIR (the SVGs in its `vector/`,
which tests the user-folder copy), no input devices, before and after at 2560x1440 and 3840x2160.

**Next:** the user edits the map (an optimised SVG is planned).
