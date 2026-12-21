# 2026-12-21: RenderWare's placeholder names (names1, group G of #5752)

## Done

- Ported group G of gtasa-windows-matching's placeholder renames (51ca214fb): RpWorldClumpExt's `unk4` (renderFrame),
  rpWorldObjGlobals' `unk8` (frustumRenderFrame), palquant.c's `sub_80ba30_inline` (StatsSub), and d3d9raster.h's
  comment on `pad02`. It applied without conflicts; nothing skipped.
- Only names: RenderWare's structures keep their layout (task rule for #5752: RW and D3D9 structures never change).
