# The text's fonts

PC draws its text from two 512 x 512 bitmaps, `models/fonts.txd`'s `font1` and `font2`, stretched to the screen: blurred
at any resolution above PC's own, and limited to the characters of PC's five languages. sa_modern (#5865) draws every
glyph at the size it's shown instead, from one of two sources, on every platform and renderer:

- **The blackletter (BANK: zone names, "Wasted", "Busted")**: Beckett, Aaron Beck's font, the one PC's `font2` bitmap
  was made from, as a vector font for its letters, digits and plain punctuation, the characters `fonts.txd` has
  included. Each sits centred in its `fonts.dat` width, so the text's layout is PC's to the pixel; tracing its bitmap
  couldn't give the blackletter's spikes and hairlines back (its edges came out lumpy). Its cells that aren't the
  character they stand for in ASCII stay traced: `]` is the wanted star, `(` a `[`, `*` a `&`.
  PC's accented letters (À to ü) are composed: Beckett's letter, and an accent of Beckett's own at the size and height
  of PC's (measured on the player's `fonts.txd`: the accented cell's ink above its letter's top), centred over the
  letter's body. Beckett has only ` ^ ~ of the accents: the acute is its grave mirrored, the diaeresis two of its
  periods, the cedilla PC's, traced; an i loses its dot. Æ, æ, ß and ¡ are traced. Beckett's few other characters are
  broken (its Í is another glyph, its ý and Ł empty): only its ASCII is drawn. The Cyrillic of Russian, Ukrainian,
  Belarusian, Bulgarian, Serbian, Macedonian, Kazakh, Kyrgyz, Tajik, Uzbek and Mongolian is SA Gothic Cyrillic's, a
  blackletter traced by iamkovshevoy (#5984) from MSKL's Russian `fonts.txd`, whose letters were drawn after the
  game's own (1.1 and 1.2 add І Ї Є Ґ, Ђ Ј Љ Њ Ћ Џ, Ў, Ѓ Ќ Ѕ, Ә Ғ Қ Ң Ө Ұ Ү Һ, Ӣ Ӯ Ҳ Ҷ, Ѐ Ѝ, put together from its
  other letters); only its Cyrillic is drawn, its Latin and digits (traced from the same sheet, so their advances are
  `fonts.dat`'s to the texel) only fit its size and widths. The rest of Latin is Cloister Black's (Dieter Steffmann's,
  the closest in shape of fourteen blackletters scored against Beckett), then Pirata One's; the rest of Cyrillic is
  Yeseva One's. HEADING's Cyrillic is SA Title Cyrillic's, traced the same way from the heading sub-font of MSKL's
  `font1` (the same letters), then Rubik's.

- **A character `fonts.txd` has**: its cell of the player's own `fonts.txd`, traced at run time. The cell's alpha is
  upscaled with a cubic filter (Catmull-Rom, as an image editor's bicubic), cut at the glyph's 50% edge, and cleaned of
  DXT3's specks (islands smaller than 2.5 square texels, and ones under 6 that touch the cell's edge, a neighbour's
  bleed). The glyph keeps PC's exact look, position and width (`fonts.dat`'s), so every layout (the menus' columns, the
  help box, wrapping, justification) is PC's, and it stays sharp at any size. Nothing of Rockstar's glyphs is shipped:
  they're traced from the player's file each time the game starts.
- **Any other character** (Cyrillic, Greek, Polish, Czech, Turkish...): the face's base font, an OFL font of
  `fonts/` rendered by FreeType. It's scaled so that its cap height is the traced glyphs' on their baseline, and
  stretched so that its advances fit `fonts.dat`'s widths of the letters and digits (least squares); a second font is
  behind the first where it hasn't the character.

The drop shadow is PC's: the string drawn again, offset, in the drop colour. The edge (`SetEdge`) PC drew as the
string 8 more times at the edge's offsets, which at a high resolution makes an uneven border (thicker on the
straights than on the diagonals, gaps at the corners); here it's one outline, each glyph dilated in the atlas by the
edge's width on the screen (`SCALE_HUD` of the edge, the greatest coverage within that radius, anti-aliased), drawn
behind the glyph in the drop colour: the same width at every resolution and all round.

