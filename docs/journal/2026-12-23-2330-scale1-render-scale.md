# 2026-12-23: Render Scale: the 3D scene at 0.5x to 4x, the HUD at the screen's size (scale1, #5816)

The user's request: "another thing that we might want to look into is resolution scaling, maybe we can go from 0.5 to
4?". Draft for the user to test first (it changes the picture and the menu).

**Before.** Every renderer drew the frame at the video mode's size: the 3D scene, its post effects and the HUD alike.
The only supersampling was the Antialiasing setting's multisampling (and FXAA).

**Done.** Display > Graphics' **Render Scale** row (`FED_RSC`, sa_data_files#21), sa.ini's `[Display] RenderScale`,
0.5 to 4 in steps of 0.25 (shown in percent), 1 the default; `$GTASA_PORT_RENDER_SCALE` for tests.

- Idle calls `PortRenderScaleBeginScene` before the frame's clear and `PortRenderScaleEndScene` after the motion blur,
  before `Render2dStuff`; the renderers define them (RWMBR's `bawines2.cpp` queues `rqSceneBegin`/`rqSceneEnd`, D3D9's
  `d3d9device.c`; the Windows exes dispatch them as their other renderer-set functions; the headless build's null
  device has empty ones). The scene and its post effects go into a scene back buffer of the scale times the video
  mode's size; the end filters it into the video mode's back buffer (`glue/scale_glsl.h`: an area-weighted box above 1,
  exact for non-whole factors; bilinear below; D3D9's the same as ps_3_0 bytecode, compiled with the Windows 10 SDK's
  fxc on the laptop), clears its depth and stencil, and the HUD, menus and text are drawn at the screen's size.
- The game's numbers stay the screen's: the backends scale viewports, scissors, 2D vertices (D3D9), the camera's copies
  and pixel reads to the target, and remake a render target the scene is copied into (the post effects' front buffer)
  at the scale, so the colour filter keeps the scene's resolution.
- Vulkan and Metal swap the back buffer's images with the scene's; GL swaps its renderbuffers on the same framebuffer
  name; D3D9 swaps RenderWare's render surface and depth. The scene keeps Smooth Gradients' format and the
  Antialiasing samples; what doesn't fit (the largest image side, half the video memory where the API tells it) drops
  samples first, then the scale, said in the log. The SPIR-V table and the renderer sets were written again.

**Checked.** The Linux port x86-64 on the RX 5700 XT (Vulkan and GL at 0.5, 1, 1.5, 2, 4, headless sway, the scene
hook's Grove Street with its HUD; the menu's row in the PlayStation 2 style), the Windows x86 exe built on the laptop
(D3D9 at 0.5, 1, 2, 4; GL and Vulkan at 2, Vulkan at 1; GTX 1050), the Mac (Metal at 0.5, 1, 2; M4 Pro). Frame rates and
video memory are in [linux-port.md](../linux-port.md#render-scale).

**Left out.** No sharpening pass for scales below 1. GL on Mesa's ES context has no memory query, so it has no memory
limit there (4x with 4 samples at 2560x1440 used 7 of 8 GB). The pipelines for a scene whose samples were stepped down
are made at its first frames (Vulkan leaves those draws out for a frame or two). The Metal windowed runs on the Mac
showed a ghosted second copy of the frame from the colour filter at every scale, 1 included (so not this change's):
noted on the pull request.
