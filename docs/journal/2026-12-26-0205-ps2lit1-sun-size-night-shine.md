# 2026-12-26: PS2 Visuals: the sun's size, and the darker cars at night (ps2lit1, #5791)

Two differences the earlier PS2 Visuals groups saw against PCSX2: car bodies darker at night (#5944), and a much
larger sun glow (#5943's sun shot).

**Learned: the cars.**
- The base lighting is the same. Read through PINE and from a hooked port build, same scene (the black Stretch, 00:00):
  ambient 0.1685/0.1624/0.0996 (port 0.1683/0.1621/0.0994), directional 0.1945 (0.1943), `m_lightingFromCollision`
  0.0667 in both, `m_EnvMapLightingMult` 0.1953 (0.1950), the specular light's camera-space direction the same.
- The Stretch's DFF materials, surface properties, env coefficients and the env and spec-dot textures are byte-identical
  on PS2 and PC. A white Stretch's shading matches PCSX2; with #5944's shine passes off, so does the black one.
- The difference is the shine passes at night. Their colours are 1, 2 and 3 of 128 there. The GS's integer maths
  (MODULATE `(Ct x Cf) >> 7`, the FIX 127 blend `>> 7`) gives 0, at most 2 and at most 4, and the PS2's 16-bit display
  (PCSX2's sky only has red steps of 8; most body pixels are exactly 0) drops what's left. A scratch shader emulating
  the integer maths matched PCSX2 for the env passes at night and for all passes at noon. Precision and colour depth:
  a hardware limitation, nothing ported (the user, 2026-12-26).

**Learned: the sun.**
- `CCoronas::DoSunAndMoon` puts the sun at 0.95 x the far clip with world-sized core and halo sprites, so its size on
  screen goes with 1 / far clip.
- The PS2's `LEVELDES/SEABED.IPL` has eight time cycle boxes PC's lacks (every other tcyc line is the same), one over
  all of Los Santos at far clip 450. At 18:00 in Grove Street its far clip is 450 (PINE) and the port's 800, so its sun
  is 1.78 times bigger on screen. Forcing the sun to 450 m in a scratch build matched PCSX2's disc.
- The moon is at a fixed 100 m offset, not the far clip, so it isn't affected.
- Neither Draw Distance, Draw Distance To Fog nor Draw Beyond Far Clip changes the far clip the sun reads:
  `CDraw::GetFarClipZ` is set in the camera's update from the far plane Main.cpp restores after the beyond-the-fog
  pass. Logged 800 = the time cycle's 800 with Draw Distance 4 / to-fog on / beyond on, and with 1 / off / off.

**Done.** Under PS2 Visuals the sun stays where it is and its core and halo are scaled by the far clip over the far
clip the PS2 would have there (the user's choice: "make the sun bigger based on the draw distance so it stays the
right size at the right place"). `CTimeCycle::CalcColoursForPoint` works the PS2's far clip out from PC's boxes plus a
table of the PS2's eight, the way it picks and applies the two strongest, and keeps the ratio
(`m_fPS2FarClipRatio`). The flares are screen-sized and unchanged.

**Checked.** Linux x86-64, Vulkan, 1440x1080, at 18:00 from the same camera as PCSX2 (Vulkan, 3x): the saturated
disc's radius goes from about 150 px to about 280 px (PCSX2 about 250). With PS2 Visuals off the sun is unchanged.
The halo still fades behind the near palm.
