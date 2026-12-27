#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Nonzero while CRenderer's RenderAlphaEdges draws an entity in its second
   translucent-edge passes. Those passes only need the meshes that can have a
   texel under 255 alpha: fully opaque meshes were already drawn in the
   opaque-texel pass and are rejected by the depth test there. */
extern int CRendererAlphaEdgesPass;

#ifdef __cplusplus
}
#endif
