# 2026-12-29: Display's seven pages, the split settings' rows, Renderer, and the restart notice (gfx1, #6026 step 2)

**Done** (the user's layout, 2026-12-29). Display Setup leads to seven pages: Screen, Graphics, View Distance, Visual
Style, Interface, HUD and Other. Both menu styles use the same tables (Menus.cpp; Frontend_PS2.cpp's Display page).

- **Screen.** It gains **Renderer** (the start-up window's choice, kept as sa.ini's `Renderer` for the next start;
  `MenuGetNumRenderers` and the rest in osw.cpp and osw_linux.cpp, as Monitor has) and Render Scale, which was
  Graphics'. macOS has one renderer, so it has no Renderer row.
- **Graphics** is the picture's quality, the rows the presets will set: Shadow Quality, then Visual FX Quality's split
  settings from step 1 (Particle Quality, Vegetation, Reflections, Cloud Quality, Texture Filtering), Mip Mapping, Anti
  Aliasing and Smooth Gradients. The Visual FX Quality row is gone. `VisualFXQuality` is still written, as the FX level
  the settings are closest to, for the builds from before.
  - Texture Filtering steps Off, 2X, 4X and 8X (below the card's most), then the card's most, PC's default (shown
    "16X" where the card says nothing). It is greyed where the renderer has no anisotropic filtering: only Direct3D 9
    has any.
  - Only the coming preset row says "(Original)". These rows show plain levels.
- **View Distance** is Graphics' Draw Distance page, moved up to Display. The **Draw Distance slider** is 1.68 times PC's
  length (from x 432, clear of the longest names, German's and French's) with 27 segments, and past 1.8 it steps 0.05 where it
  stepped 0.2 (60 steps in all, 27 before). The page's other rows are values, not sliders.
- **Visual Style** holds PS2 Visuals and Vector Map and Icons, the look's choices, which no preset will set.

**The restart notice** (the user's request and refinement, 2026-12-29). Every row of these pages is used at once except
**Renderer and Monitor**, which the game reads only at the start. Leaving Screen with either of them different from
the one in use shows "A restart is required for all the changes to take effect" (`FED_RST`, sa_data_files#36) once.
Nothing shows while the rows change: Monitor's own helper text from #5683 (`FED_DNX`) is no longer shown. The notice is
in PC's helper text's place in PC's style, and centred above the tabs in the PS2 style; it is held longer than the
other helper texts, then fades. Skip Intro and Start-up Window say nothing: they are about the start itself.

**Could be made immediate (not done here):** Monitor, by moving the window to the chosen display, as Display Mode does
at once. Renderer can't be: RenderWare's driver is chosen before RwEngineInit.

**Checked.** Linux x86-64 port, Vulkan, 1920x1080, headless (scratch HOME/XDG/GTASA_USER_DIR, no input devices), with a
scratch hook that opens each page (never committed):
- every page in both styles, in all five languages;
- the notice: change the renderer on Screen with the test pad's Right, then Escape;
- `ctest -R user_settings`.
