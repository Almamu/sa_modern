# 2026-12-23: no ghosted copy of the frame in `$GTASA_PORT_WINDOWED`'s window (mtl1, #5822)

scale1's Metal evidence for #5819 (render scale) showed the colour filter blending a second copy of the frame over
the scene, at every scale, 1 included. The brief suspected the Metal backend: its drawable, its copy of the frame for
the post effects, or Retina's points against pixels.

**Found.**

- It isn't Metal's. scale1's runs open the window with `$GTASA_PORT_WINDOWED`, not with the Display Mode's Windowed
  (#5808). Since #5809, the SDL window layer draws the game at the window's size in pixels whenever the window is a
  window, the environment variable's included. A Retina window of 1280x720 points has 2560x1440 pixels, so the back
  buffer is 2560x1440.
- The game's Display Mode is still Full Screen then, so `CameraSize(camera, NULL)`, which runs every frame
  (`RwCam.cpp`), puts the mode's 1280x720 back on the camera. #5809's fix keeps the window's size only in the Display
  Mode's Windowed.
- The camera's copy of the frame for the post effects (1280x720 of the 2560x1440 back buffer) was then drawn back over
  the whole screen. The colour filter blended the frame's top-left quarter, scaled up twice, over the frame.
- On Linux it shows only after the window is resized: there a window's pixels are its points.
- The Mac on main (M4 Pro, Metal, the scene hook's Grove Street at noon):
  - `$GTASA_PORT_WINDOWED`, at the default size and resized to 1000x700 points: ghosted.
  - sa.ini's `WindowMode=windowed`, at the default size (2560x1440) and resized (2000x1400): clean.
  - Full Screen and Borderless: clean.

**Done.**

- `window_sdl2.cpp`: the game is drawn at the window's size (`PORT_EVENT_RESIZE`, at the start and when the window
  is sized) only in the Display Mode's Windowed, or for a mode that isn't full screen.
- `$GTASA_PORT_WINDOWED`'s window of a full-screen mode is drawn at the mode's size and scaled to the window, as before
  #5808 and as README and linux-port.md describe it ("a window of the mode's size").
- RwCam.cpp and the Metal backend are unchanged: in Windowed the camera already keeps the window's size.

**Checked.**

- On the Mac, the fixed build in the same six runs:
  - `$GTASA_PORT_WINDOWED` at the default size and resized: clean, drawn at 1280x720 and scaled to the window.
  - Windowed at the default size and resized: still drawn at the window's pixels.
  - Full Screen and Borderless: unchanged.
- Built and run by hand on the Mac (GitHub's macOS runners have been timing out). Every platform builds (gates).
