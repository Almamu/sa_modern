# 2026-12-30: water, occluders, timecyc boxes, cull zones, car mods and car/ped groups sized by the data (lim1, #6064 part 3)

**Done.** The last part of #6064. Each table keeps PC's size as its first size and grows as its file needs. It stops,
with a log line, only where an index stored elsewhere can't reach further:
- **Water** (water.dat: 6 triangles, 301 quads, 1021 vertices, and the blocks' list of 700) is in vectors, where PC wrote
  past its arrays. The vertex index is an Int16, and the quads, triangles and the list's places use the 14 bits of
  `QUADSTRIS_INDEX_MASK`; a polygon past those is left out.
- **Occluders** (1000 and 40 interior) are vectors up to the Int16 lists' reach. PC left out what didn't fit. PC's
  own IPLs have 1012 occl lines, interior ones included; an occluder only hides what's behind it.
- **Timecyc boxes** (32) are a vector. PC's `AddOne` wrote past it.
- **Cull zones** (attribute 1300, tunnel 40, mirror 72) are vectors. PC's Add functions wrote past them.
- **Car mods:**
  - The linked upgrades (30 pairs) and each wheel class's list (15) are vectors.
  - A wheel class outside 0-3 is left out.
  - A vehicle's upgrades past its `VEH_UPGRADE_MAX` (16 from the file, plus the hydraulics and the stereo) are left
    out. PC's longest line has exactly 16.
  - A name that isn't a loaded model is left out. PC used a null model.
- **Car and ped groups:**
  - Members can number up to 64 (PC's 23 and 21), and a line past `NUM_PED_GROUPS` / `NUM_CAR_GROUPS` is left out (PC
    wrote past the tables).
  - The gang cars' pick (`CCarCtrl`) and the gang members' load cycle (`CStreaming`) go over PC's 23 and 21 slots, or
    over the largest group's count where that's more (`CPopulation::GetCarGroupSlots`, `GetPedGroupSlots`). So PC's
    files give PC's random draws and PC's cycle.

None of these is saved.

**Learned.** PC's own data, counted by a scratch hook in each loader:
- water.dat fills PC's water arrays exactly: 301 quads and 1021 vertices;
- 995 occluders (of 1000);
- cull zones 1180 (of 1300), tunnel 36 (of 40) and mirror 65 (of 72);
- 8 timecyc boxes (of 32);
- 23 car mod links.

PC's pedgrp.dat has comment lines after its 57th group. The bound is only checked on a line that names a group (the
first version of this change logged a false "more than 57 groups").

**Checked.**
- Headless pixel compare against main (x86 port, Xvfb, llvmpipe, scene hook) on grove-noon, underwater, car-close and
  skyline: |A-B| 0.6, 3.9 (moving water), 1.0 and 1.1 (tree sway), within main's own run-to-run noise.
- Stress: a scratch copy of the game's folder (symlinks, never deps/game) with 60 more water quads, an IPL with 300
  occluders, 200 cull zones and 40 timecyc boxes, carmods.dat with 33 more links and class 0's wheels twice, and a car
  group and a ped group 30 members longer, all in the south-west corner out at sea.
  - Main counted 1053 links in carmods.dat's 56 (its table of 30 written past), wrote the cull zones and timecyc boxes
    past their tables, left 300 occluders out, and stopped loading with a stack overrun.
  - Here it loaded and the scene played: 1295 occluders, 1380 cull zones, 48 timecyc boxes, 361 water quads and 1143
    vertices, 56 links, 30 wheels in class 0, 51 cars and 35 peds in the longer groups, and no warnings.
