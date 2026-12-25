# 2026-12-25: PS2 Visuals: the radiosity glow's pale square beside bright lamps (ps2fx2, #5791)

The user saw a pale, see-through square up and to the right of a street lamp's head with PS2 Visuals on, in #5943's
1:1 frames, and not in PC's or the real PS2's.

**Learned.**
- It's #5855's, not #5943's: main (no #5943) shows it too, and it stays with each of #5943's corona changes turned
  off one at a time in a scratch build. It goes with `CPostEffects::PS2Radiosity` off.
- The cause is the halvings' start, `m_RadiosityFilterUCorrection` / `VCorrection`'s 2 PS2 pixels (the PS2's UV
  `2 x 16 + 8`). On the PS2 that makes up for its GS halving the buffer in place, reading what it writes. The port
  halves from a copy, so the 2 pixels (scaled to the screen) only moved the downsampled bright part away from the lamp,
  compounded over the two passes. Upscaled, the lamp's two or three texels came back as a pale square beside it.
- With the halvings started at the pixel centres (0.5), the glow sits round the lamp as in PCSX2 (Vulkan renderer at
  3x, the same camera).

**Done.** `PS2Radiosity` starts each halving at 0.5. PC's own radiosity, which keeps the correction, is untouched.

**Checked.** Linux x86-64, Vulkan and GL ES 2, 1440x1080, the street lamp at clear and foggy midnight from the PCSX2
camera, before and after. The Mac was unreachable (ssh timed out), so Metal isn't checked yet; the change is the
same RenderWare 2D quads as the other renderers.
