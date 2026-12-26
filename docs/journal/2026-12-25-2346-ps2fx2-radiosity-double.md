# 2026-12-26: PS2 Visuals: the radiosity glow doubled the picture at high resolutions (ps2fx2, #5791)

The user, at 2560x1440 with PS2 Visuals on: "one effect is doubling what's rendered", most on far things, everywhere.

**Learned.**
- It's `CPostEffects::PS2Radiosity` (#5855). The colour filter, grain and the building pass were ruled out one at a
  time in a scratch build of the user's test build (main + #5950-#5953).
- Measured: the glow (the frame minus the frame with radiosity off) against the bright parts it comes from, by
  cross-correlation per screen region. At 2560x1440 it stood 8-21 pixels right of and below them, more the further
  from the top left corner. That's a stretch from the corner, not a shift.
- The cause: each halving drew a PS2 pixel more each way (the PS2's `(size + 1) x 16`) from the size alone, and the glow
  read the last halving back at the size alone. Scaled to the screen, that pixel stretches the glow by about 1% after two
  halvings, so it grows with the resolution (4 pixels of 2560 a pass). On the PS2 the glow is 160 pixels wide and so
  soft that its few pixels don't show; here, halved only twice from 2560, it was sharp enough to read as a second
  picture.

**Done.** Each halving is exactly half. The pixel more each way is kept, but read from two more source pixels, so the
scale stays one half.

**Decided.** A first version also halved once more per doubling of the screen over 448 lines, to make the glow as soft
as the PS2's. The user compared both at 2560x1440 against PCSX2 (same camera) and saw no appreciable difference, so
only the exact halves stay (2026-12-26).

**Checked.** Linux x86-64, Vulkan and GL ES 2, at 2560x1440 and 1440x1080, before and after. After the change the
measured offset is about 0 everywhere on the screen. The fog lamp is compared against PCSX2 (3x, the same camera). Metal
(the Mac, the same scene) before and after too.
