# 2026-12-29: perfwin1, the cursor re-centred only when it moved (#6005)

**Done**: `psMouseSetPos` (osw.cpp) reads the cursor's place with GetCursorPos and calls SetCursorPos only when it
isn't already where Idle wants it, the window's middle. PC called SetCursorPos every frame of play.

**Learned**:
- **The cost:** WPR's CPU profile of the Windows exe on the user's laptop (D3D9, GTX 1050) puts SetCursorPos at
  7-8% of the main thread, about 0.7 ms a frame, in win32k and the compositor (dcomp). It was 2.9% with the HD 630.
- **Who it reaches:** all three Windows renderers. While the mouse is still or a pad plays, the call now does nothing.
  A mouse that moves is put back as before.
