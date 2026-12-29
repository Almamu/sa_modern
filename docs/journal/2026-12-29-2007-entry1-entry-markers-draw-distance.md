# 2026-12-29: entry1 (#6067): the doors' entry markers follow Draw Distance

**Done.** The user reported that the markers over enterable houses don't reach further with a higher Draw Distance, so
during burglary it's hard to tell which houses can be entered. These are the entry exits' yellow cones, placed by
`CEntryExitManager::Update` (Android's code is the same). It placed them only within `ENTRYEXIT_MARKER_RANGE` (40 m,
in 2D) of the camera, out of a 60 m square searched 30 m ahead of it, whatever the setting. The burglary houses take
the same path: `EnableBurglaryHouses` only sets their `EEFLAG_ENABLED`. Above PC's 1.8 both distances now scale with
the setting over 1.8, `CRenderer::GetLightRangeScale` (#5777's scale for the map's lights: 2.22 at 4.0, 89 m). At 1.8
and below the code computes exactly PC's numbers. A cone past 40 m grows from nothing at the edge to full size over
the last 15 m (less where the range ends sooner, so it's always full at 40 m). At most 16 of them are placed in a
frame.

**Learned.**
- A cone's alpha isn't used: `C3dMarker::Render` sets 255 for cones and arrows, and `PlaceMarkerCone` replaces the
  caller's alpha. So the fade-in has to be done with size.
- `C3dMarkers` has 32 slots for every marker. When they're full, a nearer cone or arrow takes the slot of the farthest
  one beyond it (`PlaceMarker`, by distance from the player). So many far door cones could push out a mission's arrow
  further away. The cap of 16 keeps that from happening.
- `MARKER3D_RENDER_RANGE` (150 m from the player) is past 89 m, so nothing else cuts them.
- Burglary houses with `EEFLAG_RANDOMLY_CLOSED` (all of SF's) are closed half the time: `AddOne` sets their hours to
  0-0 on a coin toss at load. The evidence's scratch hook opens them all, so both builds show the same doors.
  Otherwise the shots differ for reasons that have nothing to do with the change.

**Decided.** No new setting: following Draw Distance is the expected behaviour, as for the lights.

**Checked.** Ran the x86 Linux port with the scene hook on Xvfb, sa.ini set to `DrawDistance=4` and `DrawDistanceToFog=1`. Scene: Bayside's four burglary houses at 23:00, with the camera at two spots on the street. Before: only the doors within 40 m have cones. After: the doors at 42 m and 67 m have them too. The house at 84 m is just past the full-size distance, so its cone is small, and a tree hides it. The images are in the wiki's `images/6067/`.
