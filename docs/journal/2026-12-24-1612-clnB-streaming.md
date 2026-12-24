# 2026-12-24: streaming without its matching-only forms (#5854, clnB)

**Done**
- `streaming.cpp` and `Streaming.h`: the FAKEMATCH tags and "was FAKEMATCH" notes (11) are gone. RequestTxd's body is
  in Streaming.h with its siblings (#4199), RemovePathRegion loses its invented `0 ? RemoveScript(...)` arm (#4382),
  RequestModel its dead `if (0) RequestIpl(...)` (#4349); the unit's includes are one block, without the IL-only
  Placeable.h (#4825) and the layout notes; ConvertBufferToObject reads its info through pHasLoaded, as Android's
  does (#2832).

**Learned**
- streaming.cpp's -O2 LLVM IR is identical before and after (the port's build of it), and the 8 scene frames on GLES2
  and Vulkan are within run-to-run noise.