The faces of round letters (font1's, font2's capitals) are traced from their cells blurred a little first ([1 2 1]),
cut a little below half (47%), so that DXT3's 16 alpha levels don't make their contours wavy; the blackletter keeps
its spiky detail. A sub-font's replacement space is drawn from the texture's cell 0, as PC drew it: HEADING's `!`
("Mission passed!") is font1's cell 0.

## The faces

CFont's two styles and their sub-fonts are PC's four looks:

| Face (CFont) | `fonts.txd` | Used for | Base fonts |
|---|---|---|---|
| `FO_FONT_STYLE_BANK` | `font2`, cells 0-143 (the wanted star, the odd cells, Æ æ ß ¡: Beckett draws and composes the rest) | zone names, "Wasted", the menus' titles, the wanted stars | Beckett (ASCII), SA Gothic Cyrillic (Russian to Mongolian Cyrillic), Cloister Black and Pirata One (the rest of Latin), Yeseva One (the rest of Cyrillic) |
| `FO_FONT_STYLE_STANDARD` | `font1`, cells 0-143 | subtitles, the help box, the menus' text | Jost, weight 800; JostCyrillic (the Cyrillic and signs Jost hasn't) |
| `FO_FONT_STYLE_SPACEAGE` | `font2`'s sub-font, capitals | the menus' entries, vehicle names | Science Gothic, weight 550, width 150 (a revival of Bank Gothic), in upper case as the sub-font draws a-z |
| `FO_FONT_STYLE_HEADING` | `font1`'s sub-font | money, the clock, "Mission passed", the mission titles | SA Title Cyrillic (Russian to Mongolian Cyrillic), then Rubik, weight 900, in upper case |

The fonts are in `assets/fonts/`, which every release puts in the game's folder as `fonts/`, with their licences in
`licences/`:

