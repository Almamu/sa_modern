# 2026-12-18: skip startup screens on release

After testing the menu's Triangle-release fix, the user requested the same behavior for intro skipping, and
clarified that this means startup logos and movies only, not in-game cutscenes.

`CPad::StartUpSkipJustDown` accepted both press events and the mapped pad's held state. Holding a controller
button could therefore skip the logo, intro movie and loading title, reaching the main menu before release.

Renamed it `StartUpSkipJustUp` and changed its callers in Windows' and the ports' startup loops and the loading
title. It now checks physical controller button releases, keyboard releases and all five mouse button releases.
The mapped pad's held-state shortcut is gone; stick motion and mouse movement/wheel events do not skip screens.
The automatic `SkipIntro` setting and in-game cutscene input are unchanged.

Checked with a Linux x86-64 build, SDL offscreen/llvmpipe at 800x600, `SkipIntro=0`, scratch HOME/XDG/user folders
and a virtual pad. Bubblewrap hides input devices and udev. Game-state tracing verifies the actual movie states:

| Input | While held | On release | With no further input |
| --- | --- | --- | --- |
| Controller Triangle/Y | Logo continues | Intro movie starts | Intro movie continues |
| Return | Logo continues | Intro movie starts | Intro movie continues |
| Left mouse button | Logo continues | Intro movie starts | Intro movie continues |

Before the fix, holding Triangle/Y reached the main menu before release. The before/after screenshots, state
logs, results and reproduction script are in `build/intro-release/`. The Linux x86-64 build and `git diff --check`
pass. Windows and macOS were not built or played locally.

The user also played the rebuilt Linux x86-64 version with Vulkan on an RX 5700 XT, using an Xbox Series X
controller, and confirmed the behavior was correct before requesting the commit and pull request.
