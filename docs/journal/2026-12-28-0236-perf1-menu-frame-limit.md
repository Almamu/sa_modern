# 2026-12-28: #6000, the menus held at 120 fps

**Done** (perf1, the user's request): the main menu and the pause menu are held at 120 fps at most
(`WaitForMenuFrameLimit`, in `osw_linux.cpp` for Linux and macOS and in `osw.cpp` for Windows), while
`FrontEndMenuManager.m_bMenuActive` is set. The player's own frame limit stays in charge where it's lower. The wait
is a sleep only (`nanosleep`, Windows' `Sleep` with `timeBeginPeriod(1)`), so a menu frame can be a little late but
the CPU never spins. The flip is unchanged: `PlayFlipFlags` still follows `FrameLimitInUse` alone, so opening or
closing the menu doesn't change the present mode (Vulkan never remakes its swapchain for it). Out of the menu the
function returns at once, and its count starts again at the menu's next frame. `docs/settings.md`'s FrameLimit row
says so.

**Learned** (`tools/bench.py menu`: the user's sa.ini, 2560x1440, Vulkan on RADV, a 240 Hz headless display, three
runs each, the GPU lock held):
- The main menu (GS_FRONTEND) never went through the frame limit (`WaitForFrameLimit` is GS_PLAYING_GAME's). It
  presented with vsync (FIFO), so it ran at the display's refresh: 234-241 fps on 240 Hz, GPU 13-15% busy. With the
  limit: 118.6-119.6 fps, GPU 5% busy.
- The pause menu runs inside GS_PLAYING_GAME at the play's limit, so with `FrameLimit=0` it was uncapped:
  1815-2041 fps, the GPU at 99%, for a still screen. With the limit: 119.4-119.5 fps, GPU 5-6% busy.
- The new game's intro cutscene doesn't open the pause menu on Escape. The measurement presses Escape 240 s in,
  once the cutscene is over.
