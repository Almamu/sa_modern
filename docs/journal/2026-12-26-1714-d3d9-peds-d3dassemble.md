# 2026-12-26: peds and CJ invisible or stuck together on Direct3D 9: `d3dcompiler_43.dll` missing

**Report:** all peds, including CJ, aren't drawn in cutscenes or at the start of the game; when peds spawn they
are invisible or their renders are all at one point, floating, and change colour. Windows 10 LTSC (19044), NVIDIA
GeForce 310M (driver 21.21.13.4201), Direct3D 9 renderer (`Renderer=d3d9` in `sa.ini`), official v0.3.2 x64 build,
stock PC 1.0 models.

**Cause:** `_rpD3D9GenerateVertexShader` (`src/RenderWare/driver/d3d9/d3d9vertexshader.c`) assembled its shaders
with `D3DXAssembleShader` from the bundled `D3DX9_43.dll`. That function forwards to `D3DAssemble` in
`d3dcompiler_43.dll`, a legacy DirectX runtime file that clean Windows 10/11 doesn't have (Windows 10's inbox
compiler is `d3dcompiler_47.dll`). On the reported laptop, with a test program using the bundled `D3DX9_43.dll`,
`D3DXAssembleShader` with a valid `vs_2_x` shader and `D3DXSHADER_SKIPVALIDATION` (`2`) returned `0x8007007e`
(`ERROR_MOD_NOT_FOUND`, no error text); the call's result was ignored, so no vertex shader was created and the
D3D9 skin pipeline drew the peds/CJ wrongly (or not at all). The earlier #4982 flag bug is not this: the installed
v0.3.2 exe already passes `2` to `D3DXAssembleShader`, and the old 9.0b value (`4`) fails with
`D3DERR_INVALIDCALL` as before.

**Fix:** `rpD3D9AssembleShader` in `d3d9vertexshader.c` first loads `d3dcompiler_47.dll` (present on Windows
10/11, x86 and x64) and calls its exported `D3DAssemble` with the same source and flags; if that library or
export can't be loaded it falls back to `D3DXAssembleShader`. On the same laptop, `D3DAssemble` from
`C:\Windows\System32\d3dcompiler_47.dll` returned `S_OK` for the test `vs_2_x`, `vs_2_0` and `vs_1_1` shaders
and `IDirect3DDevice9::CreateVertexShader` accepted the bytecode. No new DLL is needed beside the exe.

**Checked:** the CI `verify` workflow built the branch (Windows x64 and x86, format, static analysis, gates).
The Windows x64 artifact (`7fb53dab5`) was installed in the test game folder and run on Direct3D 9 at 800x600
windowed on the same laptop: the new game's intro cutscene drew CJ, Sweet, Ryder and the peds outside the car
correctly, with their skins textured and no longer invisible, stacked, floating or colour-changing. The
Windows x64 and x86 builds and `gates` passed; both macOS jobs timed out on GitHub's runners (not related to
this Windows-only file).
