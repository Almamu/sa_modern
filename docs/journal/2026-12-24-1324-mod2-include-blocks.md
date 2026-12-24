# 2026-12-24: include order that clang-format's sort must keep (#5854, mod2)

**Done**
- Ahead of the LLVM reformat (#5854, phase 1), the includes whose order matters were split into blocks of their own
  with blank lines. clang-format sorts the includes of each block separately (`IncludeBlocks: Preserve`, LLVM's), so
  the sort stays on and these places keep their order:
  - **`<initguid.h>` ahead of the headers whose GUIDs it defines:** AEAudioChannel.cpp (eax.h's EAX 4.0 property
    sets), conversations.cpp (dsound.h's), gamelogic.cpp (d3d9.h's and ddraw.h's), Building.cpp, IplStore.cpp,
    CustomBuildingDNPipeline.cpp (d3dx9.h's) and osw.cpp (control.h's and uuids.h's). Sorted, these headers came in
    ahead of `<initguid.h>`, and their GUIDs would only be declared: link errors on Windows.
  - **`<windows.h>` first:** AEAudioChannel.h, AEAudioHardware.h, controllerconfig.h, crashreport.cpp,
    StencilShadows.cpp, and the ports' files that include it (dshow_ffmpeg.cpp, dinput_port.cpp, osw_linux.cpp,
    movie_null.cpp, tools/dslevels.cpp). Sorted, `<dsound.h>`, `<dinput.h>`, `<shellapi.h>` and the rest came first.
  - **jpeglib.h:** `<stdio.h>` ahead of libjpeg's `<jpeglib.h>`, which uses `FILE` without including it. This is
    the 64-bit ports' path (`GTASA_PORT_IJG_JPEGLIB`), so an i386 build of the sorted tree doesn't show it.
  - **A comment above an include stays with the include it explains:** about 130 places where a comment explains the
    include, or the includes, just below it (most of them notes of the original's layout from the matching work,
    e.g. "Camera.h ahead of what brings in handlingMgr.h"). Each commented include is split from the rest of its
    block, and so are the includes the comment names, wherever the sort would reorder them.
- **How they were found:** the tree was formatted with clang-format 21.1.8 and LLVM's style, and its includes compared
  with main's: every `<windows.h>` and `<initguid.h>` with what comes before it, the order of the `<...>` headers,
  and each comment above an include block with the first include that follows it. With these blank lines, the
  formatted tree has no such change left.

**Decided**
- Blank lines, not `SortIncludes: Never` (the user, 2026-12-24: LLVM's preset as it is) or a `// clang-format off`.
  The SDK headers can't be made self-contained, so a block of their own is the fix.

**Next**
- The reformat itself, once the open pull requests have landed.
