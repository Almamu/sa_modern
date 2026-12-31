# 2026-12-31: #5763, four plants 300 m up south of Flint County: a fix in the map fixes pack (datafix2)

**Done**
- sa_data_files: "base, then fix" on gta3.img's binary IPL `countryw_stream5.ipl`, in the map fixes pack (on #6226's
  packs, sa_data_files#45).
  - The base commit adds PC 1.0's entry. Its sha256 is `archives.sha256`'s.
  - The fix sets the z of instances 10, 12, 16 and 17 (genVEG_bushy, genVEG_tallgrass07, genVEG_bush09,
    genVEG_tallgrass10) from 329.8-330.5 to the ground under each: 31.17, 35.32, 35.46, 29.80. The heights come from
    the ray cast through `countryw_5.col` in the issue's analysis.
  - `tools/binipl.py dump` shows those four records changed and nothing else.
- `datafiles/sources` pinned to it.

**Checked** (Linux x86-64, the scene-hooked build, headless sway with Vulkan on the RX 5700 XT; scratch HOME, XDG
and GTASA_USER_DIR, no input, no audio, the game read-only through a symlink farm; the packs as `--stage` gives them
in the run's user folder):
- `PACK_ARCHIVES: overridden=1`, then `PACK_SERVED key="name|countryw_stream5.ipl" kind=archive`.
- At the spot (about -615, -2435), the camera at z 337 shows the plants floating in the sky before the fix, and
  nothing there after. From the ground, they stand on the path after.
- `data-files.py --check`: `matches`. `--fixes` lists the fix, and `--diff` shows the four records.

**Next**
- #5847 (the same kind), then #5731.
