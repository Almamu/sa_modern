# 2026-12-24: RenderWare without its matching-only forms (#5854, clnB)

**Done**
- `src/RenderWare/`: the FAKEMATCH tags and "was FAKEMATCH" notes (37) are gone. The fog setters call
  RwD3D9SetRenderState instead of an invented `__forceinline` copy (#2462); the four cache-clearing helpers return
  nothing (#2167); the vertex shader's first case group is one group, without gotos (#3010); volatile reads
  (#3024), invented brackets (the skin blends #2762/#2715/#2799, the matrix multiply, the morph blends #2265, the spot
  cone #2975), `!= FALSE` and an empty then-arm in PlaneSectorStreamRead (#2864), and RpGeometryStreamRead's
  streamArg copy (#3467) go; the long matching logs (vertex shader lighting, skin matrices, AllInOne, convrt,
  dxttex, bageomet, baclump) with them.

**Learned**
- Units the port builds (bacamera, babinwor, baclump, bageomet, rpmatfx, rpskin) give the same -O2 LLVM IR. The D3D9
  ones, compiled for i686 Windows with mingw-w64's headers, are identical too (convrt, dxttex, AllInOne, effect pipes,
  skin generic and instance) but for the functions rewritten: the vertex shader's generator (the case group) and the
  tangent instancer (the volatile read).
