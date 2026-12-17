# 2026-12-17: any number of saves (saves1, #5738)

The user's request, 2026-12-17: "We should support an infinite amount of saves." A draft for the user to test, since it
changes the menus.

**Done.**

- **The files.** PC 1.0 has eight slots, `GTASAsf1.b` to `GTASAsf8.b`. These keep their names and PC's format as slots
  1-8. More saves are `GTASAsf9.b`, `GTASAsf10.b` and so on, with no limit.
  - A new save takes the lowest number no file has (`CGenericGameStorage::GetFreeSaveSlot`). With fewer than eight
    saves, only files PC 1.0's exe reads get written, and a deleted save's number is used again.
  - Any file named `GTASAsf<n>.b` counts as taken, even one not listed (PC's "THIS FILE IS NOT VALID YET" file), so a
    new save never overwrites a file.
- **The list** (`C_PcSave::PopulateSlotInfo`) replaces PC's `ms_Slots`, `ms_SlotFileName` and `ms_SlotSaveDate`, which
  had eight rows each.
  - It comes from one folder listing (`FindFirstFileA`, the ports' own on Linux and macOS). Names are matched strictly:
    `GTASAsf`, a number with no leading 0, `.b`, any case. So gaps list as they are, e.g. only sf3 and sf12.
  - Only each file's simple variables are read: the mission name, and the `SYSTEMTIME` the list is sorted by.
  - PC ran a whole-file checksum on every slot each time the menu opened. Now `C_PcSave::CheckSlot` does it for a save
    when its row is first drawn, and only once.
    - It keeps what a load in progress needs: `ms_LoadFileName` and `ms_LoadFileNameWithPath`, which
      `CheckSlotDataValid` set for `GenericLoad`, and the error code.
    - Each check starts with no error. PC's checks shared one error code, so a read error in one slot marked every
      slot after it corrupted.
- **The order: newest first**, by the time stored in each save, then by file number (`CompareSaveSlots`, one comparator
  to change).
  - With dozens of saves, the one you want is nearly always the latest.
  - On the Save page, New Save File and the saves just made are together at the top.
  - The time in the file stays with a save copied between machines, where a file's date wouldn't.
- **The pages.** Load Game, Delete Game and Save Game keep PC's eight slot rows (`TI_SLOT1`-`TI_SLOT8`) as a window on
  the list (`m_nSaveListTop`). This is the same in both menu styles, since the PS2 style has PC's screens for these.
  - Rows past the end of the list are `MENUOPT_SKIP`, like PC's mission pack rows. The mouse no longer picks a skipped
    row.
  - The Save page has a **New Save File** row first (`FEM_SLN`), then the saves to overwrite (PC's `FESZ_QO` question).
  - Load and Delete with no saves show **No Save Files Present** (`FEM_SLE`). Both texts come from
    Almamu/sa_data_files#18, pinned unmerged, in five languages.
  - Scrolling (`SaveListUserInput`):
    - the arrows, d-pad or stick past the first or last row;
    - Up from Back/Cancel goes to the last save, and Down from it wraps to the top;
    - Page Up/Page Down and the pad's shoulders move a page;
    - Home and End go to the ends;
    - the mouse wheel moves three rows a notch.
  - A scroll bar sits right of the dates when the list is longer than the rows.
  - After a question's No, the cursor goes back to the save it was on. PC went to the first row (Cancel on the Save
    page).
- `m_nSaveSlotChosen` replaces `m_field15f` for the chosen slot (an `int8`, enough for eight). `SaveSlot` and
  `DeleteSlot` now take an `int32`.
- **Nothing else counts slots.**
  - The save points' `ACTIVATE_SAVE_MENU` only opens the Save page.
  - PC has no autosave and no script commands with slot numbers.
  - The user folder's path (`DefaultPCSaveFileName`) is as before on Windows, Steam, Linux and macOS.
- **Test pad** (docs/linux-port.md): `mouse <x> <y>`, `wheel <n>`, `click <0|1>`, and `savemenu`, which opens the Save
  page in play as a save point does.

**Checked** (Linux x86-64, llvmpipe on SDL's offscreen driver, bwrap without /dev/input and udev, scratch HOME,
XDG_* folders and GTASA_USER_DIR, a short XDG_RUNTIME_DIR, `GTASA_PORT_SELECT=skip`; synthetic saves are copies of the
user's four, from the backup, each renamed with its number, dated and re-checksummed):

- **0 saves:** No Save Files Present on Load and Delete. On the Save page, only New Save File, which wrote `GTASAsf1.b`.
- **8 saves:** no scroll bar on Load. The Save page (9 entries) scrolls, and New wrote `GTASAsf9.b`.
- **9 and 40 saves:** scrolling with the keys (Down x9, Page Down, End, Down to Back, Up from Back, Home), the pad
  (d-pad, LB/RB) and the mouse (wheel, hover, click), in both menu styles.
- **500 saves:** listing 500 files took 113 ms under strace, which slows every system call. Reading the 500 headers in
  Python takes 10 ms. Each newly shown row's checksum takes about 1 ms.
- **Gaps:** sf3 and sf12 are both listed. With 2, 5 and 12, two new saves went to `GTASAsf1.b`, then `GTASAsf3.b`.
- **Loads:** slots 1, 8, 9 and 40 (strace shows the file `GenericLoad` read, and the game started in it). A mouse click
  loaded slot 25. The user's own four saves (sf1, sf2, sf7, sf8) list with their names and dates, and sf7 and sf8
  load. Their files are byte for byte the same after the runs.
- **Saving:** a new save, then an overwrite of it (`GTASAsf41.b`, written through its `.tmp`). Delete removed
  `GTASAsf3.b`, and No came back to it. Every save the run didn't write is byte for byte unchanged.
- `~/.local/share/gtasa-pc` was unchanged: the same files, sizes and times before and after.
- **Not done:** walking to a real save point, since the marker in front of CJ in the test save is the door.
  `savemenu` does what a save point's command does.
- Windows x86/x64 and macOS: the gates.

**Next.** The user tests the draft (#5738).

**2026-12-17, the user's first test** (origin/main + #5736 + this branch, Vulkan, 2560x1440, the user's own saves): "When
you go into a save disk the menu cursor doesn't appear, so it's impossible to know what we're clicking."

- **Reproduced** headless on Xvfb at 2560x1440 with Vulkan (lavapipe), PS2 style, the user's four saves. After the
  pause menu, which opens on the PS2 style's Map tab, a save point's Save page lit no row and drew no arrow, whatever
  the mouse, pad or keys picked. The mouse pointer itself was drawn.
- **Cause:** rows are lit and the arrow drawn only with `InOptionsMenu`. `Initialise` sets it only for the pause and
  start-up menus (`!m_fieldf4`), so a save point's page kept the last menu's value: clear at the PS2 tabs, or after
  PC's full map. That's PC's code and main's too (the PS2 style made it the usual case), not the list's.
- **Fix:** the save point's page sets `InOptionsMenu` and leaves the PS2 tab level (`SwitchMenuOnAndOff`, 78b8d4162).
- **Checked:** Load, Delete and Save, both menu styles, mouse hover, pad d-pad and keyboard. Each lights its row and
  draws the arrow.
