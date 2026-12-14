# 2026-12-14: the device selection window's "Don't ask again" (sel1, #5689)

The user's request: "can we make the popup with the screen settings have a 'do not ask again' to keep the saved settings
unless a crash happened?" Draft for the user to test first.

**Done.**

- **The box.** A "Don't ask again (hold Shift to see it)" check box under the lists, unchecked by default: the Linux
  port's SDL window (`select_dialog_sdl2.cpp`: a classic check box drawn as the rest, a click on it or its label or Space
  toggles it, in the Tab order after the renderer list; the window is 16 pixels taller) and the Windows exes' dialog
  (`gta_sa.rc`'s resource 104: a `BS_AUTOCHECKBOX`, control 1008, the note and buttons 14 units lower). OK saves it;
  EXIT doesn't. English, as the window's other labels.
- **The setting.** sa.ini `[Display] SkipDeviceWindow` (0 show, the default; 1 skip), `Frontend_PC.cpp`'s
  `GetSkipDeviceWindow` / `SetSkipDeviceWindow`. Set, `PortSelectDevice` (Linux) and `psSelectDevice` (Windows) take the
  saved display, resolution and renderer without the window, as `GTASA_PORT_SELECT=skip` does.
- **When it comes back** (`DeviceWindowReason`, the same order on both): the last start's renderer never finished
  starting (`RendererStarting`; on Windows #5601's message box first, then the dialog on Direct3D 9); a new crash report
  (#5619: `PortCrashNotice` / `CrashReportNotice` now say whether there was one, after their own box); the renderer
  didn't start last time (`RendererNote`'s "didn't start"); the saved renderer isn't in the build; the saved display
  isn't connected; the saved resolution isn't one of its modes; Shift or a pad's Back held at the start;
  `GTASA_PORT_SELECT=show`. The window shows with the reason first in its note and the box still checked, so OK keeps
  skipping and a crash or a lost display doesn't undo the choice.
- **Shift** on Windows is `GetAsyncKeyState(VK_SHIFT)`. On Linux it's read from the X server (`XQueryKeymap` on a
  connection of its own, from the libX11 SDL loaded): SDL's own keyboard state is a focused window's, and there's no
  window yet. SDL's Wayland driver has no way to read a key before a window has the focus, so there only the pad works.
  **A pad's Back** (`PortPadsBackHeld`, pads_sdl2.cpp): each game controller opened for a look, as SDL reads a pad's state
  when it's opened; on Windows only when SDL2.dll's pads are active.
- **The menu row.** Display > Screen's **Start-up Window** (Show / Skip), last of the page's rows, in both menu styles
  (the PS2 style respaces it); Restore Defaults sets Show. No row on macOS, which has no window. Labels FED_SUW, FED_SWS,
  FED_SWK in five languages: Almamu/sa_data_files#17, pinned unmerged.
- Docs: settings.md, linux-port.md's selection window, README's Windows paragraph.

**Checked.**

- Linux x86-64 (llvmpipe on a private Xvfb, bwrap with no /dev/input and no udev, scratch HOME and XDG_* folders, a
  short XDG_RUNTIME_DIR, no GTASA_PORT_SELECT): the box clicked and OK, sa.ini SkipDeviceWindow=1; the next start had
  no window and reached the menu; RendererStarting=gles2 brought it back with the crash note; a crash report: the
  notice's box, then the window; Resolution=1234x567x32, Display=3, Renderer=d3d9, a "Vulkan didn't start" note, Shift
  held (XTEST), a test pad's Back held: each brought it back, with its reason; with none of them, no window. The row in
  both menu styles: Skip, Enter, Show and SkipDeviceWindow=0, and the next start showed the window.
- Windows x86 on the laptop (GTX 1050, Spanish; C:\gtasa-test only; the registry key and the user folder backed up
  and restored: both as before): the same cases, Vulkan's RendererStarting giving #5601's message and then the dialog on
  Direct3D 9; the row in Spanish ("Ventana de inicio": Omitir / Mostrar). x64 and macOS: the gates.
- The port's tests pass but crash_notice, which runs `mv` from /bin or /usr/bin, which NixOS doesn't have (main's
  test, the same here).

**Learned.**

- An XTEST key press made by `xdotool keydown` is released when xdotool's connection closes: a test holding Shift over
  a start must keep its client open (`xdotool keydown Shift_L sleep 8 keyup Shift_L`).
- PowerShell passes `$null` to a .NET `string` parameter as "", so `FindWindow($null, title)` looks for a class named "":
  `[NullString]::Value` passes a null.
