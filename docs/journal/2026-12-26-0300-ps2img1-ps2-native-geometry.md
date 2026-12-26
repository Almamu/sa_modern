# 2026-12-26: the PS2's native geometry, decoded for every renderer (ps2img1, #5949)

The second part of #5949: the PS2 gta3.img's models (native geometry, platform 4) read into ordinary RpGeometry, so
D3D9, Vulkan, GL ES 2 and Metal instance them as their own. Like the textures (#5958), nothing uses them until the
asset set switch.

**Learned** (gtasa-ps2-matching: RenderWare's `world/pipe/p2/sky2/native.c`, the game's `Pipes/`, the skin plugin's
`rpskinapi.c`; and the disc's own files, checked against PC's same models):
- A native geometry keeps its counts, materials, bounding sphere and BinMesh (meshes without indices); the native data
  chunk has, per mesh, the PS2All instanced packet: a DMA chain whose REF tags carry each cluster's VIF unpack (the
  slot, the cluster's index in the material pipeline's definition) and point at its data, and whose CNT/RET tags carry
  the batch's ITOP (its vertex count: the unpacks are rounded up, and the last vertices past ITOP are garbage) and
  the program start.
- The material pipeline is the material's PDS rights (0x131): 0x53F20081 building, 83 day/night building, 8F
  day/night env map building, 85/87/8B the vehicles', 89 the skinned car pipeline the peds use; 284 materials have
  none (RenderWare's default: float positions and texture coordinates, colours, normals, the skin's weights after).
- Clusters: buildings' positions V4_16 at 1/128 with the ADC bit (0x8000) in w, texture coordinates V2_16 at 1/4096,
  colours V4_8, or V4_16 for day/night (the day colour in the low byte, the night in the high, both already clamped to
  230 by the PS2's instance callback); the cars' and peds' positions at 1/1024 (the cars' instance callbacks return
  FALSE: their packets come from an offline tool, and the scale was checked against PC's models), normals V4_8 at
  1/127, the specular pipeline's both texture coordinate sets in a V4_16, the skin's weights V4_32 with
  (bone + 1) * 4 in each weight's low 10 bits.
- Each batch is its own strip: a triangle ends at each vertex from the third, skipped where the ADC bit is set, and
  wound the other way at odd places in the batch. Checked against PC's triangles of the same models: every matched
  triangle has PC's winding. The decoded skin weights and bones match PC's for bfori.dff, all 1,759 matched vertices.
- The vehicles' embedded collision is version 1 without a header, which PC's collision plugin already reads.

**Done.**
- `src/RenderWare/driver/sky2/skygeomread.{h,c}`: the decode, from `readGeometryNative` (baworobj.c) when the native
  chunk's platform is the PS2's. The vertices, colours, texture coordinates and triangles go in one block with the
  morph target, which RenderWare frees with the geometry; the mesh is made again from the triangles (lists). The night
  colours and the skin's weights wait for the geometry's later plugins: PC's night colour plugin (both
  `CustomBuildingDNPipeline.cpp`s) and the skin plugin (`rpskin.c`, which reads the PS2's native skin chunk; a split
  skin's remapped bones are turned back and its split data, made for the PS2's meshes, dropped).
- `PipelinePlugin.cpp`: the PDS rights on atomics map the PS2's pipelines to PC's (building, day/night building, the
  cars'), and on materials keep the PS2 material pipeline the decode needs.
- Checked in a scratch build that layered the disc's DFFs and TXDs over PC's (never committed): Grove Street by day
  and by night (the night colours), the Infernus, the Grove gang members of GROVE1 (skinned, animated), on Vulkan and
  GL ES 2.

**Next.** The asset set switch: the disc's map (IDE, IPL, gta_int.img, cutscene.img, player.img) with the fixed
`ps2/` files, the PS2's cull.ipl, PC's script, and the save translation.
