# 2026-12-24: RwStuff and Pipes without their matching-only forms (#5854, clnB)

**Done**
- `src/Game/RwStuff/`, `src/Game/Pipes/` and the port's copy of the car env map pipeline: the FAKEMATCH tags and
  "was FAKEMATCH" notes (37) are gone. Dead code: CreateTxdImageForVideoCard's image builder (#4216, its two
  allocations kept), the uncalled `fuckoff` and its windows.h (#2926), `memoryMgrUnreferencedWord`. IL-only
  includes: lights, handy, CarFXRenderer, the building pipelines, the plants' overlay (#4979, #4955, #4966, #4918).
  handy.cpp reads handy.h and 2DEffect.h first and calls RpGeometryGetNum2dEffects (#4955). Plain code:
  GetTexturePoolsMemoryUsed's loop (#2035), IsEnvirinmentMappingSupprted's tests (#2637), the raster target's walk
  (#2892), the fill reading the depth through `raster` (#2726), one write in pluginEnvMatStreamWriteCB (#2390), no
  `pNew` locals (#2387) or `== true` (#1691), no RwInt16 cast on the mip test or format local (#2670), the grass
  bend's bracket (#3136), and the logs and notes that only explained the match.

**Learned**
- The port's units give the same -O2 LLVM IR before and after (MemoryMgr.cpp and handy.cpp differ only by the removed
  dead definitions and a declaration's place; the port's env map copy by an equivalent select). The Windows-only units
  compiled for i686 Windows (clang, mingw-w64's headers) differ only in the functions rewritten: D3D9RasterClearGeneric,
  rwD3D9RasterCopyQuad and GetTexturePoolsMemoryUsed.
