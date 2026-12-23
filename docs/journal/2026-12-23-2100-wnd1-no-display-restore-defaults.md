# 2026-12-23: no Restore Defaults rows on Display's pages (wnd1, #5817)

The user's request, after #5808: "we can also remove the restore defaults options on the graphics side of things imo".

**Done.** The Restore Defaults row is gone from every page under Display (#5683's layout): Screen, Graphics,
Interface, HUD, Other, and Interface's Subtitles page, in both menu styles. Back takes the row's place in PC's style
(`Menus.cpp`: the row's y and centre). The PlayStation 2 style re-spaces a page's rows itself
(`Frontend_PS2.cpp`'s `PS2Respace`: the settings 25 apart, then the centred Back), so it needed no change. Controller
Setup and Audio keep theirs. The confirmation screens (23, 48 to 54) and `CMenuManager::SetDisplayPageDefaults` stay,
with nothing leading to them. The rows' navigation is the table's, so up and down wrap over the rows left, and the
mouse's hit areas are each row's own place.

"The graphics side" was read as all of Display's pages. Interface, HUD, Other and Subtitles aren't strictly
graphics, so the user may want those rows back.

**Checked.** Linux x86-64 headless (sway, the lock held), Spanish at 1920x1080: every Display page in both menu styles
before and after; the pull request has the screenshots. Every platform builds (gates).
