# The vector map and icons (#5977)

PC draws its radar map from 144 bitmaps of 128 x 128 (`radar00`-`radar143` in `gta3.img`, 500 m each), and its blips,
HUD sprites, weapon icons and radio logos from small bitmaps (`hud.txd`, the frontend's TXDs, each weapon model's
`<model>icon`). At today's resolutions they're stretched: the map is blurred at the radar's range and very blurred
in the frontend map, and the icons are soft. With **Display > Graphics > Vector Map and Icons** (`[Display] VectorArt`
in `sa.ini`, on by default) all of them are drawn from SVG files instead, at the size they're shown. Off, nothing here
is used: PC's textures are drawn as they always were. Without `vector/`'s files (a game folder the release's archive
wasn't copied into), or with a file that can't be read, each map tile and icon is drawn from PC's texture, as with the
setting off.

## The files

They're in the game folder's `vector/` (every release archive has it, from `assets/vector/`):

| File | Drawn in place of |
|---|---|
| `vector/map/sa-map.svg` | the radar map (hdmap's trace) (the radar, the frontend map at every zoom, and the menu's small map, `frontend_pc.txd`'s `map`) |
| `vector/icons/blips/radar_*.svg` | `hud.txd`'s blips (`CRadar::RadarBlipSpriteFilenames`), on the radar, the map and the legend |
| `vector/icons/hud/*.svg` | `hud.txd`'s radar disc, plane ring, crosshairs, skip icon and the `arrow` blip; the frontend's menu arrow (`fronten1_arrow`), mouse pointer and crosshair; `pcbtns.txd`'s four PS2 buttons in the text |
| `vector/icons/weapons/*.svg` | each weapon model's icon (`ak47` for `ak47icon`...) and `hud.txd`'s fist |
| `vector/icons/radio/radio_*.svg` | the radio logos of Audio Setup |

**Your own copy:** a file in the user folder's `vector/`, at the same path (e.g. `Documents\GTA San Andreas User
Files\vector\map\sa-map.svg`, `~/.local/share/gtasa-pc/vector/map/sa-map.svg`), is drawn in place of the game
folder's, so a map or icon you've edited needs no rebuild; the game reads it at its next start (an icon at the next
resolution change too). The log says which files came from the user folder.

A file that's missing or can't be read as SVG is drawn from PC's texture, and the log says which.

### The map's coordinates

`sa-map.svg`'s viewBox is 6000 x 6000 **game metres**: x = game x + 3000, y = 3000 - game y, the whole state. The tile
of CRadar's grid at column x, row y (from the north-west) is the viewBox's square from (500x, 500y) to (500x + 500,
500y + 500). The document's own width and height may be in any unit (the shipped file's are 6000 mm, so Inkscape's
rulers read metres): the game scales the document's width to 6000 m. Keep the viewBox when editing.

### What an SVG may use

The files are rendered by [lunasvg](https://github.com/sammycage/lunasvg) 3.5.0 (MIT; vendored, `thirdparty/lunasvg-3.5.0`,
[third-party.md](third-party.md)), with what the shipped ones use: paths, rectangles, circles and ellipses, fills (both
fill rules) and strokes (caps, joins, dashes), linear and radial gradients, `<use>`, groups, opacity, clip paths and
masks. Hidden layers (`display:none`, Inkscape's hidden layers) aren't drawn: the shipped icons' reference layers (the
PC and Android bitmaps they were traced against) are left out of the release, and a copy of your own may keep them.
An id given twice names its first element, as in Inkscape and browsers (the game renames the later ones before lunasvg,
which would take the last). lunasvg has no filters (blurs, drop shadows), no text without a font (the game loads none), and no external images.

## How it's drawn

`src/Game/Renderer/VectorArt.cpp` (`CVectorArt`):

- **The map:** read when it's first drawn with the setting on. A worker thread parses it and renders, in order:
  - the **base level**, all 144 tiles at 128 x 128, in one render of the whole map cut into tiles (about 300 ms with the
    shipped map);
  - the **whole map** at 1024 x 1024, for the menu's small map;
  - then the **detail tiles** asked for, latest first: a tile drawn larger than 160 pixels on the screen asks for
    itself at a power of two at least that size (256, 512 or 1024; 512 at most on 32-bit x86), 20 to 32 ms each on average with the
    shipped map (81 ms at worst, a 1024 tile of Los Santos).
  
  Until a detail tile is there, the tile is drawn from its nearest level there is (another detail size, the base, or
  PC's `radarNN` before the base is ready), so nothing waits. The latest 40 detail tiles drawn are kept (40 MB at 512,
  160 MB at 1024 at most). Each tile has a texel of its neighbours round it, so that the bilinear filter blends across
  its edges and no seam shows.
- **The radar** asks for 500 m over its range times its height on the screen (about 254 px at 1080p on foot, 130 px at
  its widest): the base level at its widest, 256 on foot at 1080p, 512 at 4K. **The frontend map** asks for each
  tile's size on the screen: 128 at its widest zoom at 1080p, up to about 440 px (512) at its closest, 1024 at 4K.
- **The icons:** each rendered on the main thread the first time it's drawn, at a power of two at least its size on
  the screen times 1.25 (blips: 64 at 1080p, 128 at 4K; weapon icons, the radar disc and radio logos 128 and 256),
  again after a resolution change. `CSprite2d::SetRenderState` (every sprite), `CHud::DrawWeaponIcon` and the rocket
  launcher's crosshair take `CVectorArt::SpriteRaster(texture)`: the icon of the texture's name (and texture
  dictionary, for names two dictionaries share), else the texture's own raster. Nothing of PC's sprites is replaced
  or freed, so turning the setting off draws them again at once.
- **Threads:** the worker never touches RenderWare: it hands back pixel buffers under a mutex, and the main thread
  makes the rasters (`RwRasterCreate`, `RwRasterLock`: every renderer takes them, as the font atlas). The worker and
  the icons use separate lunasvg documents (lunasvg shares nothing between documents but a font cache, which SVGs
  without text never fill). Turning the setting off, and the game's end (`CGame::ShutdownRenderWare`), stop the
  worker (a render in progress finishes, about a third of a second at most), join it and free every raster.

Saves aren't touched.

## Licences

- `vector/map/sa-map.svg`: the map is a vectorized trace (hdmap1, #5977) of a higher-resolution render of San
  Andreas' radar map from a fan mod whose author we haven't been able to identify. If it's yours, please open an issue
  so we can credit you properly. The render (`gtasamap.png`, 6144 px) isn't shipped; the trace (6387 filled outlines,
  hdmap's optimised `gtasamap-opt.svg`) ships as it is, with its own 14 colours, shapes and layer order, less its
  hidden reference layer (a link to the render). The game draws it with no recolouring or post-processing of its own
  (the radar and the frontend map draw it as they drew PC's tiles, with their own overlays, such as the frontend map's
  shading of the zones not yet visited).
- The icons were drawn for sa_modern (#5977, icons v10) after the game's own art, PC's and Android's, which isn't
  shipped.
- lunasvg and plutovg are MIT (`licences/lunasvg-LICENSE.txt`, `licences/plutovg-LICENSE.txt`); plutovg's rasteriser
  and stroker are FreeType's, under the FreeType License (`licences/plutovg-FTL.txt`).
