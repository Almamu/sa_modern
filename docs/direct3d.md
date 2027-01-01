# The Direct3D 11 and 12 renderers (Windows)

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
  - Each draw first makes room for everything it writes there (its indices, client-side vertices, disabled
    attributes' values and instance matrices), so the ring is discarded, when it's full, before the draw's writes,
    never between them (#6213: a discard part way through a draw left its earlier writes in the buffer the driver
    had let go, and the draw read whatever the fresh one held).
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

## The shadow map (both)

Shadow Quality High and Very High's shadow map (#6025, [docs/linux-port.md](linux-port.md), docs/settings.md's
`ShadowQuality`) is drawn on Direct3D 11 and 12 as on Vulkan (#6223; until then both drew Medium's shadows there).
Nothing of it is the backends' own: the game sets up the cascades, the casters and the matrices
(`src/Game/Renderer/ShadowMap.cpp`), RWMBR's driver draws the casters into the map's camera texture (all but the flat
overlays, signs and lettering on a wall, which it finds as it instances a model: #6235) and gives the receivers the
map on texture unit 2 (`bawines2.cpp`'s `PortShadowMap...`), and the caster and receiver shaders are the DXBC table's
(`tools/vkspirv.py`'s `shadow_map()` sets, compiled by `tools/dxbc.py` like every other). The map is a render target
like the others: an atlas of the cascades' squares (High's 10240x4096, Very High's 12288x8192), RGBA holding the
packed depth, with a 24-bit depth (`DXGI_FORMAT_D24_UNORM_S8_UINT`), each square drawn through the viewport and
cleared as a quad within the scissor. The receivers read it with their own percentage-closer filter, so neither
backend needs a depth texture or a comparison sampler. As the other render targets it's RGBA16_UNORM with Smooth
Gradients (else RGBA8), as on Vulkan and Metal.

Direct3D 11's samplers are anisotropic on every texture, as Vulkan's and Direct3D 12's (#6223: only the
trilinear-mipmapped ones were, so the map's edges, read at grazing angles, differed from Vulkan's on the GTX 1050).

The performance overlay's Detailed panel times the caster passes on the GPU (#6075's timestamps around the first two
caster passes of a frame, as Vulkan's).

## Frame Pacing (both)

Screen's Frame Pacing (`[Display] FramePacing`, #5588, [docs/linux-port.md](linux-port.md#frame-pacing)) works on
Direct3D 11 and 12 as on Vulkan (`rq/dx/RQDXPacing.h`). Each swap chain is made with DXGI's frame-latency waitable
object and a frame latency of 1: DXGI signals the object each time a present leaves its queue, which the flip model
does as it shows the frame. So:

- with the setting on and Vertical Sync on (and no mailbox), each swap waits after its present, at most 100 ms, until
  its frame is shown (Vulkan's `vkWaitForPresentKHR`), and the game's next frame starts then. At lag 1 (a machine whose
  frames miss their refresh) the wait is the one before the swap's pass, for the frame before;
- a frame limit of the refresh over 2 to 4 (30 or 60 at 120 Hz, 30 at 60 Hz) presents each frame with that sync
  interval, so frames land evenly on the display's own refreshes (Vulkan's timed presents, `VK_EXT_present_timing`);
- three waits in a row that don't come back turn it off until the swap chain is made again, and the log says so;
- without the setting, every swap still waits for a free buffer of the swap chain before its pass (at most a second),
  so at most one frame is queued ahead of the display. Direct3D 11's swap chain didn't have the object before (DXGI's
  default of three frames queued).

The refresh is the window's monitor's (`EnumDisplaySettings`), read at most once a second.

## Direct3D 12

`Renderer=d3d12`, "Direct3D 12" in the device selection window (#6019): `port/linux/renderer/RWMBR/SDK/rq/d3d12`,
written after `rq/vulkan`, in its own set of the Windows exes (`ide/vs2025/rq_d3d12.vcxproj`). It needs a GPU with a
Direct3D 12 driver at feature level 11_0 (the GTX 1050 and the HD 630 have 12_1). `d3d12.dll` and `dxgi.dll` are
loaded when it's chosen, so a start on another renderer never loads them, and the window's note says why it can't
start (no `d3d12.dll`, no feature level 11_0 GPU, no swap chain).

It draws what Direct3D 11 draws, with the same shaders (the DXBC table above, run as shader model 5.0) and the same
rows (GL's, turned the right way up only by the swap). What's its own:

- **Frames:** two in flight, each with its command allocator, a fence value and an 8 MiB ring of upload memory for
  its uniforms, client-side vertices and indices, and uploads. What's destroyed waits for the frames that may use it.
  The resources' states are tracked by the backend, their barriers recorded together before the next draw or copy.
  What's kept for a frame's ring and command list (a shader's uniforms, the client-side vertices' copy, the vertex
  buffers bound) is counted by command list, so a read-back in the middle of a frame (a photo, a screenshot), which
  empties the ring and begins a new list, makes it all again (#6213).
- **Root signature:** one for every pipeline state: b0 the uniforms (a root constant buffer view in the ring), b1 the
  attribute scales (root constants), t1-t3 and s1-s3 one-descriptor tables. Each texture has a slot of the
  shader-visible heap for its life, so a draw copies no descriptors.
- **Pipeline states** are keyed by the shader and what Direct3D 12 has no dynamic state for (blend, depth, stencil,
  culling, winding, depth bias, input layout, target formats and samples). They're kept on disk in two files of the
  cache folder's `d3d12/` (the user folder's `cache\`, README's "Windows: the user files", #6217; it was
  `%LOCALAPPDATA%\gtasa-pc`):
  - `pipelines.bin`, an `ID3D12PipelineLibrary`: a state it has is loaded instead of compiled. A library of another
    driver or GPU is dropped and made again.
  - `pipelines.txt`, the list of the states the draws made, by their shaders' SPIR-V keys and the state. At the next
    start each shader's listed states are made by a warm-up thread as the shader is built, with the back buffer's
    samples and the targets' format as they are then (again when Antialiasing or Smooth Gradients change), so the
    draws find them made. A first start has neither: its states are made at their first draws.
  - Both are written at most every 300 frames and at the end.
- **Buffers** are suballocated from 4 MiB pages (a larger buffer has a page of its own): in the GPU's own memory,
  each buffer's data copied in through the ring, or on an integrated GPU (cache-coherent UMA) in upload memory
  written in place. A buffer that's updated gets a new range; the old one goes back to its page once the frames that
  drew from it are done.
- **The back buffer** is a texture at the video mode's size, multisampled with PC's Antialiasing (resolved where it's
  read), RGBA16_UNORM with Smooth Gradients, at Render Scale's size from the scene's start to its end (then filtered
  into the video mode's), as Direct3D 11's.
- **The swap** is a flip-model swap chain on PC's window (the window layer's full screen, never DXGI's), through PC's
  gamma ramp, FXAA and Smooth Gradients' dither. Vertical Sync is `Present(1)`; without it the present tears where
  DXGI allows tearing, and the frame limiter's mailbox is `Present(0)` without tearing, which a composed flip-model
  window shows at the next refresh.
- **The GPU** is DXGI's first adapter that has Direct3D 12 at feature level 11_0, the one Windows' graphics settings
  (and NVIDIA's Optimus profile for `gta_sa.exe`) put first.

Its environment variables, beside `$GTASA_PORT_TRACE` and `$GTASA_PORT_LOG`:

| Variable | What it does |
| --- | --- |
| `GTASA_PORT_D3D12_ADAPTER=<n>` | runs on DXGI's adapter `n` (0 the first; the trace lists them) instead of the first with Direct3D 12 |
| `GTASA_PORT_D3D12_DEBUG=1` | turns on the Direct3D 12 debug layer (Windows' Graphics Tools feature) and DXGI's debug factory; its errors and warnings go to the log (the first 500), read at each swap and when the device is lost (#6213) |
| `GTASA_PORT_D3D12_DEBUG=2` | the debug layer with GPU-based validation (much slower) |
| `GTASA_PORT_D3D12_STATS=1` | a line a frame in the log: its draws, barriers, pipeline states made at a draw and ring bytes; each state made at its draw with its time; the pipeline library's size at the start and the warm-up's count and time |