| Font | Source | Licence |
|---|---|---|
| Jost | [googlefonts/Jost](https://github.com/googlefonts/Jost), as Google Fonts has it (`ofl/jost/Jost[wght].ttf`) | SIL OFL 1.1 (`licences/Jost-OFL.txt`) |
| JostCyrillic | iamkovshevoy's modified Jost ([#5984](https://github.com/Almamu/sa_modern/issues/5984)): Jost 3.710 at weight 800 (no variations, no layout tables), its other glyphs and advances Jost's, with 49 characters added: Ђ Є Ѕ І Ї Ј Љ Њ Ћ Џ Ґ, Kazakh, Kyrgyz, Tajik, Uzbek and Mongolian letters, № ₴ ₸; `JostCyrillic.ttf` (given as `Jost.ttf`) | SIL OFL 1.1, Copyright 2020 The Jost Project Authors, no Reserved Font Name (`licences/JostCyrillic-OFL.txt`) |
| Science Gothic | [googlefonts/science-gothic](https://github.com/googlefonts/science-gothic) (`ofl/sciencegothic/`) | SIL OFL 1.1 (`licences/ScienceGothic-OFL.txt`) |
| Rubik | [googlefonts/rubik](https://github.com/googlefonts/rubik) (`ofl/rubik/Rubik[wght].ttf`) | SIL OFL 1.1 (`licences/Rubik-OFL.txt`) |
| Beckett | Aaron Beck of Audio Electric Systems (not on Google Fonts: a freeware file, `beckett.ttf`, under a shorter name) | Freeware: its only notice is "Created by Aaron Beck of Audio Electric Systems." (`licences/Beckett-COPYRIGHT.txt`) |
| Cloister Black | Dieter Steffmann (Typographer Mediengestaltung, 2001), [dafont](https://www.dafont.com/cloister-black.font), `CloisterBlack.ttf` byte for byte | Freeware, listed as "100% Free"; its notice is its name table's copyright line (`licences/CloisterBlack-NOTICE.txt`) |
| SA Gothic Cyrillic | traced by iamkovshevoy ([#5984](https://github.com/Almamu/sa_modern/issues/5984)) from the `font2` sheet of MSKL REMADE 1.05's `fonts.txd`, Danil "Masakovske" Masufranov's Russian localisation ([vk.com/msklocalisations](https://vk.com/msklocalisations)), some letters added or redrawn; `SAGothicCyrillic.ttf` 1.2 as given | CC BY-NC-SA 4.0, as MSKL's: not for commercial use (`licences/SAGothicCyrillic-CC-BY-NC-SA-4.0.txt`, with the licence's text) |
| SA Title Cyrillic | traced by iamkovshevoy ([#5984](https://github.com/Almamu/sa_modern/issues/5984)) from the heading sub-font of the `font1` sheet of MSKL REMADE 1.05's `fonts.txd`, Ё and the other Cyrillic put together from its letters; `SATitleCyrillic.ttf` 1.2 as given | CC BY-NC-SA 4.0, as MSKL's: not for commercial use (`licences/SATitleCyrillic-CC-BY-NC-SA-4.0.txt`, with the licence's text) |
| Pirata One | [googlefonts/pirataone](https://github.com/googlefonts/pirataone) (`ofl/pirataone/`) | SIL OFL 1.1, Reserved Font Name "Pirata" (`licences/PirataOne-OFL.txt`) |
| Yeseva One | [alexeiva/yesevaone](https://github.com/alexeiva/yesevaone) (`ofl/yesevaone/`) | SIL OFL 1.1, Reserved Font Name "Yeseva" (`licences/YesevaOne-OFL.txt`) |

The OFL files are Google Fonts' (github.com/google/fonts), byte for byte, under shorter names; the variable fonts are set
to their weight and width at run time. FreeType 2.14.3 is vendored (`thirdparty/freetype-2.14.3`,
[docs/third-party.md](third-party.md)), under the FreeType License (`licences/FreeType-FTL.txt`).

Without `fonts/` the game still runs: the characters `fonts.txd` has are drawn, the others aren't (the log says
which font is missing). A `fonts.txd` in a format the tracer can't read (a mod's) is drawn from its texture as PC drew
it.

## The code

- `src/Game/Renderer/FontGlyphs.cpp` (`CFontGlyphs`): `fonts.txd` read from the file (D3D9's DXT1, DXT3, DXT5, 8888,
  4444, 1555 and paletted textures), the tracer, the base fonts and their fitting, and the atlas: pages of 1024 x 1024
  RGBA rasters (four at most, emptied when full), a glyph rasterised at its size on the screen (rounded up to a quarter
  of a doubling) the first time it's drawn. `RwRasterCreate`, `RwRasterLock` and `RwRasterUnlock`, so D3D9, Vulkan,
  GL ES 2 and Metal all take it as any texture.
- `src/Game/Renderer/font.cpp` (`CFont`): `RenderFontBuffer` rasterises the glyphs of its buffer first, sends the pages
  written, then draws; `PrintChar` draws a glyph's quad where its ink is, at the pen and `RenderState`'s scales (a
  texel is `ScaleX` across and `ScaleY / 2` down, as PC's cells are drawn). The widths (`GetCharacterSize`,
  `GetStringWidth`) are `fonts.dat`'s for a traced glyph and the base font's fitted advance for the rest.
- `src/Game/Text/Utf8.cpp`: the text is UTF-8 in memory. `CText` converts PC's tables (a byte a character, its font's
  codes above 0x7f: `foreign_table`) to UTF-8 as it loads them; a table written as UTF-8 (`tools/gxt.py compile
  --utf8`, its header's second UInt16 `0x5538`) is taken as it is.

## A new language

Its texts in UTF-8: `tools/gxt.py decompile` a language's `.gxt` into sources, translate them, and compile them with
`--utf8` (or a file named `UTF8` in the language's folder for `gxt.py build`), as one of the five languages' file names
(`text/american.gxt`...). Every character is drawn: the ones `fonts.txd` has traced, the rest from the base fonts. The
menus' capitals-only face upper-cases what it draws (Cyrillic and Greek too).

## Checking the widths

`tools/font-metrics.py <game folder>` prints each face's measures as the game works them out: the traced cap height and
baseline, each base font's em and fitted stretch, and how far its advances are from `fonts.dat`'s widths after the fit.
`--strip out.png` draws a line of Latin, Cyrillic and Polish with both sources, to compare.
