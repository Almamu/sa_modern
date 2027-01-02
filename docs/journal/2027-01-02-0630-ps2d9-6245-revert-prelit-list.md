# 2027-01-02: #6245, black buildings on D3D9 with the PS2 pack; #6001's prelit-only list removed

**The report.** With the PS2 disc's files as a resource pack (#5949), parts of the world draw nearly black on Direct3D
9: the church walls and the rail bridge near the tracks, alley walls by Grove Street, the lower parts of distant
buildings. The maintainer reproduced it on the Windows laptop (GTX 1050, a64aed3d9, the x64 exe from CI), 06:43 to
07:15 game time, right after a new game.

**Done**
- **#6001 reverted (the user's decision).** `CCustomBuildingRenderer::SetupPrelitOnlyAtomic` and
  `LoadPrelitOnlyModels` are gone, with their calls in `CAtomicModelInfo::SetAtomic`,
  `CDamageAtomicModelInfo::SetDamagedAtomic` and `CClumpModelInfo::SetClump`'s atomic callback, and
  `tools/prelit-models.py`. The release's readme (`.github/release/data-files.txt`), the README, `tools/README.md` and
  `data-files.py` no longer mention `data/prelit_buildings.dat`. sa_data_files drops the file in a pull request of its
  own; `datafiles/sources` moves once it's merged. The 2026-12-28 journal entry stays as the history.
- **What comes back:** the 533 models' prelit-only atomics are drawn as PC drew them, with RenderWare's default
  pipeline, and lit as objects. Sweet's fake entrance in sweet2a is beige again (#5993's case). In normal play, the
  SF docks' freighter and Bayside's crash barriers are brighter than the buildings around them again. Checked on the
  x86-64 Linux port (Vulkan, PC's files, noon, the scene hook), main against the revert.

**Learned**
- **Under the PS2 set the list changed nothing.** Every atomic of the 533 listed models in the disc's `gta3.img` and
  `gta_int.img` carries a PS2 building pipeline in its right-to-render plugin (537 atomics). `PipelinePS2Rights`
  gives them the building pipeline's id when they're read, so `SetupPrelitOnlyAtomic`'s "no pipeline id" test never
  passed for them (a scan of the disc's images with the removed tool's reader: 0 of 537 atomics). So the list can't
  be the black buildings' cause, and removing it doesn't fix them.
- **Not reproduced under wine.** The x64 exe from CI (a64aed3d9) on wined3d (Mesa's llvmpipe, headless Xvfb), with
  the PS2 pack, loading saves written by the Linux port's scene hook at the rail tracks by Unity Station and at the
  new game's start (2239.7, -1261.9), the clock patched in the save to 06:00 and run through to 07:40: PS2 Visuals
  on and off, and with a player's full settings (4x antialiasing, FXAA, Smooth Gradients). Nothing draws black.
  The Linux port's Vulkan draws the same places right too. The black may be particular to NVIDIA's Direct3D 9 (or
  the laptop's settings), so it needs the laptop.

**Next**
- The black buildings on the laptop (D3D9, GTX 1050), the same spots and times, with a build that can log the
  affected draws' pipeline, vertex declaration and colours.
