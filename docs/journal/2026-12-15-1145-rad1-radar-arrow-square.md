# 2026-12-15: the radar's player arrow stays square on wide screens (rad1, #5675)

UIM-collab on #5675 (the widescreen issue), after 0.2.4: "The player icon on the radar is also stretched."

**Cause.** The HUD is laid out on PC's stretched 640 x 448 screen and drawn into the 4:3 box (or at the screen's edges
with HUD Aspect Widescreen) by CSprite2d's 2D transform, which scales x by the box's factor and y not (#5573, #5687).
Whatever PC sizes with `SCALE_HUD_X` across and `SCALE_HUD_Y` down comes out at PC's 4:3 shape, since the transform is
affine. The player's arrow (`CRadar::DrawBlips`, both its normal and its top-down camera call) is sized
`SCALE_HUD_X(RADAR_BLIP_HALF_SIZE)` both ways: square on PC's own screen at any width, but the transform narrows its x
and not its y, so it came out 0.75 as wide as high on 16:9 and 0.5625 on 21:9, and turned (it rotates before the
transform) it was a skewed diamond. The map screen's legend icons (`CRadar::DrawLegend`) are sized `HUD_MULT_X` both
ways and were narrowed the same way.

Everything else on the radar is sized X across and Y down and already kept PC's 4:3 shape: the disc, its mask, the
map tiles, the north and the sprite blips, the entity arrows, the runway sprites, the trace boxes and arrows, the
aviation square, the map screen's "you are here".

**Fix.** `CSprite2d::SquareHeight(width)`: a height as long on the screen as the width, `width * ms_fScreenXScale /
ms_fScreenYScale` (1 outside the transform, PC's). The arrow's and the legend icons' heights go through it, so they are
square on the screen at every aspect, HUD Aspect and HUD Scale, and the arrow turns as a square.

**Checked** on the x86-64 Linux port (GL ES on llvmpipe, Xvfb, scratch user and XDG folders, a short
`XDG_RUNTIME_DIR`, bwrap without input devices, `GTASA_PORT_SELECT=skip`), with the scene hook
(`port/linux/tools/scene-hook.patch`, not committed) keeping the HUD, a hook value that warps CJ into the scene's car,
and a log of the arrow's four corners as drawn (through the transform). On foot and in a car, at 1440x1080 (4:3, the
reference), 1920x1080 and 2560x1080, HUD Aspect 4:3 and Widescreen, HUD Scale 100 and 150, at headings 315, 0 and 270:

| screen | before: sides, corner | after: sides, corner |
| --- | --- | --- |
| 1440x1080 (4:3), any setting | 1.000 : 1, 90.0 deg | 1.000 : 1, 90.0 deg |
| 1920x1080 (16:9), any HUD Aspect and Scale | 0.810 : 1, 78.9 deg (bounding box 0.75 wide) | 1.000 : 1, 90.0 deg |
| 2560x1080 (21:9), any HUD Aspect and Scale | 0.667 : 1, 67.7 deg (bounding box 0.56 wide) | 1.000 : 1, 90.0 deg |

After the fix the arrow is the 4:3 screen's to the hundredth of a pixel (25.46 px a side at 100%, 38.18 at 150%, at
1080 high). The map screen's legend (Legend on, 1920x1080) was taken before and after through the pause menu: its icons
were 36 x 48 px and are 36 x 36, as at 4:3.
