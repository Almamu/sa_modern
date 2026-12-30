# 2026-12-30: cast2, the camera's nearby peds through GetNearbyPed (#6074)

**Done.** #6128 added `CPedIntelligence::GetNearbyPed` but left Camera.cpp's three uses of the ped scanner's array
alone, because #6118 (Core) was still open. Those are the arrest camera's searches for the cop arresting the
player: two in `CCam::ProcessArrestCamOne` and one in `CCamera::CamControl`'s choice of camera mode.

Each loop now takes `pIntelligence->GetNearbyPed(i)` as the `CPed *` it is. Before, it read the entry as a
`CEntity *`, tested it, and cast it to a second, `CPed *`, local. Three casts go, and with them the second local
in each loop.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over Camera.cpp, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless
pixel compare against main, through the no-audio wrapper.
