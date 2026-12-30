# 2026-12-30: smap5 (#6094, #6025): the towers' shadows reach the roofs whole

**Reported** (the user, after #6039): "when the player gets close to high buildings the shadows look a bit weird or bug
out; for example, going to some of the roofs close to the LS tower you can see shadows glitch out."

**Reproduced** headless (the scene hook, Vulkan and GL ES 2, High and Very High) over downtown Los Santos. A probe of the
collision (FindGroundZFor3DCoord on a 10 m grid, a hook-only aid) gave the roofs' heights: the LS tower's top is 328 m
up at (1545, -1360), its neighbours 276 m, 232 m and 162 m, the freeways and the low roofs around them 25 to 60 m. At
17:00 the sun comes from (-0.30, -0.80, 0.52), 31 degrees up, so the LS tower's shadow runs about 500 m north-north-east
over the freeways and the roofs there. Flying the camera down that shadow (10 m/s, a frame every 6th): the shadow's end
is a straight cut across the freeway, and the cut moves with the camera, so the shadow grows over the ramp as the camera
comes nearer. Up close to the towers (the 112 m and 162 m roofs next to them, at 9:00, 12:00 and 17:00) nothing was
wrong: their shadows fall whole there.

**Cause** (`ShadowMap.cpp`), two limits sized for Grove Street's palms, not for downtown's towers:
- **The depth range.** The light camera sat 300 m back along the light from the camera's own depth, with its near plane
  1 m in front of it. A point more than 300 m towards the sun was in front of the near plane and clipped. A tower's top
  300 m up and a few hundred metres towards an evening sun is there: from the freeway 330 m from the LS tower, its top
  lay about 400 m towards the light. And because the plane moves with the camera, the cut moved with it.
- **The scan.** The casters came from the sectors under the box, at the camera's height, and towards the light as far
  as an 80 m tall caster's shadow reaches (120 m at most). A 330 m tower's evening shadow is 500 m long, so the tower was
  left out, or taken in as the camera crossed that distance. The scan also never went the other way: on a rooftop the
  box's column across the light meets the street far from the camera, away from the sun, and the casters there weren't
  drawn. The blobs and stencil shadows stand down there too (`CShadowMap::Covers` tests the column), so the street lost
  every shadow.

Ruled out: the interior near-plane cut (it's behind `CGame::currArea != 0`, never on a rooftop), the near cascade (the
same scan and range as High), the receivers' grazing and cover fades (they don't change with height), and the depth's
precision (below).

**Fix:**
- `MAP_DEPTH` is 1000 m (was 300): the map's depth runs 2000 m along the light. The receivers' constants follow it
  (`RQES2ShaderBuilder.cpp`'s `SHADOW_DEPTH_RANGE`, 2000, and the grazing test's depth-over-width factor, now worked out
  from it, 15.625 where it was 4.7). The precision is still well under the biases: the 24-bit depth and the three base-255
  digits are 0.12 mm over 2000 m, and the receivers' depths are highp; High's 12 cm and Very High's 3 cm biases are in
  metres and divided by the range as before.
- The scan follows the box's column: a strip of sectors along the light's way, from where the column meets the lowest
  receivers (z = -10, at most 200 m away from the sun) to where it reaches the tallest casters' tops (z = 550, Mount
  Chiliad's, at most 700 m towards the sun). A sector is visited when its centre is within the box's corners and half a
  sector's diagonal of the strip's middle line, and each entity's sphere is still tested against the column itself
  (`InBox`), so a low caster far towards the sun, whose shadow can't reach the box, is left out as before.
- `CASTER_HEIGHT` is gone; `CASTER_REACH_MAX` is 700 m, `RECEIVER_REACH_MAX` 200 m, `CASTER_TOP_Z` 550 m and
  `RECEIVER_BOTTOM_Z` -10 m.
- The tables: `tools/vkspirv.py` and `tools/dxbc.py` again (every receiver's source changed).

**Checked:**
- The fly-down at 17:00, Vulkan High and Very High, GL ES 2 High: the LS tower's shadow lies over the ramp and the
  freeway from the first frame and doesn't move with the camera.
- Against main, the near shots are the same (Grove Street at 18:30, CJ close up at 17:00, CJ's house inside, the 162 m
  roof by the LS tower at noon; Vulkan High and Very High, GL ES 2 High and Very High). The pixels that differ are CJ's
  idle and the trees' sway, the runs' own noise (0.02 to 0.5% of the pixels). No acne, stripes or GL ES dark regions came
  back.

**Not done:**
- Performance numbers. The scan visits more sectors in the evening (a strip up to 700 m long instead of a square), but
  the casters it adds are the ones whose shadows reach the box. Not measured.
- A tower farther away than its high-detail model is streamed casts nothing, since its LOD doesn't (High's rule since
  #6039). Downtown's towers stream in well before the box's 128 m range, so it didn't show here; the far cascades asked
  for next (the coordinator's follow-up) will have the LODs cast.
