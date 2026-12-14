# 2026-12-14: Display's settings on Screen, Graphics and Interface pages, and a Game page (disp1, #5683)

**Done** (the user's layout, 2026-12-14, both menu styles):
- Display (PC's Options > Display Setup, the PS2 style's Display tab) leads to three pages, each with its Restore
  Defaults and Back: **Screen** (Resolution, Monitor, Vertical Sync, Frame Limiter, Frame Pacing), **Graphics** (PC's
  Advanced screen: Draw Distance, Visual FX Quality, Anti Aliasing, FXAA, Mip Mapping, Smooth Gradients) and
  **Interface** (Brightness, HUD Mode, Radar Mode, Legend, Subtitles, Menu Style). PC's Options gets **Game Setup**
  (Discord Presence, Skip Intro, Store Gallery Photos, Language) in Language Setup's place; the PS2 style's Game tab gets
  the same rows under Load/New/Delete/Quit.
- New rows for settings sa.ini already had: Monitor (`[Display] Display`, for the next start: the device is opened
  before the menu), Frame Pacing, Skip Intro; FXAA is its own on/off row (it was Anti Aliasing's last level).
- Restore Defaults resets the page's own settings (`SetDisplayPageDefaults`); PC's `SetDefaultPreferences` is unchanged
  (the constructor's full reset).
- The PS2 style draws the three pages and their Restore Defaults question as the Display tab's page (`PS2IsSubPage`): its
  background and tabs, the tab lit, PC's rows 25 apart from 130 (`PS2Respace`), the tabs clickable from them.
- Labels: sa_data_files' FED_SCN, FED_GFX, FED_IFC, FEO_GAM, FED_MON, FED_FPC, FED_FXA, FED_SKI, FED_DNX in all five
  languages; PC's own keys for the rest.

**Checked** on the x86-64 port, headless (Xvfb, llvmpipe GL ES, isolated user/XDG folders, bwrap without input devices,
`GTASA_PORT_SELECT=skip`): every page in both styles at 1024x768 and 1280x720, English and Spanish; keyboard, a test pad
and the mouse (xdotool) through every page; each row's sa.ini key after toggling it, and each page's Restore Defaults.

**Learned:**
- After a resolution change PC centres the mouse and shows it, so the row under the screen's centre is selected next:
  PC's own, unchanged.
- PC's Legend row doesn't save at once (no `SaveSettings`), so `MapLegend` is written with the next setting: PC's own,
  unchanged.
- Two displays can't be made here: Xvfb's Xinerama screens are one display to SDL, and weston 16's headless backend
  has no `--output-count`. The Monitor row was checked with one display only.

**Next:** the user tests the draft; the data PR merges first, then the submodule pin moves to its commit.
