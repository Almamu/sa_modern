# tools/

Every tool is run from the repository's root as `python3 tools/<name>`. Only the first group is needed to build the
game: the rest are for working on the code and for the project's upkeep.

`tools/check-build-tools.py` checks that every file here is in one group below, and that no tool of "The build" imports
or runs a tool outside it (`--list` prints that group), so the build keeps needing only these. Run it after adding a
tool, or an import or a run between tools.

## The build

What `windows.py` (the Windows exes) and the ports' CMake (`port/linux/CMakeLists.txt`, Linux and macOS) run, and
everything those import or run in turn. Besides these the Windows builds need Python 3.8 or later and Visual Studio
(2019 or later, its C++ workload and a Windows 10/11 SDK).

| Tool | What it does |
|---|---|
| `windows.py` | The Windows exes, x86 and x64: ide/vs2025's Normal units compiled by MSVC's cl and linked by link with the Windows SDK, the renderers and the resources, into `build/windows-<arch>/gta_sa.exe` with its PDB, symbols file and DLLs ([ide/README.md](../ide/README.md)) |
| `windows_libs.py` | The Windows builds' prebuilt libraries (D3DX, OpenAL Soft, FFmpeg), downloaded from their publishers and checked against their sha256s into `build/windows-libs/`; the IDE build reads them there too |
| `windowsrender.py` | Writes the Windows renderers' committed sources (port/windows/renderer: the names both renderer sets define, made each set's own by `render_set_names.h`; the MASM dispatcher; the Vulkan loader; GL uses vendored GLAD) from `render-sets.txt` and the committed headers; `--check` is CI's (#4688, #4724). Nothing runs it at build time |
| `vkspirv.py` | The Vulkan renderer's committed SPIR-V table for the Windows exes (`port/windows/renderer/vk_spirv_table.cpp`), compiled on the host with glslc for every shader flag set the port can ask for (`reachable()`, #4728) and those `port/windows/renderer/vulkan-shaders.txt` adds (`--merge`, `--check`) |
| `dxbc.py` | The Direct3D 11 and 12 renderers' committed DXBC table for the Windows exes (`port/windows/renderer/dx_dxbc_table.cpp`, #6018): `vkspirv.py`'s modules through SPIRV-Cross's HLSL and Microsoft's pinned `d3dcompiler_47.dll` (`port/windows/tools/dxbc-compile.c`, under wine off Windows) |
| `project.py` | Reads the Visual Studio projects, `ide/vs2025/*.vcxproj`: every unit and its settings (`--units`) |
| `libsource.py` | zlib, libpng and libjpeg from their releases in `thirdparty/`; writes the patched copies in `thirdparty/prepared/` (`--check`) |
| `linksymbols.py` | Each build's symbols file next to its exe, `address name` lines from its own map or ELF (`build/windows-*/gta_sa.symbols.txt`, the Linux port's `gta_sa.symbols.txt`) (#4750) |
| `game_manifest.py` | The SDK's proposed v1 `gta_sa.modding.txt` beside each exe: ABI, RVAs, symbols and, when available, PDB/DWARF types, functions, vtables and globals; `--require-complete` makes incomplete output a CI error |
| `game_manifest_image.py` | PE, ELF and Mach-O identity and unfiltered linker-symbol collection for the manifest, including RVA conversion and PE section reads |
| `game_manifest_debug.py` | The optional PDB/DWARF backend interface, LLVM tool discovery and degradation when debug information is unavailable |
| `game_manifest_pdb.py` | CodeView/PDB types, fields, functions, globals and MSVC vtable records from `llvm-pdbutil` |
| `game_manifest_dwarf.py` | DWARF types, fields, functions, globals and Itanium vtable records from `llvm-dwarfdump` |

## Working on the code

| Tool | What it does |
|---|---|
| `check-build-tools.py` | Checks this file's groups (above) |
| `format.py` | Formats `src/` and `port/` with clang-format 21.1.8 and the repository's `.clang-format` (LLVM's style, #5854); `--check` is the `format` job of gates ([CONTRIBUTING.md](../CONTRIBUTING.md#code-style)) |
| `check-system-calls.py` | Fails when `src/Game` outside `src/Game/win/` includes an operating system's header or calls one of its functions by name (#6143, [docs/code-style.md](../docs/code-style.md#no-system-calls-in-srcgame)); the DirectSound device units and RenderWare's Direct3D 9 code are allowed theirs, each named with its reason. The `format` job of gates runs it |
| `tidy.py` | Runs clang-tidy 21.1.8 with the repository's `.clang-tidy` over a Linux port build's units of `src/` and `port/` (#5854); the second half of the `static-analysis` job of gates ([CONTRIBUTING.md](../CONTRIBUTING.md#code-style)) |
| `playtest.py` | Plays a Windows build under wine with scripted keys (`tools/playtest/`: the default script and the ALSA settings) |
| `bench.py` | The Linux port's frame-time benchmark (perf1): fixed scenes (downtown LS, Grove Street, a fly-over, SF downtown, the LV strip at night, a freeway, Chiliad) at a fixed resolution, clock, weather and settings (the player's sa.ini, read only, by default), several runs each in a headless sway with scratch folders and no input devices, serialised by the GPU lock and redone when another game instance ran meanwhile; the median frame time and its spread, Idle's phases, the main thread's CPU and waits, draws a frame and the GPU's busy percentage (`run`, `report`); `--perf` profiles the measured part; `menu` measures the main and pause menus' frame rate. Needs a build with the scene hook (`port/linux/tools/scene-hook.patch`) for `run`. `run --ssh` measures the Windows exe on a Windows PC over ssh (perfwin1), with `bench-run.ps1`, and `shots --ssh` takes its pictures there |
| `bench-run.ps1` | bench.py's run on a Windows PC (`run --ssh`): copied there by bench.py, it starts the hooked exe in the logged-in session (a scheduled task), waits for the hook's markers with time limits, samples the game's GPU load by adapter and the CPU's clock (WMI), and stops the game by its PID; never a second try |
| `cheat-keys.py` | Writes `src/Game/Control/CheatKeys.h` |
| `model-ids.py` | Writes `src/Game/Core/ModelIds.h` from the game's data files |
| `vendor-thirdparty.py` | Re-creates a library of `thirdparty/` from its release, or diffs it |
| `save-layout.py` | Writes `src/Game/SaveLoad/SaveLayout.cpp`, the save format's layout checks (#5854, [docs/saves.md](../docs/saves.md)): the size and every member's offset of each structure the save code writes whole, from clang's layouts of an i386 port build (`--check-ms` checks MSVC's rules agree), and the bit-fields' table `gta_sa --save-roundtrip` tests; only for a change of the format on purpose |
| `save-roundtrip.py` | The save format's round trip (#5854, [docs/saves.md](../docs/saves.md)): `codec` (CI's, no game files) puts `tests/saves/`' reference saves through `gta_sa --save-roundtrip` and compares each block with the save and with main's (`tests/saves/roundtrip.txt`); `full` loads and saves them in a build with the scene hook on the game's files (`tests/saves/full.txt`); `generate` makes the reference saves |
| `bare-literals.py` | Counts the bare numeric literals left in `src/` by #4452's categories, per directory or file (`--per-file`, `--list`), for its named constants |

