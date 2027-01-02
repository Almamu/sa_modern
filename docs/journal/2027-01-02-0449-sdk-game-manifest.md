# 2027-01-02: the SDK game manifest

**Done**: Added `tools/game_manifest.py` and its image/debug backends for the SDK's proposed v1 `gta_sa.modding.txt`.
It reads PE, ELF and Mach-O identities and linker symbols, converts addresses to RVAs, and reads PDB/CodeView and
DWARF types, fields, functions, globals and vtables. Added streaming DWARF collection, canonical repeated records,
deterministic rendering, reference checks, honest completeness flags, universal-Mach-O slice handling, Windows/CMake
build hooks, release packaging, documentation and `tools/test_game_manifest.py`.

**Learned**: The SDK's new specification is a separate manifest, not a replacement for `gta_sa.symbols.txt`. PDB and
DWARF do not always contain every layout, and MSVC and Itanium vtable address-point rules differ. Linux release
packaging strips DWARF after the build, so a manifest made only during the build would name the wrong executable.

**Decided**: Keep the legacy symbols file unchanged. Use optional LLVM readers and emit a valid partial manifest when
they or some records are unavailable; never invent missing data. Generate per-architecture manifests for universal
macOS apps beside the signed bundle, after the final app/executable signature, and add them to the release zip without
changing the signed resources. No visible change: build/tooling only, with no player-visible behavior.

**Checked**: `python3 -m unittest -v tools/test_game_manifest.py` (28 tests, including real C++/DWARF and TLS
fixtures), `python3 tools/check-build-tools.py` (13 build tools of 39, 0 problems), `git diff --check`, and direct
ELF/PDB fixture exports. The real Linux `build/linux-nix/gta_sa` export completed in about 83 seconds with 30,137
symbols, 26,152 types, 21,094 functions, 642 vtables and 3,391 globals; two complete exports were byte-identical and
all emitted type/owner/vtable/symbol references resolved. `symbols_complete=false` records the skipped ELF TLS
symbols, whose values are TLS offsets rather than image RVAs. `layout_complete=false` is intentional: some DWARF
records have no representable layout or complete vtable slots. Windows x86/x64 and macOS builds still need CI
validation; the full `gates` build has not been run in this worktree.

**Next**: Run the Windows PDB and macOS/universal-dSYM platform gates, and review any remaining partial-layout
warnings if complete coverage is required.
