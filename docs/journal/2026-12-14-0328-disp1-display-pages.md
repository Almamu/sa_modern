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

**2026-12-14, the user's changes after the first desktop test:**
- **One Antialiasing row** (PC's FED_AAS) cycling Off, FXAA, MSAA 2X, 4X, 8X, 4X + FXAA; Enter applies it and writes
  both `Antialiasing` and `FXAA`. A level with no entry (PC's 3, 16) shows as the entry below it. The FXAA row and its
  FED_FXA text are gone. An entry is left out only above the device's highest level
  (`RwD3D9EngineGetMaxMultiSamplingLevels`), so a device that lacks 2 but has 4 (llvmpipe: 1, 4, 8) still offers 2X,
  which steps down to none as PC's levels always did. There's no per-level query in both render sets.
- **No Game Setup:** Language is on Interface (PC's Language screen, after Menu Style); Discord Presence, Skip Intro
  and Store Gallery Photos are on a fourth page, **Other** (PC's own FED_BL4), with its Restore Defaults. Ten rows
  didn't fit one page above the PS2 tabs. The PS2 Game tab and PC's Options are as before #5683, less Options'
  Language row.
- **SkipIntro is on by default:** a sa.ini without the key gets `1`, Other's Restore Defaults sets 1, and a `0` already
  there stays. The scene hook's SkipIntroSetting hunk was refreshed.
- **Left steps back:** Visual FX Quality and Radar Mode only stepped forward (PC's own: ProcessPCMenuOptions took Radar
  Mode before ProcessMenuOptions' two-way case could). Both step back now. Frame Limiter, Resolution, Monitor and
  Antialiasing already did; the sliders are PC's; Menu Style has two values.
- **Resolution** still applies on Enter, as PC's does (the helper text says so). A mode the device can't take now
  goes back to the previous one, with a line on the output. Monitor still applies at the next start: see the PR.
