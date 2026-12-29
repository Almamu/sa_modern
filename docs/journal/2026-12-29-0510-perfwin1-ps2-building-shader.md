# 2026-12-29: perfwin1, PS2 Visuals' building shader kept bound (#6005)

**Done**: `D3D9RenderBuildingPS2` (CustomBuildingPipeline.cpp) no longer sets the NULL vertex shader after each mesh.
The two building render callbacks set it once after their meshes (`D3D9EndBuildingPS2`) when one of them was drawn
that way. Every other draw in those loops sets its own shader: the shine passes, D3D9RenderPreLit and
D3D9RenderNotLit.

**Learned**:
- **The switch's cost:** each PS2 mesh switched between its vertex shader and the fixed function, about 5,300
  SetVertexShader calls a frame at Grove Street against 3,800 draws.
- **Intel's driver:** it pays dearly for the switch, about 9% of the main thread on the HD 630 (WPR). On NVIDIA it's
  1-2%.