## The project's upkeep

| Tool | What it does |
|---|---|
| `build-scm.py` | The game's scripts from source (#5055): builds `scm/compiler` (sa_script_compiler's Linux command line) and compiles `scm/sources` (sa_scm_sources) into `build/scm/main.scm` and `script.img`; `--check` holds the base (`scm/base-commit`) to the 1.0 files |
| `data-files.py` | The game's data files with fixes (#5955: only the changed ones, each whole), as sa_data_files keeps them: two gtasamf resource packs (`resourcepacks/`, text data files and archive entries) and sa_modern's own new files: `--check` holds `datafiles/sources`' base (sa_data_files, `datafiles/base-commit`, tag `pc-1.0`) to PC 1.0's files (its `originals.sha256`), archive entries' bases to `archives.sha256`, the texts' bases (`datafiles/text-base-commit`) to PC 1.0's `.gxt` files, and the tree to only changed files; `--stage DIR` copies the packs and the other changed files for the releases and compiles the whole texts into `text/` (the changed tables and the bases' others); `--diff` shows each against its base (a binary IPL as its records); `--fixes` lists the fixes |
| `binipl.py` | A binary IPL (gta3.img's streamed `*_stream<n>.ipl`) as text: `dump` (sa_data_files' git diff driver, and `data-files.py --diff`'s), `decode` and `encode` back, byte for byte for every PC 1.0 entry |
| `ps2-tables.py` | The PS2 asset set's tables (#5949): `pc --game DIR` writes `assets/data/pc-map.txt` (PC 1.0's model names, ids and draw distances, IPL slots and the text IPLs' buildings and dummies at their pool indices: names, ids and positions only), from sa_data_files' base and a PC 1.0 folder's images; `disc --disc DIR` writes `src/Game/Core/PS2DiscFiles.h` (the disc's map files' SHA-1s); `--check` (gates) holds the table to PC 1.0's text files |
| `prelit-models.py` | Writes sa_data_files' `data/prelit_buildings.dat` (#5993): PC 1.0's world models with prelight-only atomics and no pipeline plugin that the PS2 draws with a building pipeline (its DFFs' right-to-render plugin), from a PC 1.0 folder's and the PS2 disc's `gta3.img` and `gta_int.img`, read only; `--check`, `--list` |
| `pad-glyphs.py` | The pads' button glyphs (#5634), drawn from shapes and a stroke font of its own: `--txd` writes them as `assets/models/padbtns.txd`, which the releases ship (one texture per pad family), `--sheets` and `--mock` the review images; also the PS2 menu style's controller diagrams (#5680, one per pad kind, in the same file; `--diagram-mock`); needs Pillow |
| `missing-textures.py` | The models in a game folder whose materials name a texture their TXD (and its `txdp` parents, or vehicle.txd for vehicles and upgrades) doesn't have, which the game draws untextured, as a Markdown table with where each name is if anywhere (#5731); `--plan PLAN` writes #5731's fixes the data can carry (copies, `txdp` parents, typo renames) for `rwassets.py apply` |
| `rwassets.py` | RenderWare texture dictionaries and models of the archives: `dump` (sa_data_files' git diff driver for `.txd`/`.dff`, and `data-files.py --diff`'s), `txd-add` (textures copied whole), `txd-new`, `dff-retexture` (a material's texture renamed), `apply` (a `missing-textures.py --plan`) |
| `font-metrics.py` | The text's faces measured (#5865, docs/fonts.md): each face's traced cap height and baseline from `fonts.txd`, its base fonts' em and the stretch that fits them to `fonts.dat`'s widths, and how far their advances are after the fit; `--strip` draws both sources side by side; needs Pillow and freetype-py |
| `gxt.py` | The game's GXT texts: `decompile` a PC `.gxt` into one UTF-8 source per table, `compile` / `build` them back (byte for byte for PC 1.0's), `hash` a key's name; written from `src/Game/Text` |
| `test_gxt.py` | `gxt.py`'s tests (`python3 -m unittest discover -s tools -p test_gxt.py`; the real files' round trip only with `deps/game/text`) |
| `test_game_manifest.py` | The manifest renderer, parser and optional real-DWARF integration tests (`python3 -m unittest -v tools/test_game_manifest.py`) |
| `release-notes.py` | A release's notes from git's history and `gh`: the fixes, the script fixes (`scm/sources`' commits after its base), the data fixes (`datafiles/sources`' after its base), the ports' changes, the build's and tools' since the previous tag, each with its pull request |
