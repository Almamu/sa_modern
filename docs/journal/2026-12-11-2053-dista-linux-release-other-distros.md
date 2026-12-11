# 2026-12-11: the Linux release starts on Fedora, Arch, openSUSE and Debian 13 (#5663)

**Done** (distA, zsrv's agent). A player on Nobara (Fedora 44) reported that v0.2.4's `gta_sa` stopped at
`libshaderc.so.1: cannot open shared object file` with shaderc installed. The release is built on Ubuntu 24.04
and linked against Ubuntu's names. In clean containers with each distribution's runtime packages, v0.2.4's `ldd` showed:

| distro | missing |
|---|---|
| Fedora 44 (FFmpeg 8.1, shaderc 2026.1) | `libshaderc.so.1`, `libavformat.so.60`, `libavcodec.so.60`, `libavutil.so.58`, `libswscale.so.7`, `libswresample.so.4` |
| Arch (FFmpeg 9.1) | the same six |
| openSUSE Tumbleweed (FFmpeg 9.1; it has 7 and 8 too, not 6) | the same six |
| Debian 13 (FFmpeg 7.1) | the five FFmpeg ones |
| Ubuntu 24.04 | none |

Debian and Ubuntu rename shaderc's library `libshaderc.so.1`. Upstream, Fedora, Arch and openSUSE ship
`libshaderc_shared.so.1`. FFmpeg's sonames follow its major version.

- **shaderc:** the Linux builds now use the precompiled SPIR-V table that the Windows exes have used since #4724
  (`port/windows/renderer/vk_spirv_table.cpp`, now in `RQ_VULKAN_SOURCES`). A source the table lacks comes from the
  cache on disk or from shaderc, which is loaded with `dlopen` at that moment (`libshaderc_shared.so.1`, then
  `libshaderc.so.1`) and never linked. Building no longer needs shaderc either. hitchA's `WarmShaderCompiler` is gone,
  because no start compiles anything.
- **FFmpeg:** `platform/ffmpeg_runtime.{h,cpp}` loads the five libraries of the build headers' major version, each at
  least the headers' version, at first use, along with the functions the movie and user-track units call. Each
  function is a macro for its pointer, so the units' code is unchanged. When anything is missing, the log says so once,
  `CoCreateInstance` makes no graph (the movies are skipped), and `loadQuickTime`/`loadWmvcore` are false (PC's own code
  then leaves out MP3/AAC/WMA tracks). macOS and Windows still link FFmpeg.
- CI (`linux-port.yml`) and `release.yml` fail if `gta_sa` lists shaderc or FFmpeg as NEEDED. Their Ubuntu package
  lists drop `libshaderc-dev`.

**Learned**

- The table covers the Linux path: the flag sets come from `gl2toes2` (`EmuShader::AssignShader`), which is the same
  code over every backend and platform. A Vulkan run of the scene set on RADV with an empty cache made 0 compiles,
  never loaded shaderc, and passed `vkspirv.py --check` on every set logged (the PR has the table).
- A nix build doesn't pass FFmpeg's `-L` to the linker any more, so the nix wrapper puts no RUNPATH for it. CMake now
  adds the runtime-loaded libraries' folders outside `/usr/lib` and `/lib` to the RUNPATH, so `dlopen` finds the
  shell's. `BUILD_RPATH` had no effect in the nix shell, so the code uses `-Wl,-rpath`.
- A minimal LGPL FFmpeg 6.1 (only the decoders and demuxers the game uses, plus swscale and swresample) is 3.3 MB
  stripped and 1.0 MB xz. Ubuntu's own FFmpeg 6 is 21 MB, 168 MB with its dependency closure, and is built with
  `--enable-gpl`. BtbN's Linux LGPL shared builds are about 48 MB (x86-64) and 42 MB (arm64) as tarballs, with no
  i386 build.

**Decided:** no FFmpeg is bundled. Whether the release should ship its own is Almamu's decision, and the options are on
#5663.

**Next:** a check on Nobara from the reporter, once a release has this.
