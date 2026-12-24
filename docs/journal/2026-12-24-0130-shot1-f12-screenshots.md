# 2026-12-24: F12 saves a screenshot, at the larger of the render and screen resolutions (shot1, #5829)

The user's request: "we should add a screenshot in the render resolution (or screen resolution) to F12 so players can
take screenshots", then: the render resolution when Render Scale is above 1, the screen's at 1 or below (the larger of
the two), with the HUD at that size too. Draft for the user to test.

**Before.** No key took a screenshot. PC had `RwGrabScreen` (Main.cpp: the front buffer to a BMP), which nothing
called; the only reads of the frame were the camera's photos (`JPegCompressScreen`) and the test tools' PPMs.

**Done.** `src/Game/Core/Screenshot.cpp` (Screenshot.h says what and why), every platform and renderer:

- F12 (event.cpp's `HandleKeyDown`, once per press) makes the next frame the screenshot's (`ScreenshotBeginFrame` in
  Idle and FrontendIdle). The renderer reads it at its swap, after the HUD, the menus, the fade and the text, and before
  Render Scale's scene ends: RWMBR's `_rwOpenGLRasterShowRaster` queues the new `rqScreenshot` (GL in `rwmbr_gl.cpp`,
  Vulkan `RQVKDevice.cpp`, Metal `RQMTLDevice.mm`); D3D9 reads in `_rwD3D9RasterShowRaster`.
- **The size.** At Render Scale 1 or below, the back buffer's (the Resolution, or a window's client area; no letterbox
  bars). Above 1, the frame keeps the scene open to its end (Idle skips `PortRenderScaleEndScene`; a menu's frame opens
  one), so `Render2dStuff`, the menus and the text are drawn into the scene at its size, as sharp as the scene; the
  swap reads the scene, then ends it. Chosen over a scene without the HUD (not what the player sees) and over the
  screen's frame scaled up (no more detail than the screen): the renderers already draw 2D at the target's scale, so it
  cost only the hold.
- **What's in it.** The ports' backends draw the read buffer through the swap's own pass (the brightness ramp, FXAA,
  Smooth Gradients' dither) at its size into an 8-bit target and read that: exactly what the swap shows, at the
  buffer's resolution. D3D9 reads the scene's target or the back buffer after Smooth Gradients' pass (multisampled ones
  resolved), and in full screen gives the device's gamma ramp to the writer, as it's on the display and not in the
  buffer. Opaque RGB.
- **The file.** `Screenshots/gta-sa_YYYY-MM-DD_HH-MM-SS.png` in the user folder (`PortUserDirectory` on Linux and
  macOS, so `GTASA_USER_DIR` applies; `InitUserDirectories` on Windows), made at once with `fopen`'s `x` so a second in
  the same second takes `_2`. A thread of its own converts and writes the PNG with the game's zlib (no new library):
  the game waits only for the read.
- **Saying so.** The log: `screenshot: WxH saved to <path>`. In play with no help text up, the help box: `FEC_SSV`
  ("Screenshot saved:", sa_data_files#23, five languages) and the file's name. Not over a mission's help, not in menus.

**Checked.** Linux x86-64 on the RX 5700 XT (headless sway, the scene hook's Grove Street): Vulkan and GL at Render
Scale 0.5, 1 and 2, each F12 image beside the compositor's own capture of the screen (grim): no flipped rows, no
swapped channels, the same frame (a few dozen moving pixels apart at 1 and 0.5; at 2 the 2560x1440 image matches the
screen's filtered down). The pause menu and the main menu at 2 (drawn at 2560x1440); the help box after a shot in play.
The Mac (Metal, M4 Pro, windowed) at 0.5, 1 and 2, against the window's own read. The Windows x86 exe built on the
laptop (GTX 1050, 1920x1080): D3D9, OpenGL and Vulkan at 0.5, 1 and 2, borderless, F12 sent with `keybd_event`, each PNG
against a capture of the screen (3840x2160 at 2); D3D9 in exclusive full screen (its PNG has the brightness ramp the
display has: brighter than the borderless one) and windowed (the client area's 1904x993).

**Left out.** The help box shows the file's underscores as spaces: PC's font has no `_` glyph. No setting (the size follows Render Scale). F12 still reaches the game's controls as before, so a control
bound to F12 does both. A menu drawn at a fractional scale can show a thin seam where PC's menu sprites meet.
