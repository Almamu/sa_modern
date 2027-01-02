# Third-party code

Library code the game links is built or taken from the library itself, not decompiled. (The matching decompilation's
records of where each library's code and data sit in the original exe are
[gtasa-windows-matching](https://github.com/Almamu/gtasa-windows-matching)'s.)

## Vendored: committed under thirdparty/

The three open-source libraries are compiled from their upstream release's files, committed byte for byte under
`thirdparty/`, as gtasa-android does. Nothing of them is downloaded.

| Library | Folder | In the exe | Compiled with |
|---|---|---|---|
| zlib 1.1.3 | `thirdparty/zlib-1.1.3` | RenderWare's rtpng, 7cfe00-7eb5c0 | VC6 SP5 + Processor Pack, RenderWare's flags (`/O2 /Gy /GX /MT /G5 /Ob2`) |
| libpng 1.0.12 | `thirdparty/libpng-1.0.12` | RenderWare's rtpng, 7cfe00-7eb5c0 | VC6 SP5 + Processor Pack, RenderWare's flags and libpng's configuration |
| IJG libjpeg 6b | `thirdparty/jpeg-6b` | the game's, 5c26b0-5d0240 | cl 13 (the game's), as C++ |

- **Upstream only.** Each folder has the sources the exe has code of, the headers they include and the licence, and
  a `VENDOR.md` with the release's URL and sha256 and what was taken and left out. `.gitattributes` keeps git from
  converting their line endings.
- **Our changes are patches**, in `thirdparty/patches/<folder>/`: headers that go next to the library's files
  (libjpeg's `jconfig.h`, libpng's `pngrwreal.h`) and unified diffs (`*.patch`). libjpeg's are its configuration and
  the game's two changes; libpng's are RenderWare's float to int conversion. zlib has none.
- **Compiled from checked-in copies** (#4817): `thirdparty/prepared/<folder>/` is the folder's `.c` and `.h` files with
  the headers added and the diffs applied, written by `tools/libsource.py` (run as a script; `--check` compares, and
  `verify.yml` runs it). The Windows exes (ide/vs2025's libjpeg, libpng and zlib projects) and the Linux and macOS port
  (`port/linux/tools/thirdparty.py`) compile these files; zlib is compiled from `thirdparty/zlib-1.1.3` as it is. The
  diffs stay as the record of what changed. Don't edit the copies: change a patch and run `tools/libsource.py`.
- **Checking or updating a folder:** download the release from the URL in its `VENDOR.md` and run
  `tools/vendor-thirdparty.py <tarball>`. It tells the release by its sha256, reads the files out of it as data
  (nothing in it is run) and diffs them with the folder; `--update` writes them over it instead, keeping `VENDOR.md`.

## Headers for the Windows exes' renderers

The headers the Windows exes' OpenGL and Vulkan renderers compile against (`rwmbr.vcxproj` and the backends' projects, #4713), committed
so that a Windows machine with only Visual Studio has them.
Each folder's `VENDOR.md` gives the upstream commit, the files taken (only the ones the build includes) and their
sha256; the files are byte for byte upstream's, with their licence headers.

| Headers | Folder | Upstream | Licence |
|---|---|---|---|
| GL ES 2, EGL, KHR | `thirdparty/khronos` | OpenGL-Registry `6af574a1`, EGL-Registry `aa39a347` | MIT (`gl2.h`, `gl2ext.h`, `khrplatform.h`), Apache-2.0 (`gl2platform.h`, `egl.h`, `eglplatform.h`) |
| Vulkan 1.4.357 | `thirdparty/vulkan-headers-1.4.357` | Vulkan-Headers `v1.4.357` (`e3b1eec0`) | Apache-2.0 OR MIT |

## Libraries for the Windows exes

The libraries the Windows exes (`ide/README.md`, #4835) compile as static-library projects of the solution, for Win32
and x64, in place of the Ogg Vorbis 1.0.1 SDK's 32-bit `vorbisfile.lib` (the game's `vorbisFile.dll`). Each folder's `VENDOR.md` gives the release's URL, sha256 and
what was taken; the files are byte for byte upstream's, and `tools/vendor-thirdparty.py` checks them against the
release's tarball. The Linux port takes its system's libogg and libvorbis instead.

| Library | Folder | Upstream | Licence |
|---|---|---|---|
| libogg 1.3.6 | `thirdparty/libogg-1.3.6` | Xiph's `libogg-1.3.6.tar.gz` (16 June 2025) | BSD-3-Clause |
| libvorbis 1.3.7 | `thirdparty/libvorbis-1.3.7` | Xiph's `libvorbis-1.3.7.tar.gz` (4 July 2020): the decoder and `vorbisfile`, no encoder | BSD-3-Clause |

## Libraries for every port and the Windows exes

The text's base fonts (#5865, [docs/fonts.md](fonts.md)): FreeType, compiled from these files as a static library by
the ports' CMake and `ide/vs2025/freetype.vcxproj`, with our options and module list in `thirdparty/freetype-config/`.
The folder's `VENDOR.md` gives the release and its sha256; the files are byte for byte upstream's, and
`tools/vendor-thirdparty.py` checks them against the tarball.

| Library | Folder | Upstream | Licence |
|---|---|---|---|
| FreeType 2.14.3 | `thirdparty/freetype-2.14.3` | savannah.gnu.org's `freetype-2.14.3.tar.xz`: the TrueType driver, sfnt and the smooth renderer | FreeType License (`docs/FTL.TXT`; or GPLv2) |

The vector map and icons (#5977, [docs/vector-art.md](vector-art.md)): lunasvg, an SVG renderer, and plutovg, the 2D
rasteriser it bundles, compiled from these files as a static library by the ports' CMake and
`ide/vs2025/lunasvg.vcxproj`. The folder's `VENDOR.md` gives the release and its sha256; the files are byte for byte
upstream's, and `tools/vendor-thirdparty.py` checks them against the tarball.

| Library | Folder | Upstream | Licence |
|---|---|---|---|
| lunasvg 3.5.0, with plutovg 1.3.1 | `thirdparty/lunasvg-3.5.0` | sammycage/lunasvg `v3.5.0`, GitHub's tag archive (plutovg in its `plutovg/`) | MIT, both; plutovg's `plutovg-ft-*` files under the FreeType License (`plutovg/source/FTL.TXT`) |

## ReShade, for the Linux port's Vulkan renderer and the Windows exes

ReShade (embedded, #6241, [reshade.md](reshade.md)): ReShade 6.9.1's runtime, overlay, add-on manager, effect compiler
and Vulkan and OpenGL backends, compiled by `port/linux/reshade/reshade.cmake` into the Linux x86-64 port, with no
hook (no MinHook) and the port's own Win32 names; and its runtime, overlay, add-on manager, effect compiler and
Direct3D 11, Direct3D 12 and Vulkan backends, compiled by `ide/vs2025/reshade.vcxproj` into the Windows exes (its
ImGui and stb names its own, `port/windows/reshade/`, tools/reshadewin.py's). Each folder's `VENDOR.md` gives its commits, archives and sha256s;
the files are byte for byte upstream's, and `tools/vendor-thirdparty.py` checks them against the archives (ReShade's
and each submodule's, into its `deps/` folder). Our changes are `thirdparty/patches/reshade-6.9.1/`'s eight patches,
which `tools/libsource.py` applies into `thirdparty/prepared/reshade-6.9.1/` (only the files they change, and
`include/` whole, its headers including each other by quoted names); the build puts it ahead of the folder. Its
warnings are its own (`-w`, as the other libraries'); the host's files take the port's.

| Library | Folder | Upstream | Licence |
|---|---|---|---|
| ReShade 6.9.1 | `thirdparty/reshade-6.9.1` | crosire/reshade `5d48777a` (v6.9.1) | BSD-3-Clause (the API headers BSD-3-Clause OR MIT), © Patrick Mours |
| Dear ImGui (docking) | `thirdparty/reshade-6.9.1/deps/imgui` | ocornut/imgui `144727fa` | MIT |
| stb_image, stb_image_write, stb_image_resize2 | `deps/stb`, `deps/stb_image_resize` | nothings/stb `6b5799ba`, nothings/stb_image_resize `a4f303e3` | MIT or public domain |
| UTF8-CPP | `deps/utfcpp` | nemtrif/utfcpp `3218d78a` | BSL-1.0 |
| SPIRV-Headers | `deps/spirv` | KhronosGroup/SPIRV-Headers `7845730c` | MIT-style (Khronos) |
| Vulkan Memory Allocator | `deps/vma` | GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator `0f1a757d` | MIT |
| fpng | `deps/fpng` | richgel999/fpng `92579654` | public domain (Unlicense) |
| libjxl's simple lossless encoder | `deps/jxl_simple_lossless` | kampidh/simple-lossless-encoder `8dc970fc` | BSD-3-Clause (and libjxl's `PATENTS`) |
| Fork Awesome (the overlay's icons) | `res/fonts/forkawesome.*` | in ReShade | SIL OFL 1.1 |
| DirectX-Headers (the Agility SDK's `d3d12.h`) | `deps/d3d12` | microsoft/DirectX-Headers `4f308ef5` | MIT |
| glad's loader (generated) | `thirdparty/reshade-6.9.1-glad` | crosire/glad `598a6360`, Vulkan-Headers `v1.4.357`'s `vk.xml` | public domain / WTFPL / CC0 (glad's output); Apache-2.0 OR MIT (`vk.xml`), MIT (`khrplatform.h`) |

`res/version.h`, which upstream writes with PowerShell, is written by `reshade.cmake` ("6.9.1 UNOFFICIAL", as
upstream's own unsigned builds say). The Linux releases ship every licence above in `licences/` (`ReShade-LICENSE.txt`
and the others, release.yml), and ReShade's overlay shows them on its About page.

## Header-only libraries for every port and the Windows exes

The ports' log (`port/linux/platform/portlog.cpp`, #5733, [docs/linux-port.md](linux-port.md#the-log)): fmtlog's
per-thread queues and the {fmt} it's built on, header-only, compiled in that one C++17 unit. Each folder's `VENDOR.md`
gives the tag, commit, the archive's sha256 and each file's; the files are byte for byte upstream's, and
`tools/vendor-thirdparty.py` checks them against the archive.

| Library | Folder | Upstream | Licence |
|---|---|---|---|
| fmtlog 2.3.0 | `thirdparty/fmtlog-2.3.0` | MengRao/fmtlog `v2.3.0` (`308b2317`), GitHub's tag archive | MIT |
| {fmt} 11.1.3 | `thirdparty/fmt-11.1.3` | fmtlib/fmt `11.1.3` (`9cf9f38e`), the one fmtlog 2.3.0 pins: `base.h`, `format.h`, `format-inl.h` | MIT (with {fmt}'s object-code exception) |

## Prebuilt, downloaded: the Windows exes' libraries

The Windows exes (`tools/windows.py` and ide/vs2025, x86 and x64) link three libraries dynamically, from their
publishers' Windows builds, listed (URL, sha256, the files taken) in `ide/vs2025/windows-libs.targets`. A build of
the solution (Visual Studio or msbuild) runs that file itself, with MSBuild's `DownloadFile`, `VerifyFileHash` and
`Unzip`, and `tools/windows.py` reads the same list in `tools/windows_libs.py`: either downloads them into
`build/windows-libs/downloads/`, checks each against its sha256 and unpacks what the builds read (headers, import
libraries, DLLs, licences). They're not committed:
they're binaries, and large. Their DLLs go next to `gta_sa.exe`, and the releases ship them with their licences.

| Library | Download | sha256 | Licence | What for |
|---|---|---|---|---|
| D3DX9 (Microsoft.DXSDK.D3DX 9.29.952.8, the June 2010 DirectX SDK's) | https://api.nuget.org/v3-flatcontainer/microsoft.dxsdk.d3dx/9.29.952.8/microsoft.dxsdk.d3dx.9.29.952.8.nupkg (signed by Microsoft) | `ead0906ae8a26c18a7525da7490127a2110f7c58f18293738283e30e97c6ea4b` | Microsoft's (the DLL may be distributed with an application) | RenderWare's D3D9 driver: `D3DXAssembleShader` and six matrix and vector functions; its headers, `d3dx9.lib` and `D3DX9_43.dll` |
| OpenAL Soft 1.25.2 | https://openal-soft.org/openal-binaries/openal-soft-1.25.2-bin.zip (the GitHub release's file) | `67a0c4b800bd860c93c04f38caf8cbe4875f9c84700ac430efc451f70e265434` | LGPL-2.1-or-later (`COPYING`, `LICENSE-pffft`) | the audio device, `port/linux/audio/dsound_openal.cpp`; `soft_oal.dll` kept as `OpenAL32.dll` |
| SDL 2.32.10, development package for Visual C++ (libsdl.org's release) | https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-devel-2.32.10-VC.zip (the GitHub release's file) | `af347939395a58b365846aaea27391e69f9ec9d4dd650d6ac40802159b418a6e` | zlib (`LICENSE.txt`) | the pads: SDL's game controllers, `port/linux/platform/pads_sdl2.cpp` (the ports' too); its headers, `SDL2.lib` and `SDL2.dll`, delay-loaded |
| FFmpeg 8.1.3, x64 (libFFmpeg-lite.lgpl2.native 8.1.3 on nuget.org: Nicolas Noble's MinGW build for PCSX-Redux, LGPL shared) | https://api.nuget.org/v3-flatcontainer/libffmpeg-lite.lgpl2.native/8.1.3/libffmpeg-lite.lgpl2.native.8.1.3.nupkg | `bda6aeb4af3239cfa3780755c42da6d4b945cae68bffb45cb2d1cda2559280f8` | LGPL-2.1-or-later (the package has no licence file: FFmpeg 8.1.3's `LICENSE.md` and `COPYING.LGPLv2.1` are in `ide/vs2025/licences/ffmpeg-x64/` as `FFmpeg-LICENSE.md` and `FFmpeg-COPYING.LGPLv2.1`); `libwinpthread-1.dll`, MinGW-w64 8.0.0's, MIT-style (`winpthreads-COPYING` there) | the user tracks, `port/linux/audio/usertracks_ffmpeg.cpp`: avformat, avcodec, avutil, swresample, and `libwinpthread-1.dll`, which avcodec and avutil load |
| FFmpeg 8.1.3, x86 (the same package's Win32 build) | the same URL | the same | LGPL-2.1-or-later, as x64 (`ide/vs2025/licences/ffmpeg-x86/`); `libwinpthread-1.dll` as x64; `libgcc_s_dw2-1.dll`, GCC 10's runtime, GPL-3.0-or-later with the GCC Runtime Library Exception 3.1 (`libgcc-COPYING3`, `libgcc-COPYING.RUNTIME` there) | the same, for x86, and the two MinGW runtime DLLs its DLLs load |

nuget.org never deletes a package version (an owner can only unlist one, and its download URL keeps working), so
FFmpeg's pin stays put. Until 2026-12-24 x64's was BtbN's FFmpeg-Builds, whose 2026-12-02 autobuild had gone (BtbN
keeps the last 14 daily builds and each month's last build for two years, nothing for good), and x86's was FFmpeg 6.0
from sudo-nautilus/FFmpeg-Builds-Win32's `latest`, a tag that could be moved. Should a download go or change (the
sha256 is checked), the build stops with its URL: then move the pin to another build of the same libraries (the user
tracks use FFmpeg's API since 5.1) and update `ide/vs2025/windows-libs.targets` and this table.

Nothing proprietary is used to build any more (2026-12-07): until then `deps/` (the toolchain zip) had VS.NET 2002's C
runtime and `rc.exe`, the Platform SDK, the DirectX 9.0b, QuickTime 6, Windows Media Format 9, Ogg Vorbis and EAX
SDKs, and RenderWare 3.6's SDK headers, which the matching build ([gtasa-windows-matching](https://github.com/Almamu/gtasa-windows-matching))
still uses. The Windows exes take the Windows SDK's DirectX headers and libraries, D3DX's package above, FFmpeg's user
tracks in place of QuickTime and Windows Media, OpenAL Soft in place of DirectSound and EAX (with sa_modern's own
minimal `src/Game/Audio/eax.h`), and RenderWare's headers are sa_modern's own ([renderware-headers.md](renderware-headers.md)).

## Fixes from SilentPatch

Some fixes of PC's own bugs come from SilentPatch for GTA San Andreas, by Adrian Zdanowicz (Silent), used with his permission
(the user, 2026-12-04) and under its MIT licence, kept in `thirdparty/silentpatch/LICENSE` (from
https://github.com/CookiePLMonster/SilentPatch, `LICENSE` on master). SilentPatch patches the released exe at run time;
here a fix is rewritten as plain source, with no hooks or byte patches (until 2026-12-07 under `GTA_FIXES`, so that
the matching builds were unchanged).

- **Each fix is credited where it is:** a `// Fix from SilentPatch (MIT, by Silent): <what>` comment at the code, and
  "from SilentPatch" in its pull request and in its entry on the wiki's
  [Fixes](https://github.com/Almamu/sa_modern/wiki/Fixes) page.
- **Only SilentPatch, only for fixes.** The decompiled code comes from the Android decompilation and our own reversing
  alone, and no other fix or patch project, mod or decompilation is a source.
