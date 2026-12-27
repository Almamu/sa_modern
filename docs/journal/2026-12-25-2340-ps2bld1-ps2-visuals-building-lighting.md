# 2026-12-25: PS2 Visuals, building lighting: the PS2's building colour, day/night mix, env map and UV passes (ps2bld1, #5791)

#5791's "Building lighting" group, under the PS2 Visuals row (#5855, off by default). Draft for the user to test.

**Learned** (gtasa-ps2-matching: `BuildingPipelines.dsm`'s VU1 programs vu_005D5AA0 and vu_005D8150,
`MBR/PS2BuildingBridge.h`, `MBR/CustomBuildingPipeline.cpp`'s instance and bridge callbacks,
`CustomBuildingRenderer.cpp`'s `UpdateBuildingAmbientColours`, `BuildingEnvMapPipelinePS2.{cpp,dsm}`,
`BuildingUVAPipelinePS2.{cpp,dsm}`, RenderWare's `SkyUploadSurfaceProperties`, which uploads ka x 255.00001):
- The VU's colour is `min(255, ambient x ka x 255 + prelit x matColour x 128.1 / 255)`, the prelit colour kept under
  230 when instanced, and the GS takes the texel times it over 128. With a texture the ambient counts twice and the sum
  goes to 2; untextured it's `min(1, ambient x ka + prelit x mat)`. The ambient is the time cycle's own (no
  `CCoronas::LightsMult`), and no light reaches a building on the PS2.
- PC's data: every building-pipeline atomic met (3,500 over Grove Street and downtown LS) has rpGEOMETRYLIGHT and
  rpGEOMETRYPRELIT and night colours. ka is 1 on every material, and 7 of them have normals. So PC lights them with
  D3D9's fixed function: the prelit colour plus the ambient, at most 1.0. Their entities never get a directional light
  (`CEntity::PreRender` sets bLightObject only off the building pipelines), so "Building directional light" has
  nothing left to remove. PS2 Visuals' path uses no light at all.
- No PC geometry has night colours without prelit ones, so "Day/night geometry selection" changes nothing.
- No building-pipeline material in PC's data has a MatFX environment map or UV transform (0 of 9,945 materials met).
  PC's ~20 env/UVA objects carry no building-pipeline plugin and generic MatFX draws them (ps2mfx1's finding). The PS2's
  own DFFs put them on its day/night building pipe. So the env map rows, the UV animation row and the day/night env PC
  bug change nothing on PC's own files. The code is there for any building-pipeline material that has them (the PS2's
  gta3.img later).
- The PS2 mixes day and night per vertex every frame, and its alpha by the roads' dryness (`1 - CWeather::WetRoads`),
  not the time.
- The PS2 blends a building mesh only for a material alpha under 255 or a texture with alpha. The prelit alpha alone
  never blends one (15 of 2,000 geometries have some).

**Done.** `src/Game/Pipes/BuildingLightingPS2.{h,cpp}` (game code, both renderer sets call it) works out each mesh's
numbers: ambient term, material colour, limit, blending, UV matrix, and the env pass as a `VehicleShinePS2Pass` (the
camera-space normal through the object's matrix, `-scale x n'.xy`, colour `min(255, 192 x shininess) / 128 x
127/128`). It also has the day/night alpha balance and update rule.
- D3D9 (`MBR/CustomBuildingPipeline.cpp`): two vs_2_0 shaders (fxc 10.1 on the laptop, bytecode committed with its
  HLSL) and fixed-function MODULATE2X pixels, then the car pipeline's additive pass for the env map
  (`D3D9DrawShinePassesPS2`, made callable).
- The ports: `SHADERFLAG_PS2BUILDING` (GAMMA's bit, which nothing on PC sets), drawn by `PortPipeDrawMeshPS2Building`.
  It reuses PCEnvU/PCEnvV, so the Vulkan and Metal uniform tables are unchanged. The UV transform goes through the
  texture matrix, and the env map through `PortPipeDrawMeshShinePS2`. The SPIR-V table and Metal's precompile list have
  its 16 sets.
- `nvc`/`UpdateAtomicPrelitColours` (both copies): under PS2 Visuals the colours are made again whenever either balance
  moves a byte step, with no turns of the sixteen, and the alpha by the roads' dryness (a new
  `CDNGeomExtension::m_fCurrentAlphaValue`). Off, PC's rules.
- The PC bug, fixed for both styles: the day/night pipeline's env stage reads D3DTA_TFACTOR (the shininess), not
  D3DTA_DIFFUSE (D3D9 and the ports' copy).

**Checked.** PCSX2 2.8.2 (Vulkan, 3x, 1440x1080 4:3) and the port at 1440x1080, the same fixed camera (PINE) at CJ's
house and down Grove Street, at 00:00, 06:30, 12:00 and 20:30. PS2 Visuals' buildings now take the PS2's hue: at
night the ambient lifts the dark ground and walls toward the PS2's grey-green, and at dusk and dawn they go the PS2's
orange. A brightness gap of 10-20% to PCSX2 stays. It's the base `prelit x texel`, not the ambient: with PCSX2's
colour filter patched out and its building ambient held at 0, 22 and 64 (`UpdateBuildingAmbientColours` stopped), the
PS2's lift per unit of ambient is what this adds (twice PC's), but its zero-ambient night frame is much darker
(ground 6,3,0 against the port's 15,9,3). Vulkan and GL ES 2 on Linux give the same pixels, and Metal on the Mac
gives the same within a few levels. Windows x64 and x86 built on the laptop (D3D9 not run).
