# 2026-12-24: the save format held on every build, and no more upstream merges (mod1, #5854 phase 0)

#5854 modernises the code (a clang-format preset, C++17/20, the decompilation's forms cleaned up, clang-tidy). The
user's imperative: existing saves keep working. Phase 0 is the safety net, before any of it touches the code.

**Done.**

- **The save code mapped** ([docs/saves.md](../saves.md)): the 28 blocks, who writes each, and every structure written
  whole (`SaveDataToWorkBuffer(&x, sizeof(x))`): 26 of them, 37 with the structures they hold. The 64-bit builds
  already write PC's 32-bit forms where a structure holds pointers (`Arch64Serialize.h`, #4421: `CMatrixSerialize`,
  `CWeaponSaveStructure`, `sRadarTraceSerialize`, `CPickupSerialize`, `CRunningScriptSerialize`); only their sizes were
  asserted, and those of 20 more structures (`savegame_overlay.cpp`'s end).
- **The layouts asserted**: `src/Game/SaveLoad/SaveLayout.cpp`, written by `tools/save-layout.py` from clang's record
  layouts of the i386 port: the size and every member's offset and size of the 37 structures (741 `static_assert`s),
  compiled by every build. `--check-ms` compiles the same layouts with `-mms-bitfields -malign-double` (MSVC's x86
  rules): none differs, and MSVC's own builds hold them in CI. `CCarGenerator` and `CPedClothesDesc` have private
  members: they befriend `CSaveLayoutCheck`, whose member function holds the asserts.
- **The values written with `sizeof`**: `SAVED_SIZE(x, n)` (`GenericGameStorage.h`) at the end of each Save and Load
  function for each value it writes or reads (a count, a flag, a local, an array), at their declarations for the
  loads' bounds-checked locals: about 260, the sizes clang evaluated for each call (a scratch script placed a failing
  `static_assert` after every call and read the notes).
- **The bit-fields** (148: no compiler can check their places at compile time): `CSaveLayoutCheck::CheckBits` clears
  each in a structure of ones and checks which bits change.
- **A round trip with no game files**: `gta_sa --save-roundtrip <save> <folder>` (`SaveRoundTrip.cpp`, both mains:
  `osw_linux.cpp` and Windows' `osw.cpp`, before anything starts). Each block that needs nothing of the game is loaded
  by its own `Load` from the block's bytes and written by its own `Save`: 17 of the 28 (the empty pools made first, for
  the car generators' and others' index tests). Every one writes back the save's own bytes (STREAMING excepted: all
  `0xff` with nothing loaded). Tried and left out, each a crash: RADAR (`CRadar::Initialise` looks up its tiles in the
  TXD store, RenderWare), PEDTYPE (ped.dat's tables), IPLS, STUNTJUMPS and ENTRYEXIT (the IPLs' pools). It takes 50 ms
  a save. `tools/save-roundtrip.py codec` runs it on `tests/saves/`' three reference saves and compares each block with
  the save and with `tests/saves/roundtrip.txt`.
- **A round trip on the game's files**: the scene hook's `$GTASA_SAVE_AFTER_LOAD` saves into slot 8 right after
  `GenericLoad`, before a frame has run; `tools/save-roundtrip.py full` loads each reference save in a hooked headless
  build (bwrap, scratch folders, no input devices) and compares all 28 blocks with `tests/saves/full.txt`, the save's
  time zeroed. Main's hooked build wrote the expectations; three runs of it and the branch's hooked build gave the same
  bytes. 5 s for the three saves. A load and a save change SIMPLE_VARIABLES' times, a few SCRIPTS timers, STREAMING and
  ENTRYEXIT against the file, so `full` compares with main's build, not with the file.
- **The reference saves**, made by our own build (never a player's): a new game on Grove Street with a car, the same
  with `$GTASA_SAVE_STATE=garage,gangs,tags,stats` (the scene hook's new state: the car stored in the first
  safehouse's garage, gang strengths in every zone info, Grove Street's tags sprayed, stats, the score, an AK-47), and
  the skyline at night with stats. `tools/save-roundtrip.py generate` makes them again. 198 KB each.
- **CI**: `gates` runs the codec on every platform's build: the five Linux jobs that run (not aarch64's cross build),
  Windows x86 and x64 (MSVC), macOS arm64 and x86_64. Ubuntu's containers get `python3`.
- **The upstream policy**: CONTRIBUTING's "Upstream merges", the README and verify.yml's comment say sa_modern no
  longer merges gtasa-windows-matching (the user, 2026-12-24); what's wanted from it is ported by hand. The split's
  ours-merge (406264701) was the only merge.

**Checked.**

- The Linux i386 and x86-64 headless builds: the codec gives the same bytes on both (51 blocks of 3 saves), and
  `full` the same as main's (84 blocks).
- It bites: a padding byte added ahead of `CGangInfo::PedModelOverride` (the size unchanged, so the old size asserts
  passed) fails `SaveLayout.cpp`'s `offsetof(CGangInfo, PedModelOverride)` assert at compile time; and `CStats::Save`
  writing its int stats ahead of its float ones fails the codec on all three saves ("written back otherwise than the
  save has it", "differs from main's"). A throwaway branch with the padding change was run through `gates` too (the
  pull request has the run).
- All five clang-format presets' trees (the sample for #5854's phase 1) pass the codec: formatting doesn't move a
  saved byte.

**Learned.**

- `CFileMgr::GetTotalSize` goes through RenderWare's file interface, which isn't started that early: the round trip
  reads the save with stdio.
- The padding after the last block is whatever `GenericSave`'s work buffer held, so the last block is taken as the
  140 bytes of the five user 3D markers.
- A save can't come from a passed mission: the scene hook starts missions but can't pass them, and a save made in
  one crashes the game that loads it.

**Next.** Phase 1 (#5854): the preset (samples compared, Microsoft recommended), one mechanical commit in
`.git-blame-ignore-revs` and a CI check; the generated files (`vk_spirv_table.cpp`, `vk_win32.cpp`, `render_sets*`,
`CheatKeys.h`, `ModelIds.h`, `SaveLayout.cpp`) left out of it.
