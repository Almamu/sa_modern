# 2026-12-30: cast2, src/Game/Network without C-style pointer casts (#6074)

**Done.** This is the Network folder of #6074: the Windows socket client (Bugstar's transport). It had 4 C-style pointer casts, and now has none.

- **Named casts left:** **3 `static_cast`** for the `void *` buffer passed to `send` and `recv`, and **1 `reinterpret_cast`** for the `sockaddr_in` passed to `connect` as a `sockaddr`.

**Windows only.** Linux and macOS don't compile src/Game/Network/NetworkPC.cpp (port/linux/platform-units.cmake), so their builds
and the headless game don't run this change. It was syntax-checked with clang against mingw-w64's headers and
libstdc++ (`~/.cache/gtasa-maintainer/cast2-scripts/wincheck.sh`), as main's copy is. The MSVC builds of `gates`
are the real check. `format --check` passes.
