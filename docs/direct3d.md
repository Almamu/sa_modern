# The Direct3D 11 renderer (Windows)

`Renderer=d3d11`, "Direct3D 11" in the device selection window (#6018): a render queue backend of RWMBR's driver,
`port/linux/renderer/RWMBR/SDK/rq/d3d11`, beside OpenGL (GL ES 2 on WGL), Vulkan and macOS's Metal. PC's own
Direct3D 9 driver stays as it is. It needs Windows 10 or later (Windows 8's runtime works, without tearing) and a GPU
of Direct3D feature level 11_0. When it can't start, the window's note says why: no `d3d11.dll`, no feature level 11_0
device, no 11.1 runtime (constant buffers bound at an offset), no swap chain. Nothing of `d3d11.dll` or `dxgi.dll`
is imported, so a start on another renderer never loads them.

## How it draws

It's written after `rq/metal`, the other renderer with a state-object API, and draws what the others do:

- **Shaders** are the precompiled DXBC table's (`port/windows/renderer/dx_dxbc_table.cpp`, `rq/dx/RQDXBC.h`), shader
  model 5.0, made by `tools/dxbc.py` from the Vulkan backend's GLSL, through SPIRV-Cross's HLSL and Microsoft's
  `d3dcompiler_47.dll` ([ide/README.md](../ide/README.md)). Nothing is compiled at run time. A flag set that isn't in
  the table gets no shader: its draws are skipped, said in the log once, and kept in `d3d11-missing-shaders.txt` in
  the game's folder, which `tools/vkspirv.py --merge` reads. Direct3D 12 (#6019) uses the same table.
- **Rows:** as on Metal, the images keep GL's row order. Each vertex's y is flipped in the shaders, so a render
  target's first row is GL's bottom one, viewports and scissors have GL's numbers, and only the swap's pass turns the
  back buffer the right way up.
- **The uniforms** are one constant buffer for both stages, the Vulkan block's std140 layout. Each draw's copy goes
  into a dynamic ring and is bound at its offset (`VSSetConstantBuffers1`).
- **Vertices:** each attribute has its own input slot. Client-side vertices and indices go into a dynamic geometry
  ring. Direct3D has no triangle fans: fans and quads become index lists. 8-bit indices are widened to 16.
  - Direct3D has no 3-component 8- or 16-bit formats: those are read as 4.
  - It has no integer-as-float formats either (GL's non-normalised integers, D3D9's `UBYTE4`). Such an attribute is
    read as UNORM or SNORM, and the shader scales it back (`b1`, `RQAttribScale`), exactly.
- **States:** blend, depth-stencil, rasterizer and input layouts are made once each and cached by their description.
- **Textures:** 8888 as it is; 888, the 16-bit formats and luminance are widened to 8888; DXT1/3/5 are BC1-3.
  - A top level that isn't whole 4x4 blocks is decompressed, because Direct3D refuses such BC textures.
  - DXT1's three-colour blocks keep BC1's transparent black, as PC's Direct3D 9 shows them. GL's RGB DXT1, which
    Vulkan and Metal follow, makes them opaque.
- **The back buffer** is a texture at the video mode's size: multisampled with PC's Antialiasing and resolved where
  it's read, 16 bits a channel with Smooth Gradients.
  - The camera's copies into textures (the post effects, PS2 Visuals') are draws of the back buffer.
  - glClear of a part of a target is a quad.
- **The swap** is a DXGI flip-model swap chain on PC's window, through PC's gamma ramp, FXAA and Smooth Gradients'
  dither, as the other backends' swaps.
  - Vertical Sync waits for the refresh.
  - Without it the present tears where DXGI allows tearing; the frame limiter's mailbox (a limit above the refresh)
    shows the newest frame at each refresh.
  - The full-screen modes are the window layer's (`window_win32.cpp`), never DXGI's exclusive full screen, so screen
    capture sees the game.
- **The GPU** is the default adapter, the one Windows' graphics settings (and NVIDIA's Optimus profile for
  `gta_sa.exe`) give the game.

`$GTASA_PORT_D3D11_DEBUG` turns the Direct3D debug layer on (the Windows SDK's, or Windows' Graphics Tools feature);
`$GTASA_PORT_TRACE` and `$GTASA_PORT_LOG` work as for the other renderers.
