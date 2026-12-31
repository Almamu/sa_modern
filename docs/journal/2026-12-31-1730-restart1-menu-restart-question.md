# 2026-12-31: the menu offers a restart after a setting that needs one (restart1)

**Done**
- Leaving Display > Screen with the Renderer or the Monitor changed (the only menu rows read only at the start, #6026)
  asks "These changes take effect after a restart. Restart now?" (`SCR_RESTART_ASK`, Menus.cpp's 57th screen, in
  Quit Game's form, No first), in both menu styles (the PS2 style draws it in the Display tab, as Restore Defaults'
  question). In a game the text (`FED_RSW`) adds that progress since the last save is lost; before one it's `FED_RSQ`
  (sa_data_files#41, five languages, English fallbacks in the code).
- **Yes** (`MENUOPT_RESTART_GAME`) sets `CMenuManager::ms_bRestartAfterQuit` and quits as Quit Game does (sa.ini saved,
  the game, audio, device, window and gtasamf shut down); the platform's main then calls the new `psRelaunch`
  (skeleton/platform.h). Windows: `CreateProcess` of the exe with `GetCommandLine` in the folder WinMain started in,
  with `GTASA_RENDERER_RESTART_PROCESS` set, so the new process waits for the old one before its single-instance check
  (the start-up window's renderer restart's mechanism, #4688). Linux and macOS: `execv` of `/proc/self/exe` (macOS:
  `_NSGetExecutablePath`) with main's argv as given, from the starting folder, files closed on exec and the signal mask
  cleared; `$GTASA_RENDERER` is dropped so the menu's choice wins. `GTASA_MENU_RESTART` makes the new start take the
  saved choices without the start-up window, once.
- **No** (or Back) goes on to Display with #6026's notice; the same Renderer and Monitor don't ask again.
- docs/settings.md's "What needs a restart".

**Learned**
- The menu's other rows all apply at once (Anti Aliasing, Render Scale, Shadow Quality, Streaming Memory, PS2
  Visuals: docs/settings.md says so for each); only Renderer and Monitor need a restart. The sa.ini-only rows (pools,
  streaming buffer, `LogFile`...) are read at the start but have no menu row to ask from.
- gtasamf is embedded on every platform; its only mutex is the ASI loader's, named by the process id, so a relaunch
  can't clash with it. Linux and macOS have no single-instance lock.
- A test pad file is read from its start by the exec'd process: a driver has to empty it right after the Yes.

**Decided**
- Ask from the pause menu too, with the warning, rather than only from the main menu: Quit Game's own pattern.
- exec on Linux and macOS (same process id: a terminal or launcher keeps waiting) rather than spawn and exit.

**Checked**
- Linux x86-64 (`-DGTASA_PORT_WERROR=ON`) in a headless sway, driven by a test pad: PS2 style main menu (Yes:
  GLES2 -> Vulkan, same pid, no selection window, sa.ini's new Renderer read), PC style main menu (No, then no second
  question), PC style pause menu in a new game (warning text, Yes relaunches on Vulkan). Windows via gates only (the
  laptop was busy).

**Next**
- The user's own test (draft PR); a Windows run of the relaunch on real hardware.
