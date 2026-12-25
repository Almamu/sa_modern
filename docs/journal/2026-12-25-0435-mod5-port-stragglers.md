# 2026-12-25: port/'s last warnings and clang-tidy findings before the gate (mod5, #5854 phase 4)

**Done.** This is the port/ partner of the src/ stragglers pull request.

- **`GL_FRONT_AND_BACK`.** stubbedgl.h defined it as 0x0404, which is `GL_FRONT`'s value. glad's gl.h defines it as
  0x0408, so the units that include both warned (`-Wmacro-redefined`). It's OpenGL's 0x0408 now:
  - The emulated lighting (`emu_glMaterialfv`) only tests `GL_BACK`, so nothing it does changes.
  - The units that pass it to real GL already had glad's value.
- **`NULL` for an integer.** osw_linux.cpp's `SetNotifyWindow(NULL, ...)` passes an `OAHWND` (a `LONG_PTR`), so it's
  `0` (`-Wnull-conversion` on i386).
- **A NULL** in baim2dgl.cpp, `nullptr` now.

**Next.** Merge #5914.
