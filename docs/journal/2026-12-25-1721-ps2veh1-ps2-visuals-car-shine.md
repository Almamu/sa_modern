# 2026-12-25: PS2 Visuals, vehicle shine: the PS2's car reflection and specular passes (ps2veh1, #5791)

#5791's "Vehicle shine" group, under the PS2 Visuals row (#5855). Draft for the user to test.

**Learned** (gtasa-ps2-matching: `VehicleEnvMapPipelinePS2.dsm`'s VU1 program, `MBR/CustomCarEnvMapPipeline.cpp`'s
bridge, `VehiclePipelinePS2_overlay.cpp`):
- Each car mesh is drawn, then its effects follow as extra GS passes: one environment map (the first kind, or the
  "x" texture kind; the first wins) and the specular map. Each pass is the texture times a vertex colour (GS: 128 is
  1.0), added to the frame at ALPHA_2's FIX 127/128, Z-tested, fogged to black (FOGCOL 0). So reflections are added
  at full strength whatever the paint's or glass's alpha.
- Environment map 1: the object-space normal through the clump's matrix and the inverse of a frame turned 33, -33 and
  66 degrees: `u = -sx (n'.x - tx)`, `v = -sy (n'.y - ty)`, with `tx, ty` the vehicle's place (in that frame) in its
  50 x TransScl sector. Fixed to the world, not to the camera. Colour `min(255, 192 x mult x shininess)`.
- Environment map 2 (179 of the 209 PC car models use `xvehicleenv128`): the normal through the clump's matrix plus the
  second texture coordinates: `u = -sx (t.u + n'.x - tx)`, `v = -sy (t.v + (n'.y - ty) ty)` (the VU's own product by
  ty), shininess-scaled like map 1. Its translation is worked out per atomic (the PS2's cache), where PC's was per
  material and froze every vehicle's but the first one's.
- Specular: the normal into camera space by the atomic's matrix, the sun's direction reflected about it, the spec map
  (`vehiclespecdot64`) at `0.5 + 0.5 R.xy`, black where `R.z >= 0`; colour `min(255, 96 x mult x specularity)`.
- The multiplier is `m_EnvMapLightingMult` raw (PC: x 1.85). Only MatFX env map materials get any of it, and none of
  it past the shine distance or on a wreck (`NO_EXTRA_PASSES`, the specular included).
- No PC vehicle geometry is prelit (0 of 209 vehicle DFFs have `rpGEOMETRYPRELIT`), so "Vehicle prelight ignored"
  needs nothing. "Vehicle material dedup" only merges identical materials (no visible change). "Specular light adds
  extra diffuse/ambient" is already fixed for both styles (SilentPatch's zeroed light); PS2 Visuals uses no light.

**Done.** `src/Game/Pipes/VehicleShinePS2.{h,cpp}` (game code, both renderer sets call it) works out each pass's rows
and colour. D3D9 (`src/Game/Pipes/MBR/CustomCarEnvMapPipeline.cpp`): two vs_2_0 shaders (fxc 10.1 on the laptop,
bytecode committed with its HLSL) and fixed-function MODULATE2X pixels, blend ONE/ONE. The ports: one shader kind,
both env map flags together (`SHADERFLAG_PS2SHINE`, RQES2ShaderBuilder.cpp, so Vulkan, GL ES 2 and Metal share it),
drawn by `PortPipeDrawMeshShinePS2`; the SPIR-V table and Metal's precompile list have its four sets. With PS2 Visuals
on, the mesh's own pass has no env map stage or specular light. Off, nothing changes.

**Decided** (the user's rule: match the PS2 only where its look was deliberate): the PS2's shorter vehicle distances
(shine to 45 m, detail model to 70 m, the LOD models' extra-pass flag) were cuts for its hardware and stay PC's.
"Vehicle colour application" and "Vehicle environment map setup" give PC's palette and only feed the texture to the
pipeline: no change.

**Checked.** PCSX2 2.8.2 (Vulkan, 3x internal, 1440x1080 4:3 screenshots), a black Stretch (Lovefist cheat) turned
in 15-degree steps in front of a fixed camera (a script-style fixed camera written through PINE, CJ hidden), at noon
and midnight; the port's scene hook put the same car, colours, camera and headings. Vulkan and GL ES 2 on Linux, Metal
on the Mac; D3D9 built for x64 and x86 on the laptop (not run). The paint loses PC's grey sheen and its reflections
turn with the world as the PS2's do; the PS2's car body is darker at night, which is the base lighting, not this group.
