# 2026-12-29: perfwin1, vertex shader constants already set left out (#6005)

**Done**:
- **The constant cache:** `_rwD3D9SetVertexShaderConstant` (d3d9device.c) remembers the 256 float registers and
  sends only the span from the first changed register to the last. A call that changes nothing sends nothing.
  `RwD3D9SetVertexShaderConstant` goes through it with d3d9.h too (rwcore.h), as it already did without.
  `D3D9ClearCacheShaders` forgets the registers, as it does RenderWare's other caches: at the device's start, before
  a Reset, and when the device is handed out.
- **The transform:** PS2 Visuals' building path makes its world × view × projection again only when one of the three
  changed. An atomic's meshes share it.

**Learned**:
- **How many repeat:** D3D9's device-call counts (the scene hook's `$GTASA_SCENE_D3D9_COUNT`) show 70-75% of the
  SetVertexShaderConstantF calls a frame setting exactly what the registers already held, in every benchmark scene.
  That is 1,900 of 2,700 at Grove Street, mostly the building path's 10 registers for every mesh.
