# 2026-12-24: #5865, the text traced from fonts.txd, with OFL base fonts for every other character

**Done** (font1, [docs/fonts.md](../fonts.md)):
- Every glyph is rasterised at the size it's drawn into atlas pages of our own (`CFontGlyphs`,
  `src/Game/Renderer/FontGlyphs.cpp`), on RenderWare rasters, so D3D9, Vulkan, GL ES 2 and Metal take them as any
  texture. A character `fonts.txd` has is its cell of the player's own file, traced at run time (cubic upscale, cut
  at half the glyphs' solid alpha, DXT3's specks dropped), with `fonts.dat`'s width: PC's look and layout, sharp.
  Any other is the face's OFL base font through FreeType 2.14.3 (vendored, TrueType only), scaled to the traced cap
  height and fitted to `fonts.dat`'s widths: Jost 800 (subtitles), Science Gothic 550/150 (menus), Rubik 900
  (HEADING), Pirata One and Yeseva One (the blackletter's Latin and Cyrillic).
- The text is UTF-8 in memory: `CText` converts PC's tables as it loads them; `tools/gxt.py compile --utf8` writes a
  table CText takes as it is (header `4, 0x5538`). A Russian `american.gxt` draws in every face.
- Saves name their GXT key (`m_MissionName`: the key, its terminator, `GXTKEY` at 80); the list shows its text, or an
  old save's own text ([docs/saves.md](../saves.md)). The codec round trip checks both.
- `tools/font-metrics.py` prints each face's measures and draws both sources side by side.

**Learned**:
- font1's glyphs are 13/15 opaque (alpha 221), font2's fully: PC's subtitles, help box and HUD digits are a little
  see-through. The traced glyphs and their base fonts keep that (`FontTexture::Peak`), or the HUD's clock came out
  brighter than PC's.
- The HEADING sub-font maps a-z and A-Z to the same glyphs, and its `!` to the replacement space, which PC draws from
  the texture's cell 0: font1's cell 0 is an exclamation mark. (Corrected: this entry first said PC's "Mission passed!"
  has no "!"; fcap1's captures showed it has, and the draft lost it until it drew cell 0 too.)
- Later on the draft: the edge as one dilated outline (uniform at 4K, where PC's 8 offset copies weren't), and font1's
  and the capitals' cells traced from a [1 2 1] blur, cut at 47%, as their DXT3 contours were wavy at 4K.
- Pricedown is Typodermic's: its free licence forbids embedding. No OFL blackletter has Cyrillic.

**Decided** (the user): vector text always, no setting; the traced glyphs for what `fonts.txd` has, the closest OFL
font behind them; saves name their key; Pricedown stays out. A draft PR for the user to test the look.

**Next**: the user's look test; a Cyrillic blackletter for the gothic face if one turns up (Abibas, DreiFraktur's
Cyrillic); Greek has no base font in three faces yet.
