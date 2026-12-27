# 2026-12-27: #5984, Cyrillic for the mission titles, and the rest of Cyrillic for the blackletter

**Done** (font3, [docs/fonts.md](../fonts.md)), after #5986:
- HEADING (the mission titles, "Mission passed", money and the clock) draws Cyrillic from SA Title Cyrillic
  (`assets/fonts/SATitleCyrillic.ttf`), traced by iamkovshevoy from the heading sub-font of MSKL REMADE 1.05's `font1`
  sheet (Danil "Masakovske" Masufranov's Russian localisation), for U+0400-04FF, then Rubik for what it hasn't. Its
  licence is CC BY-NC-SA 4.0, as MSKL's: `assets/licences/SATitleCyrillic-CC-BY-NC-SA-4.0.txt` credits both and has
  the licence's text.
- SA Gothic Cyrillic and SA Title Cyrillic are the reporter's 1.1: on top of 1.0's Russian (unchanged, glyph for
  glyph and advance for advance), І Ї Є Ґ (Ukrainian), Ђ Ј Љ Њ Ћ Џ (Serbian), Ў (Belarusian) and Ѓ Ќ Ѕ (Macedonian),
  upper and lower case, put together from parts of their other letters. A Ukrainian or Serbian word no longer switches
  to Yeseva One (BANK) or Rubik (HEADING) in the middle.
- The release notes, release.yml's archive check, `tools/font-metrics.py` and `docs/fonts.md` list it.

**Learned**:
- SA Title Cyrillic's Latin, like SA Gothic's, is traced from PC's own cells: `tools/font-metrics.py` fits it to
  `fonts.dat` exactly (mean and largest difference 0.00) with a 1.064 stretch (the reporter's count said 1.001; the
  tool's is the game's least squares). Its em is measured on O, as HEADING's cap height is; its Cyrillic capitals are
  2% lower than its O (768 units against 783), as the sheet has them.
- HEADING upper-cases what it draws, so only the font's capitals are drawn; its lower case is the same letters anyway.
- Neither font has punctuation: HEADING's `!` stays PC's traced cell, and Beckett draws BANK's.

**Decided** (the user's standing call): fan fonts may ship whatever their licence. The reporter hadn't tried the 1.1
letters in-game and asked for native speakers to check them; the pull request asks for that.
