# 2026-12-31: gtasamf's submodule at c662414 (gtasamf#24): the PS2 map as a resource pack loads

**Done**
- `thirdparty/gtasamf` from 54c7232 to c662414, gtasamf#24 as merged. No game code changes: sa_modern's side of spec 009
  and the missing list came with #6205.
- What comes with it:
  - `CStreamingOverrides::DirectoriesDone` adds a pack's streamed IPLs that no archive has, with the same test
    `DirectoryLoaded` uses. The PS2 disc has 65 of them (`lan_stream3.ipl`...), and its LODs take their collision from
    children in them, so a PS2 pack crashed in `LoadScene` before. Now `PACK_ARCHIVES overridden=18573 added=92`.
  - `check_entry`'s file list is relative to the pack's folder (`lexically_relative`), so a symlinked pack's files no
    longer read `../../..`.
- gtasamf's quickstart D6 (the PS2 map pack) run on this build for the gtasamf session.

**Checked**
- Linux x86-64 with warnings as errors, i386, `tools/format.py --check`, `tools/check-system-calls.py`, ctest (13 of 14:
  `crash_notice` fails in this sandbox on main too, its "Open folder" case), `tools/save-roundtrip.py codec`, `codec
  --ps2` (51 blocks each) and `full` against tests/saves/full.txt (84 blocks), all the same as main's.
- D6, on the scene-hooked x86-64 build under headless sway with Vulkan (RX 5700 XT, RADV), scratch user folders, no
  input, no audio:
  - `resourcepacks/PS2 (your disc)/` (the disc's archives, `data/maps` and `GTA.DAT`): accepted, `DATA_GTA_DAT
    from=entry`, the PS2 map in play at Grove Street and Pershing Square. A save made there sees
    `gtasamf_embed_data_source("DATA\\GTA.DAT")` = 1 with the pack's id, so the save translation is on.
  - The same pack with PC's `LAn.IDE`: `PACK_REFUSED`, and the game starts with PC's map.
  - A pack above it with PC's `lae2roads.txd`: `PACK_CONFLICT winner=A PC texture`, and the road behind Grove Street
    shows PC's texture.
  - The game's files (deps/game, the scratch farm's sources and the disc's files) hash the same before and after.

**Next**
- Nothing here; the D6 results go back to the gtasamf session.
