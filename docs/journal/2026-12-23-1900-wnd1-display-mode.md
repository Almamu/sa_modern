# 2026-12-23: the Display Mode: Full Screen, Borderless and Windowed (wnd1, #5808)

The user's request: "we should also start working on a proper window mode and borderless fullscreen mode for all
platforms". Draft for the user to test first (it changes the menu and the window's behaviour).

**Before.** PC offers only exclusive full-screen modes. The Windows exes' D3D9 is RenderWare's exclusive device; their
GL and Vulkan (`window_win32.cpp`) change the display's mode and cover the monitor (`$GTASA_PORT_BORDERLESS` skips the
change); Linux and macOS (SDL2) are always SDL's desktop full screen with the mode's back buffer scaled, and
`$GTASA_PORT_WINDOWED` (for development) gives a window whose resizing changed the camera but not the back buffer.

**Done.**

- **The setting.** sa.ini `[Display] WindowMode` = `fullscreen` (the default), `borderless`, `windowed`
  (`Frontend_PC.cpp`'s `GetWindowMode` / `SetWindowMode` / `ToggleWindowMode`); a **Display Mode** row second on
  Display > Screen, both menu styles (Restore Defaults 30 lower, and it sets Full Screen). Labels FED_WMD, FED_WMF,
  FED_WMB, FED_WMW in five languages: Almamu/sa_data_files#20, pinned unmerged. `[Port] WindowRect` keeps the
  window's place.
- **Full Screen** is unchanged on every renderer.
- **Borderless**: a popup over the whole monitor at the desktop's mode, never a mode change, the Resolution's back
  buffer scaled to it with its aspect (black bars when it differs). D3D9: a device in a window (`d3d9device.c`'s
  `_rwD3D9WindowMode`: `D3D9SetPresentParameters` makes a windowed back buffer of the mode's size, `_rwD3D9RasterShowRaster`
  presents it into an aspect rectangle and fills the bars, `D3D9WindowModeClientRect` keeps `_rwD3D9CameraBeginUpdate`
  from resizing it to the monitor); GL and Vulkan: `window_win32.cpp`'s `CoverMonitor` without `ChangeDisplay`. It
  isn't minimised when the focus goes. On Linux and macOS it's the same desktop full screen as Full Screen.
- **Windowed**: a window with its borders that can be sized, its client area the Resolution's (no larger than the
  work area) centred on its monitor at first, or where it was; the game is drawn at the client area in pixels. D3D9:
  PC's own windowed device, whose back buffer follows the client area; the window is placed before the device starts
  (a camera larger than the client area stopped D3D9's start). GL and Vulkan on Windows: `WM_SIZE` sets the RWMBR back
  buffer (`PortDeviceSetRenderSize`, render_null.cpp; `UseMode` now sets the mode's size before the window gives its
  own). SDL: `PORT_EVENT_RESIZE` is the drawable's size in pixels, and osw_linux.cpp's `ResizeRender` resizes the back
  buffer, the camera and the post effects.
- **Switching at once**: the row and **Alt+Enter** (a window and back to the full screen it came from; its Enter isn't
  the game's): a D3D9 device reset (`_rwD3D9ApplyWindowMode`), `window_win32.cpp`'s `PortWindowSetMode`, SDL's
  `SDL_SetWindowFullscreen`.
- **DPI**: the Windows exes' manifest is per-monitor DPI aware (v2), so a window or Borderless on a scaled display is
  real pixels, not stretched by Windows. SDL's high-DPI drawable already handled Retina and Wayland's scale.
- Tests: a test pad's `windowmode <n>` (3 is Alt+Enter's toggle) and `resize <w> <h>`.

**Found on the way.**

- PC's per-frame `CameraSize(Scene.camera, NULL, ...)` (Main.cpp) puts an exclusive mode's size back on the camera, so
  a window drawn at another size had a camera and front buffer of the mode's size over a back buffer of the window's:
  the colour filter blended a shifted copy of the frame (both GL ES 2 and Vulkan). `CameraSize` keeps the camera's
  size in Windowed. After a resize the post effects' filters are set up again
  (`DoScreenModeDependentInitializations`), as the menu's resolution change does.
- The macOS build on main crashes at start with `GTASA_PORT_TRACE` set: `RQSelectBackend`'s log line from a static
  initialiser reaches fmtlog (#5733) before fmtlog's own statics (`fmtlogT<0>::setHeaderPattern`, SIGSEGV). Not this
  change's; the Mac runs here went without the trace.

**Checked.** See the pull request: Linux x86-64 in a headless sway on the RX 5700 XT (GL ES 2 and Vulkan: every mode,
switching, Alt+Enter, windows of 1000x900, 1600x500, 900x1000 in the menu and in play), the Windows laptop (x86 exe;
D3D9, OpenGL and Vulkan in each mode, switching and Alt+Enter, the window's place kept), the Mac (Metal: windowed at
Retina pixels, resized, Alt+Enter both ways).

**Left out.** Linux and macOS have no real exclusive mode (Full Screen and Borderless are the same there); macOS's
green button and Ctrl+Cmd+F (native full-screen spaces) aren't tied to the setting; D3D9's screenshot (`psGrabScreen`)
in Borderless and Windowed reads the front buffer as PC's windowed path does.
