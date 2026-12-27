# 2026-12-26: the PS2 asset set by content, with PC's map as a committed table (ps2img2, #5949)

**The user's decisions:**
- No setting: "it shouldn't really be a setting at all and depend entirely on what game files the project finds in its
  normal folders".
- Approved, from the plan sent before the change:
  - detection by content;
  - the map all or nothing, with a clear stop when it's half-copied;
  - a case rule for case-sensitive folders;
  - the `ps2/` fixes;
  - a narrow, documented copy;
  - PS2 Visuals kept independent;
  - the save translation following the detected mode;
  - a committed table of PC 1.0's map: names, ids, positions and draw distances, no geometry and no textures.

**Done.**
- **#5958's branch** (journal 2026-12-26-1100): the disc is recognised by the game's own `models\gta3.img`, and
  `PS2Disc` is gone.
- **`PS2Assets.cpp`, the PS2 map group.** With the PS2's gta3.img, these must be the disc's too, or the game stops at
  start-up with a message naming the files:
  - `gta_int.img`, by its directory's signature;
  - every IDE and IPL that gta.dat names in `DATA\MAPS`, except the kept ones, by SHA-1
    (`src/Game/Core/PS2DiscFiles.h`).
- **Mixed folders the other way:** with PC's gta3.img, the game stops if the disc's map files stand alone where PC's
  differ.
- **The case rule:** on a case-sensitive file system, every name in any case is a candidate, in every folder that
  matches by case. A copied `DATA\MAPS\LA` makes `LAn.IDE` and `LAN.IDE` sit side by side; the one with the disc's bytes
  is taken.
- **Kept files:**
  - seabed.ipl's `tcyc` lines are skipped with the set in use, so the disc's file and PC's give the same.
  - The other kept files that are the disc's and differ from PC's are named in the log.
- **Images and plants.dat** are read from their usual places, whichever they are.
- **Draw distances** come from `assets/data/pc-map.txt`, which the releases ship as `data/pc-map.txt`.
- **`tools/ps2-tables.py`:**
  - `pc --game` writes `assets/data/pc-map.txt` from sa_data_files' base and a PC folder's images;
  - `disc --disc` writes the SHA-1 header;
  - `--check`, run in gates, rebuilds the table from PC 1.0's text files.
  The table's building and dummy indices follow PC's LoadLevel: the next free pool slot, plus one skipped after a text
  IPL whose streamed IPLs had that kind, as `CPool::New`'s pre-increment leaves one.
- **docs/ps2-files.md:** what to copy and what not to. The README and the release's data-files.txt point to it.

**Bugs found on the way:**
- `<cstdio>` (through `<string>`) takes the port's `fopen` rename away. The PS2 files are now read through CFileMgr.
- gta.dat's lines end with spaces (LoadLine's), which broke the name lookups until they were trimmed.

**Checked:** a scratch game folder with the disc's four images and `DATA\MAPS` copied in on Linux, with case
duplicates beside PC's files, plus `PLANTS.DAT`, `ps2/` and `pc-map.txt`:
- PS2 mode is detected, the PS2 map is loaded, and 1,417 models take PC's draw distance;
- the scene matches the earlier captures;
- with one IDE left out, the game stops with the message naming it;
- the x86-64 build with warnings as errors, tidy, the null build and `ps2-tables.py --check`.

**Then, the user's report:** "on grove street some effects on the pavement disappear".
- **The effects:** they're the dark dirt patches PCSX2 draws.
- **Where they live on the PS2:** in hubst4alpha (draw last), not in a decal model of their own. Its two roucghstonebrtb meshes lie 4 cm above the ground.
- **Their texture:** black, with alpha 0–103 (at most 40%).
- **Why they vanished:** PC's `CVisibilityPlugins::RenderEntity` sets an alpha-test reference of 100 for a draw-last entity in the main map that writes depth, which drops every texel. The PS2's RenderEntity (gtasa-ps2-matching) sets none.
- **Ruled out:**
  - the decode: the triangles and colours are all there;
  - the texture: painted red, the decals draw.
- **The fix (the user's choice):** with the PS2 asset set only, the reference stays 0. With PC's assets, PS2 Visuals keeps PC's 100.
- **Checked:** Grove Street by day and by night against PCSX2: the patches now match.
