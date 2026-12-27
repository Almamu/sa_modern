# 2026-12-27: #5984, a blackletter for the Russian letters of the zone names and titles

**Done** (font3, [docs/fonts.md](../fonts.md)):
- BANK (zone names, "Wasted", "Busted", the menus' titles) draws the Russian alphabet (А-Я, Ё, а-я, ё) from SA Gothic
  Cyrillic (`assets/fonts/SAGothicCyrillic.ttf`), a blackletter iamkovshevoy traced from the `font2` sheet of MSKL
  REMADE 1.05's `fonts.txd` (Danil "Masakovske" Masufranov's Russian localisation, whose letters were drawn after the
  game's own), with some letters added or redrawn, and offered in #5984. Its licence is CC BY-NC-SA 4.0, as MSKL's:
  `assets/licences/SAGothicCyrillic-CC-BY-NC-SA-4.0.txt` credits both and has the licence's text.
- It's BANK's second base font, after Beckett and before Cloister Black, Pirata One and Yeseva One. Yeseva One still
  draws the Cyrillic SA Gothic hasn't (Ukrainian's Ї, Є, Ґ, Serbian's Ђ...).
- `FontFileSpec::AsciiOnly` became a code point range (`First`, `Last`): Beckett's is ASCII, SA Gothic's U+0400-04FF,
  so its Latin and digits are never drawn; they only fit its em (on its H, as every base font) and its stretch (to
  `fonts.dat`'s widths). Up to five base fonts a face now.
- The release notes, release.yml's archive check and `tools/font-metrics.py` list it.

**Learned**:
- The font's Latin is traced from the same 32-texel cells as PC's, at 32 units a texel (1024 to the em): its
  advances fit `fonts.dat`'s widths exactly (`tools/font-metrics.py`: mean and largest difference 0.00 after a 1.135
  stretch), and its H's top (944 units) is its Cyrillic capitals' (median 948), so measuring its cap height on H puts
  its Cyrillic on Beckett's cap height and baseline with no special case.
- It has no hyphen or punctuation: those are ASCII, so Beckett's anyway.

**Decided** (the user's standing call): fan fonts may ship whatever their licence; this one ships with its credit and
CC BY-NC-SA 4.0's text, and the release notes say it's not for commercial use. A look change: opened as a draft for
the user to test.
