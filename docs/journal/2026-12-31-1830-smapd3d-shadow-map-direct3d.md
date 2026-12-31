# 2026-12-31: smapd3d, the shadow map on Direct3D 11 and 12 (#6223)

**Done**
- The user: "we are also missing shadows on the new renderers that we should implement". Which renderers draw
  Shadow Quality High's and Very High's shadow map (#6025, smap1-smap7, #6206):
  - **Vulkan, OpenGL (GL ES 2 on Linux, GL on WGL) and Metal:** yes. `PortShadowMapSupported` (bawines2.cpp) answered
    TRUE for every RQ backend whose window isn't a native one. Metal's map is drawn but nobody has tried it on a Mac
    yet (smap4's and smap7's journals say so); it wasn't tried here either (the Mac is to stay headless).
  - **Direct3D 11 and 12:** no. The same function left out the backends with a native window
    (`RQBackendWantsNativeWindow`), the two Direct3D ones, "until they're tried": High and Very High drew Medium's.
    Nothing else was missing. The map is an RGBA render target with a depth, and the receivers read it with their own
    PCF, so no depth texture or comparison sampler is needed. Unit 2 and the uniforms were already in both backends,
    and the DXBC table already had every caster and receiver set (`vkspirv.py`'s `shadow_map()`). The gate is open now.
  - **Direct3D 9:** PC's own driver answers FALSE (d3d9device.c) and draws Medium's. Drawing the map there means
    casters and receivers for each of PC's own D3D9 pipelines (the building, vehicle, ped and MatFX pipelines,
    fixed function and their vertex shaders), a separate and much larger job: not done, reported.
- **Direct3D 11's samplers** were anisotropic only on trilinear-mipmapped textures; Vulkan's and Direct3D 12's are on
  every texture where the device has it. So the map (a render target without mips, read at grazing angles) was read
  without it, and on the GTX 1050 Direct3D 11's shadow edges fell apart from Vulkan's (whole-frame PSNR against Vulkan
  dropped from 38-52 dB without the map to 32-38 dB with it). Direct3D 11 now does as the others: 39-50 dB with the
  map. (DXVK's output didn't change: it's the same either way there.)
- Direct3D 11 and 12 now time the caster passes on the GPU for the performance overlay's Detailed panel, as Vulkan
  does (#6075's timestamps around the first two caster passes of a frame); both ignored the overlay's marks.
- **How it was checked:** the scene hook's Windows x64 exe (test-only branch `smapd3d-hook`, built by CI's
  workflow_dispatch), compared with the same exe's Vulkan (the Windows exe and the Linux port differ in rand() and
  the CD stream, so the Linux port isn't the reference). The "no map" shots are High with `$GTASA_PORT_SHADOWMAP=0`,
  which is what main draws on Direct3D at High.
  - **The laptop** (the coordinator freed it; `tools/bench.py shots --ssh`, 1920x1080, defaults, Smooth Gradients
    on). Whole-frame PSNR against Vulkan, Direct3D 12 / Direct3D 11 (with the sampler change):

    | Scene | No map | High | Very High |
    |---|---|---|---|
    | grove | 44.8 / 48.7 | 47.0 / 49.5 | 42.1 / 43.2 |
    | palms | 54.3 / 52.1 | 50.1 / 50.1 | 51.9 / 53.8 |
    | cj-close | 34.7 / 37.7 | 38.1 / 39.0 | 35.3 / 35.3 |

    On the GTX 1050. The map agrees with Vulkan as well as the rest of the frame does; the differences are CJ's idle
    and the palms' sway. The HD 630: Direct3D 12 against Vulkan at High, 45.5 dB (grove).
  - **Frame times** on the GTX 1050, grove, 1920x1080, no frame limit or vertical sync (`bench.py run`, two runs each
    after a warm one, median ms): Medium / High / Very High: Direct3D 12 4.3 / 10.9 / 19.3, Direct3D 11 5.9 / 11.5 /
    22.6, Vulkan 4.2 / 10.4 / 18.8. The map costs Direct3D what it costs Vulkan, within 0.5 ms at High.
  - **Under wine** on this host's RX 5700 XT, before the laptop was free: Direct3D 12 on vkd3d, Direct3D 11 on DXVK
    2.7.1, each run in a headless sway with Xwayland, bwrap without input devices, audio off, scratch HOME, XDG
    folders and user folder, at 1280x720. The translation layers put Direct3D 28-32 dB from Vulkan without the map,
    and 26-31 dB with it (two Vulkan runs agree at 45-48 dB, Direct3D 11 and 12 with each other at 44-70 dB). The
    shadows look the same side by side. wined3d's Direct3D 11 ran at about a frame a second here, before the map is
    drawn too, and gave no shot in 50 minutes, so DXVK stood in for it.
- **A trap in the measuring:** `bench.py`'s `--settings default` sa.ini has no `ParticleQuality` key, so the game
  reads `ShadowQuality` on the old scale (#6026): 4 is Very High there, not Medium. The first rounds' "Medium" were
  Very High; the tables above use the fallback (no map) instead, and the bench sets `ParticleQuality=2`.
- **Memory:** the map is a render target like the others, so Smooth Gradients' 16-bit targets (on by default) make it
  RGBA16 on Direct3D 11 and 12 as on Vulkan and Metal. High's 10240x4096 atlas is 320 MiB of colour and 160 MiB of
  depth, 480 MiB (320 MiB with 8-bit targets). Very High's 12288x8192 is 768 + 384 MiB, 1152 MiB (768 MiB with 8-bit
  targets). docs/settings.md's "about 320 MB" and "about 770 MB" were the 8-bit figures, on every backend: it now
  gives both. GL ES keeps the map 8-bit (`TCT_RGBA_8888_DATA`); the others would need their pipelines keyed by the
  target's own format.
- Checks: x86-64 with warnings as errors, clang-tidy (575 units, no finding), i386, format, check-system-calls, the
  SPIR-V and DXBC tables (unchanged, identical), ctest (all but `crash_notice`'s "Open folder ran the opener", which
  fails in this sandbox; nothing here touches the crash notice).

**Decided**
- One pull request for Direct3D 11 and 12, a draft for the user to test (a look change).
- D3D9 not done here: reported.

**Next**
- The user's own test on the laptop.
- Keeping the map 8-bit under Smooth Gradients on Vulkan, Metal and Direct3D (160 MiB less at High, 384 MiB less at
  Very High), if wanted.
- Metal on the Mac, when it's free and a window may be opened there.
