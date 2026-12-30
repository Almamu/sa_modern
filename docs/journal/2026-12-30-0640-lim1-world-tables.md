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

**Checked.**
- Headless pixel compare against main on the usual scenes.
- Stress: a scratch data copy (never deps/game) with 60 more water quads, an IPL with 300 occluders, 200 cull zones and
  40 timecyc boxes, carmods.dat with 33 more links and class 0's wheels twice, and a car group and a ped group 30
  members longer, all in the south-west corner out at sea.
