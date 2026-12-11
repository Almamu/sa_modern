# 2026-12-11: Frame Pacing no longer slows a limit just below the refresh (paceC, #5588)

**Done.** A player's report on #5588: with `FramePacing=1`, a frame limit of 140 on Wayland (RX 6750 XT, Mesa 26.3,
Vulkan FIFO) ran at 124 fps now, 104 average and 72 for the 1% lows, with a jagged 7-10 ms frame-time line. Reproduced
on a private headless KWin at 143.88 and 164.83 Hz, then fixed in the glue
([docs/linux-port.md](../linux-port.md#frame-pacing-limits)):

- **A limit below the refresh is paced only when it's the refresh over a whole number** (30 at 60 Hz, 72 at 144;
  `PacedLimit` in `glue/rwmbr_os.cpp`, within 2%). Any other (140 at 144 or 165 Hz, 120, 100, 45 at 60) isn't paced, as
  with the setting off. `PortRendererWaitForPresent` (and `PortRenderWaitForPresent`) now take the display's refresh,
  which `WaitForFrameLimit` (`osw_linux.cpp`, `osw.cpp`) passes.
- **A paced frame that can't make its refresh**: `KeepLag` counts paced frames shown one refresh after their slot. Four in 64 switch to lag 1: each frame starts once the frame before last is on screen, and the Vulkan
  backend waits for the swapchain's previous present (`swapchainLastId`) instead of the one it just made. Lag 0 is
  tried again after 1024 paced frames, the hold doubling (to 16384) each time it fails again. A timed present
  (`VK_EXT_present_timing`, #5646) keeps lag 0. Only a frame exactly one refresh late counts: a first version counted
  any late frame, and a cluster of streaming hitches at 60 Hz (50-100 ms frames) put it on lag 1 for 17 s, doubling
  #5637's frame start to screen there (33 ms against 16.7).

**Learned.**
- **Why it was worse than off.** Waiting for the last frame to be on screen serialises a frame: the next one starts
  only then, and its whole work (the main thread, the render thread, the GPU, the compositor's latch) must fit in one
  refresh, 6.9 ms at 144 Hz and 6.1 at 165. A frame that doesn't is shown a refresh later, and its successor starts
  later too. Below the refresh, FIFO never queues (the game makes fewer frames than the display shows), so the wait
  bought nothing there. At 60 Hz (#5637's measurements) a frame has 16.7 ms, which this game never came near.
- **KWin's virtual output takes custom modes** (`kscreen-doctor output.1.addCustomMode.1920.1080.144000.full`:
  143.88 Hz; 165000: 164.83 Hz). Its outputs report `Vrr: incapable`, so VRR can't be tried here.
- **A rootful Xwayland reports 59 Hz to SDL whatever KWin's mode** (paceA/paceB's kit), so SDL's X11 driver saw a 140
  limit as above the refresh (MAILBOX, never paced). `kwin_wayland --xwayland` (rootless, as on a desktop) gives the
  output's refresh. Native Wayland (SDL's `wayland` driver) reports 144 / 165.
- **Native Wayland and X11 differ.** On SDL's Wayland driver (Mesa 26.2.4's Wayland WSI, no `VK_EXT_present_timing`),
  a present is "on screen" at KWin's presentation feedback, later than Xwayland's: at 144 Hz, 140 with 2 ms more work
  a frame fell to 84 fps on Wayland and stayed at 140 on Xwayland; at 165 Hz both fell (Wayland 82, X11 132).
- The scratch hooks' "shown" times with pacing off are polled at the render thread's acquire and present, so they're
  late by up to a frame; present-to-present intervals (what MangoHud draws) are exact either way.

**Decided.** Of the brief's candidates, by measurement:
- the limit rule alone fixes 140 / 120 / 100 below the refresh, but not a frame that can't make one refresh at a
  limit of the refresh or uncapped with vsync (144 at 144 Hz with 2 ms more: 72.5 fps against 144 off; 165 Hz,
  uncapped: 148 fps with no extra work);
- lag 1 always fixes those, but doubles #5637's measured frame start to screen at 60 Hz (16.6 to about 33 ms);
- so the rule plus a lag kept by measurement: lag 0 where frames make their refresh (every 60 Hz case), lag 1 where
  they don't (144 / 165 Hz with 2 ms more, and now and then 165 Hz with the game's own work).

**Measured.** The table in [docs/linux-port.md](../linux-port.md#frame-pacing-high-refresh) and the PR's (every
case BEFORE / AFTER: limits 140, 120, 100, the refresh and uncapped with vsync; SDL Wayland and X11; 144 and 165 Hz;
the game's own work and 2 ms more). In short: 140 at 144 Hz with 2 ms more went from 84 fps (1% low 62) to 140 (111),
`=0` being 140 (103); 140 at 165 Hz from 128 (79) to 140 (111); 144 at 144 Hz with 2 ms more from 73 to 144, with a
frame on screen 13.9 ms after its start against `=0`'s 25 ms. At 60 Hz a frame is still on screen 16.7 ms after it
starts (limit 60 and uncapped with vsync), as #5637 measured.

**Next.** A real monitor (the reporter's), VRR (not simulable on KWin's virtual output), Mesa 26.3's Wayland
`VK_EXT_present_timing`, NVIDIA and Windows. A limit just below the refresh with VRR is where present_timing could
help (the reporter's link); that's #5588's open part, not this fix.
