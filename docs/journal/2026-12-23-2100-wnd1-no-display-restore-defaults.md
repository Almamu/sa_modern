# 2026-12-23: no Restore Defaults rows on Display's Screen and Graphics pages (wnd1, #5817)

The user's request, after #5808: "we can also remove the restore defaults options on the graphics side of things imo".
The first draft took every Display page. The user then decided: "screen and graphics is enough".

**Done.**

- **Screen and Graphics** lose their Restore Defaults row, in both menu styles.
  - In PC's style, Back takes the row's place: its y, centred (`Menus.cpp`).
  - The PlayStation 2 style re-spaces a page's rows itself (`Frontend_PS2.cpp`'s `PS2Respace`: the settings 25 apart, then the centred Back), so it needed no change.
- **Keep theirs, as on main:** Interface, HUD, Other and Interface's Subtitles page, and also Controller Setup and Audio.
- **Left in the code:** the Screen and Graphics confirmation screens (23, 48) and `CMenuManager::SetDisplayPageDefaults`, with nothing leading to them now.

**Checked.**

- Linux x86-64 headless (sway, the lock held), Spanish at 1920x1080, both menu styles.
- Every Display page, before and after; the pull request has the screenshots.
- On Screen and Graphics:
  - The keys: Up from the first row and Down from Back give the same sequence as main's build with the same steps: the first row and Back wrap to each other, and nothing stops on an empty place.
  - Enter on Back returns to Display.
  - The mouse: over Back it selects Back, and a click returns to Display.
- Every platform builds (gates).
