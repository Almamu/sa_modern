# 2026-12-18: Triangle backs out of the menu on release

The user reported that closing the pause menu with Triangle made CJ leave the vehicle being driven.

`PS2UserInput` closed the pause menu on `ButtonTriangleJustDown`. On resuming play, Triangle was still held;
`CPad::GetExitVehicle` reads the held state. Clearing input history at the menu transition cannot suppress a
physical button that is still down on the next poll.

The menu's Triangle Back actions now use `ButtonTriangleJustUp`, whose name is recorded in libGTASA's DWARF.
This includes PS2 tabs and pages, the shared PC menu navigation and the control list. Using release throughout
prevents one press from leaving a page and its release from also leaving the tabs. Escape, Start and gameplay's
vehicle-exit binding retain their existing behavior.

Checked on Linux x86-64, SDL offscreen with llvmpipe at 800x600, a virtual pad and scratch user files. Bubblewrap
hides `/dev/input` and `/run/udev`. The before build is main at f9de2dd66; the after build contains this change.

- Before: holding Triangle on the PS2 pause tabs resumes gameplay while the button is still down.
- After: the tabs stay open while held, and resume gameplay only on release.
- Inside the map page: holding stays in the page; releasing returns to the tabs. A second press and release resumes.
- The Linux x86-64 build passes. No physical driving test or Windows/macOS runtime test was performed.

The screenshot sequence includes the initial pause, Triangle held, and Triangle released, before on the left and
after on the right. Scratch captures and the reproduction script are in `build/menu-release/`.

The user also played the rebuilt Linux x86-64 version with Vulkan on an RX 5700 XT, using an Xbox Series X
controller, and confirmed the behavior was correct before requesting the commit and pull request.
