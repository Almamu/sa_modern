# 2026-12-28: the port's CMake builds RelWithDebInfo when no build type is given

**Done** (perf1): `port/linux/CMakeLists.txt` sets `CMAKE_BUILD_TYPE` to `RelWithDebInfo` (-O2 -g) before `project()`
when it is empty and the generator isn't multi-config, with a status line saying so. `-DCMAKE_BUILD_TYPE=Debug` (or any
type) still wins; CI, the releases and the macOS build pass their type and are unchanged. `docs/linux-port.md`'s quick
start says so.

**Learned**:
- CMake's empty default compiles with no `-O` at all. The README's own line (`cmake -S port/linux -B build/linux`), the
  maintainer's launch script and the test builds had no build type (no `-O` in any unit of `compile_commands.json`).
- Under `nix/linux-port-shell.nix` that didn't matter: nixpkgs' cc-wrapper adds `-O2` ahead of the build's own flags
  with its `fortify` hardening (`NIX_DEBUG=1 clang ...` shows it), so those builds were -O2 all along. perf1's
  benchmark measured them at the same frame times as RelWithDebInfo, and their code is optimised. A build with a
  distribution's compiler (the README's other route, `apt`'s clang or gcc) did get no optimisation; this is for those.
  The same wrapper also turns a `Debug` build into -O2 under nix.
- An existing build folder configured with the empty type picks the default up at its next configure (the cached
  empty value is replaced).
