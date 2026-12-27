# 2026-12-27: the pad glyphs take no texture slot; save-roundtrip full checks the folder's files (save1, #5974, #5973)

**Done.**
- **#5974:** `CPadGlyphs::Initialise` reads `models/padbtns.txd` into an `RwTexDictionary` of its own
  (`RwTexDictionaryGtaStreamRead`, as `CTxdStore::LoadTxd` does), not into a `CTxdStore` slot. `Shutdown` destroys it
  after the sprites are let go. A save's STREAMING block is PC 1.0's again, byte for byte.
- **#5973:** `tools/save-roundtrip.py full` first compares the game folder's data files with
  `tools/data-files.py --stage`'s, and its scripts with `build/scm`'s when they've been built. It warns about each one
  that differs, since the expectations are written with the release's files.
- docs/saves.md: STREAMING's numbering, and the files `full` expects.

**Learned.**
- **Why padbtns' slot moved the saves:** `CTxdStore::AddTxdSlot` hands out slots in turn. padbtns' slot, taken with
  the fonts' at start-up, was slot 12, so every later dictionary was one higher. Main's re-saves of the three reference
  saves differ from a build without that slot in 93 to 107 STREAMING bytes, all TXD flags one place on.
- **A slot at the pool's end wouldn't have been enough.** `CStreaming::Init2` marks every slot that has a dictionary
  as loaded. So a slot of ours anywhere writes its flags where PC 1.0 writes 0xff for an empty slot. With no slot,
  the save is exactly what a build without padbtns.txd writes. Nothing else used the slot: the fonts, the HUD, the
  PS2 menu's diagrams and the ports' code all go through `CPadGlyphs`.
- **ENTRYEXIT (#5973) wasn't stale.** tp2p1's folder (`tp2p1-run/game-main`) had PC 1.0's data files, not the
  release's. With PC 1.0's `gen_intb.ipl`, VGHSM2's flag differs (#5900, sa_data_files#28). On a folder staged as the
  quickstart says (sa_data_files 70c6bc6, the scripts compiled from sa_scm_sources a74b952, `assets/`), main's build
  matches `tests/saves/full.txt` in every block but STREAMING, and STREAMING matches too without padbtns.txd. With
  this fix, `full --write` writes the same full.txt, so it's unchanged.
- **The PS2 asset set:** texture dictionaries have no PC equal there (`SaveTranslation::Resource` gives -1), so
  STREAMING was already free of the slot. The record kept padbtns' own flags, though, and the other dictionaries'
  flags by the running game's numbers. With the fix the record is one entry shorter and those numbers are one lower:
  a save made with the PS2's files by a build from #5965 to this one has its kept dictionary flags one place on.
  That's minor, as in PC mode.

**Checked** (x86-64 headless null builds with the scene hook: main fa9e5b1c0 and this branch; scratch HOME, XDG and
GTASA_USER_DIR, bwrap with no /dev/input or /run/udev):
- **`codec` and `codec --ps2`:** 51 blocks of 3 saves, main's.
- **`full`, PC folder with the release's files and padbtns.txd:**
  - main: STREAMING differs for all three saves;
  - this branch: all 84 blocks match full.txt.
- **`full`, the same folder without padbtns.txd (what main wrote before #5634):** main matches every block. Its
  re-saves and this branch's re-saves with padbtns.txd differ only in the save's time (SIMPLE_VARIABLES' `m_SaveTime`)
  and the checksum. No other byte differs, not even the script timers.
- **`full`, PS2 folder (the disc's images and maps, the release's files):**
  - main and this branch: every block main's but STREAMING, as before;
  - their re-saves: the same blocks but the time, the record as above;
  - this branch's saves loaded again in PS2 mode: STREAMING the same, the record whole (963, 981 and 945 bytes);
    SIMPLE_VARIABLES' time and SCRIPTS' timers differ, as they always do.
- **`full`, PC 1.0's data files:** ENTRYEXIT differs, and the new warnings name the five files.

**Next.**
- `full` in CI: proposed to the user, not added. GitHub's runners can't have the game's files. See the pull request.
