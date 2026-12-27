# 2026-12-27: the line-crossing count is cleared for each model (ps2ped1, #5791)

**The bug:** `CCollision::ProcessLineOfSight` counts the faces a line crosses in `ms_iProcessLineNumCrossings`, and
`CWorld::ProcessLineOfSight` adds that count to its own for each model hit. PC never cleared the collision count, so
from the first line of the session it grew without end, and each model hit added the running total. The world's count
is read by `CPedGeometryAnalyser::ComputeBuildingHitPoints`, whose parity `ComputeClearTarget` uses to tell whether a
ped's seek target is inside a building (odd: the target is moved back towards the ped). With PC's running total the
parity was random whenever the line hit a building. `ComputeClearTarget` serves the XY-offset, radius/angle-offset,
driving and fixed-position seek calculators (`TaskSeekEntity.cpp`).

**Sources:** the PS2 clears the count on entry, after the null collision check (gtasa-ps2-matching
`Game/Collision/Collision.cpp`, `ProcessLineOfSight`). Android doesn't clear it, and neither SilentPatch nor the
GTA_FIXES list (#5007) has the fix.

**Done:** `ms_iProcessLineNumCrossings = 0` at the top of `CCollision::ProcessLineOfSight`, where the PS2 has it. It
applies for everyone, not under PS2 Visuals: a PC bug (the user, 2026-12-24).

**Checked:** headless x86-64 Vulkan with the scene hook, scratch user folder, the user's save copied read only, the
player put on Grove Street (2495, -1670). A test block (not committed) counted 36 lines of 30 m round him every 250
frames, and a switch in the same build left the count uncleared.
- Without the fix: 4532, 7769, 13400, 21352, 31255 for the same line, five samples apart. Three peds' seek targets
  were tested against counts of about 590,000.
- With it: 1 1 3 2 1 1 1 0 1 1 2 1 ... every time.
- Peds wandered, chatted and sought their targets normally over 90-150 s runs, in both CJ's house (area 3) and on
  Grove Street. There was no visible change in those runs: the difference only shows when a ped seeks a point across
  a building's wall.

**Rows settled with it** (#5791's CJ and peds rows, nothing ported, on the code; the reasons are in the issue): the clothes
compositing (palette limit: hardware), the tattoo alpha (#5949's decoder already scales the PS2's alpha), the player
clump pipeline (the same skinned pipe #5951 settled), the office RNG (the PS2's newlib rand() gives other numbers for
the same seed anyway), the ped DONTDELETE (PC's and Android's form is right; the PS2's writes index -1), and the walk
speed term (each divisor fits its own seed range: 0.8-1.2 on both).
