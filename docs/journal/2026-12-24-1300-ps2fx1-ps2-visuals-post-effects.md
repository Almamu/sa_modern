# 2026-12-24: PS2 Visuals, first group: the PS2's post effects and time cycle colours (ps2fx1, #5791)

The user's decisions on #5791 (2026-12-24): one **PS2 Visuals** setting like Menu Style, off by default; group by
group, each as a draft to test, starting with the post effects and the PS2 time cycle.

**Learned.**
- PS2 PAL v1.03 reads `DATA\TIMECYCP.DAT` (its `CTimeCycle::Initialise`, whatever `bPalFile` says) and keeps its post
  effect alphas as they are. PC doubles `timecyc.dat`'s. PC 1.0 ships `timecycp.dat` too, unused, and it is the PS2
  disc's file byte for byte (sha256 `34989779...`). It already has all 52 values on every line, so neither of
  `timecyc.dat`'s data bugs is in it. sa_data_files ships it unchanged; sa_data_files#27 documents where it came from.
- The PS2's effects are GS packets that draw into the frame it shows. They use the depth buffer as a scratch copy. The
  blends, read from the packets (`ALPHA_1` is (A-B)·C>>7+D; `TEX0`'s TFX gives MODULATE = texel·colour>>7):
  - **Colour filter:** the frame times col1/128 with blending off, plus the copy, sampled half a pixel over (bilinear),
    times col2/128·col2.a/128.
  - **Night vision / infrared main colour:** the frame times colour/128, opaque. Infrared adds 4 passes before that,
    each moved ±0.003 of the screen, each reading what the last left.
  - **Grain:** noise in the alpha only (`rand & mask`), blend Cd·(1+As/128).
  - **Speed blur:** `lerp(Cd, copy, 24/128)`, drawn in 20 strips.
  - **Underwater ripple:** copy·col/128·(1+32/128), opaque.
  - **CCTV:** black at 32/128.
  - **Radiosity:** 2·Cd−limit with COLCLAMP, then Cd + glow·intensity/256.
- The PS2's `STREAM.INI` has `pe_bRadiosity 1`, `pe_lightchangerate 0.0008`, `pe_lightingbasemult 0.4` and the colour
  offsets at 8, where PC's has no radiosity, 0.0005, 0.5 and 16.
- RenderWare's blend states cover all of it without shaders:
  - DESTCOLOR/SRCCOLOR multiplies the frame by up to 2.
  - ZERO/SRCCOLOR multiplies by up to 1.
  - DESTCOLOR/ONE gives the grain's 1 + noise.
  - The radiosity's subtraction comes from INVDESTCOLOR/ZERO: invert, add limit/2, invert, double.
  - The back buffer serves as the radiosity's scratch, with RwRasterRenderFast copies.
  
  So D3D9 and the ports' renderers (Vulkan, GL ES 2, Metal) run the same code.

**Done.** `[Display] PS2Visuals` and its row (Display > Graphics, last, label FED_PSV, sa_data_files#26), used at once:
`SetPS2Visuals` reads the time cycle's tables again (`CTimeCycle::LoadColourTables`, split out of `Initialise`). With it
on, PC's effects hand over to `CPostEffects::PS2*` (PostEffects.cpp's end):
- the colour filter;
- night vision, infrared and grain;
- the speed blur and CCTV;
- radiosity, also as the darkness filter's;
- in `Render`: the water's tint and offset, the rain grain's ramp at 25 steps a second, and the PS2 stream.ini values.

Each effect that reads the frame copies it again first (effect chaining). The grain's noise and the speed blur's shake
are new at most every 40 ms (the PS2's frame). Off, every path is PC's: the only shared change is the alpha scale
variable in the loader, 2.0 as before.

**Checked.**
- **PS2 references:** PCSX2 2.8.2 (Software renderer, the PAL ISO, a helper driving it through PINE) gave six frames
  of Grove Street from one camera: noon, 19:30, midnight, rain, night vision and infrared. The port's scene hook put its
  fixed camera at the PS2 camera's position and forward vector, read back from memory.
- **PS2 Visuals vs the references:**
  - Day, dusk and night are within about 10% (PS2 Visuals a little brighter). Rain matches.
  - Night vision's green is right. The ground is darker than the PS2's, and so is infrared's ground (redder here):
    both come from the world's lighting under the visions. That's the building pipeline's ambient (counted twice on
    the PS2), which is #5791's building lighting group, not this one.
- **Renderers:** Vulkan and GL ES 2 on Linux x86-64 (headless sway, scratch HOME/XDG/`GTASA_USER_DIR`, no input
  devices), D3D9 on the Windows laptop (x64, GTX 1050) and Metal on the Mac (M4 Pro) give the same frames.
- **Menu:** the row fits in both menu styles and all five languages, and toggles live.
- **Not done in this group** (#5791's other post-effect rows):
  - "PostFX: world filter around opaque pass" (`RenderPreWorldFilter` / `RenderPostWorldFilter`, called from the
    PS2's `Main.cpp` around the world's opaque pass). It writes a far-Z black quad, then draws the frame over itself
    stretched by 1 pixel of 640, Z-tested. Its offset is 0 and its padding 1, so at most the sky moves by under a
    pixel. Which pixels pass depends on the GS's Z direction for that quad, which the packets don't settle. It needs a
    mid-frame copy and a Z-tested 2D quad in all four renderers. Left for a later PR, once a PS2 frame shows it does
    anything;
  - "TimeCycle: ambient before brightness": a lighting row, not a post effect.
