# 2026-12-31: smapd3d, the shadow map on Direct3D 11 and 12

**Done**
- The user: "we are also missing shadows on the new renderers that we should implement". Which renderers draw
  Shadow Quality High's and Very High's shadow map (#6025, smap1-smap7, #6206):
  - **Vulkan, OpenGL (GL ES 2 on Linux, GL on WGL) and Metal:** yes. `PortShadowMapSupported` (bawines2.cpp) answers
    TRUE for every RQ backend whose window isn't a native one. Metal's map is drawn but nobody has tried it on a Mac
    yet (smap4, smap7's journals); it wasn't tried here either (the Mac is to stay headless).
  - **Direct3D 11 and 12:** no. The same function left out the backends with a native window
    (`RQBackendWantsNativeWindow`), the two Direct3D ones, "until they're tried": High and Very High drew Medium's.
    Nothing else was missing: the map is an RGBA8 render target with a depth that the receivers' own PCF reads
    (no depth texture, no comparison sampler), unit 2 and the uniforms were already in both backends, and the DXBC
    table already had every caster and receiver set (`vkspirv.py`'s `shadow_map()`). The gate is open now.
  - **Direct3D 9:** PC's own driver answers FALSE (d3d9device.c) and draws Medium's. Drawing the map there means
    casters and receivers for each of PC's own D3D9 pipelines (the building, vehicle, ped and MatFX pipelines,
    fixed function and their vertex shaders), a separate and much larger job: not done, reported.
- Direct3D 11 and 12 now time the caster passes on the GPU for the performance overlay's Detailed panel, as Vulkan
  does (#6075's timestamps around the first two caster passes of a frame); both ignored the overlay's marks.
- Checked under wine on this host's RX 5700 XT, the scene hook's Windows exe (a test-only branch built by CI's
  workflow_dispatch), each run in a headless sway with Xwayland, bwrap without input devices, audio off, scratch
  HOME, XDG folders and user folder: Direct3D 12 on wine's vkd3d, Direct3D 11 on DXVK 2.7.1, and the same exe's
  Vulkan as the reference (so the game's state is the same exe's: rand() and the CD stream differ between the
  Windows exe and the Linux port). Scenes grove, grove-1830, palms, cj-close, grove-night and interior, at Medium,
  High and Very High, 1280x720, the defaults (Smooth Gradients on). Whole-frame PSNR against Vulkan:

  | Scene | Medium D3D12 / D3D11 | High D3D12 / D3D11 | Very High D3D12 / D3D11 |
  |---|---|---|---|
  | grove | 26.4 / 26.3 | 26.3 / 26.3 | 26.3 / 26.3 |
  | grove-1830 | 28.8 / 28.8 | 28.8 / 28.8 | 28.8 / 28.8 |
  | palms | 31.0 / 31.0 | 31.2 / 31.2 | 30.9 / 31.0 |
  | cj-close | 27.6 / 27.6 | 27.7 / 27.6 | 28.4 / 27.7 |
  | grove-night | 35.8 / 35.8 | 35.9 / 35.9 | 35.8 / 35.8 |

  The map costs nothing in agreement: each level's PSNR is Medium's. Medium's own 26-36 dB is the Direct3D
  backends' difference from Vulkan under these translation layers (texture filtering and edges everywhere; two
  Vulkan runs agree at 45-48 dB, Direct3D 11 and 12 with each other at 44-70 dB); the earlier Direct3D 11 pull
  request's 36-44 dB were on the laptop's own drivers. The map's own part (each backend's High less its Medium)
  agrees with Vulkan's at 29-43 dB at High and 35-52 dB at Very High; side by side the shadows are the same, the
  differences CJ's idle and the palms' sway (the interior's CJ moves differently from run to run).
- wined3d's Direct3D 11 (the build's default under wine) runs at about a frame a second on this host here, before
  the map is drawn too (the loading took ten minutes): its shot is in the pull request if it came, else the DXVK
  ones stand for Direct3D 11.
- Memory: the map is a render target like the others, so Smooth Gradients' 16-bit targets (on by default) make it
  RGBA16 on Direct3D 11 and 12 as on Vulkan and Metal: High's 10240x4096 atlas is 320 MiB of colour and 160 MiB of
  depth (480 MiB; 320 MiB with 8-bit targets), Very High's 12288x8192 768 + 384 MiB (1152 MiB; 768 MiB with 8-bit
  targets). docs/settings.md's "about 320 MB" and "about 770 MB" are the 8-bit figures on every backend. GL ES keeps
  the map 8-bit (`TCT_RGBA_8888_DATA`); the others would need their pipelines keyed by the target's own format.
- Checks: x86-64 with warnings as errors, clang-tidy (575 units, no finding), i386, format, check-system-calls, the
  SPIR-V and DXBC tables (unchanged, identical), ctest (all but `crash_notice`'s "Open folder ran the opener", which
  fails in this sandbox; nothing here touches the crash notice).

**Decided**
- One pull request for Direct3D 11 and 12, a draft for the user to test on the laptop (a look change).
- D3D9 not done here: reported.

**Next**
- The user's run on the laptop (GTX 1050 and HD 630), High and Very High, with the overlay's shadow GPU time.
- Keeping the map 8-bit under Smooth Gradients on Vulkan, Metal and Direct3D (160 MiB less at High, 384 MiB at Very
  High), if wanted.
- Metal on the Mac, when it's free and a window may be opened there.
