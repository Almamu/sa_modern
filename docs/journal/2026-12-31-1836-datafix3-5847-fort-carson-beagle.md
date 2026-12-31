# 2026-12-31: #5847, Fort Carson's Beagle generator becomes a Mountain Bike: a fix in the map fixes pack (datafix3)

**Done**
- sa_data_files: "base, then fix" on gta3.img's binary IPL `countn2_stream1.ipl`, in the map fixes pack (on #6226's
  packs, sa_data_files#45).
  - The base commit adds PC 1.0's entry, held to `archives.sha256`.
  - The fix changes car generator 25's model from 511 (Beagle) to 510 (Mountain Bike). It's one int32 at the
    record's +16 (the entry's byte 15492). `tools/binipl.py dump` shows the one record.
- The maintainer declined a code override on 2026-12-24. This is the data fix the issue's "Left for later" asked
  for.
- `datafiles/sources` pinned to it.

**Learned**
- A streamed IPL's car generators aren't in the save: `CTheCarGenerators::Save` keeps only level 0's (the text
  IPLs' and the script's), and a streamed IPL's are made again from it each time it streams in (their level is its
  slot). So saves made before get the bike too. My Phase 1 report had this wrong.
- With the player about 145 units east (inside the generator's 160-unit range) and the camera on the yard, the
  scene-hooked new game makes the generator's vehicle within 300 frames. Before the fix it's the Beagle, its wings
  through the house. After it, a Mountain Bike stands in the yard.

**Checked** (Linux x86-64, the scene-hooked build, headless sway with Vulkan on the RX 5700 XT; scratch HOME, XDG
and GTASA_USER_DIR, no input, no audio, the game read-only through a symlink farm; the packs as `--stage` gives them
in the run's user folder):
- `PACK_SERVED key="name|countn2_stream1.ipl" kind=archive`.
- The before/after frames (the PR has them).
- `data-files.py --check`: `matches`.
