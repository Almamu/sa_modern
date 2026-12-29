# 2026-12-29: the PS2 menu style's long Display pages keep Back clear of the tabs (gfx1, #6026)

**Done.** `PS2Respace` (Frontend_PS2.cpp) used to place a Display page's rows 25 apart from 130, with Back 15 below the
last row. On a page with nine rows (Graphics) that put Back at 370, and the tabs' first row is drawn at 383, so "BACK"
sat on top of "controller" and "audio". Now, when a page's last row would land below 358, its rows are drawn closer
together so that it doesn't. Graphics' rows go to 23 apart, with Back at 352. Pages with fewer rows keep 25 apart and
are unchanged.

**Found** while making #6026's menu mock-ups, which need 10 rows on Graphics. The same rule fits those in at 21 apart.

**Checked.** Linux x86-64 port, Vulkan, 1920x1080, headless, with a scratch hook that opens the page (never committed).
Graphics' before and after shots are in the pull request. The Screen and HUD pages are pixel for pixel the same as
before (ImageMagick `compare -metric AE`: 0).
