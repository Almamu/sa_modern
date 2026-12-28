# 2026-12-28: the port's CMake builds RelWithDebInfo when no build type is given

**Done** (perf1): `port/linux/CMakeLists.txt` sets `CMAKE_BUILD_TYPE` to `RelWithDebInfo` (-O2 -g) before `project()`
when it is empty and the generator isn't multi-config, with a status line saying so. `-DCMAKE_BUILD_TYPE=Debug` (or any
type) still wins; CI, the releases and the macOS build pass their type and are unchanged. `docs/linux-port.md`'s quick
start says so.

**Learned**: CMake's empty default compiles with no `-O` at all. The README's own line (`cmake -S port/linux -B
build/linux`), the maintainer's launch script and the test builds had no build type, so they played unoptimised
code (every unit of `compile_commands.json` without `-O`). An existing build folder configured that way picks the
default up at its next configure (the cached empty value is replaced).

**Next**: perf1's benchmark measured the unoptimised build at about the same frame time as -O2 in play (the main thread
is held by something outside the game's own code); the profile will say what.
