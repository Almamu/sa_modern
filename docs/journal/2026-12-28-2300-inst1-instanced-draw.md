# 2026-12-28: inst1 (perf1's 2d, step 1), the render queue's instanced draw

**Done** (#6005, item 2d's first step; no game caller yet):
- **Commands:** `rqInstanceData` (a count and that many object matrices, copied by the backend: the queue's bytes are
  released after the command) and `rqDrawIndexedInstanced` (`rqDrawIndexed`'s data, drawn at every matrix). At most
  1,024 matrices a set (`RQ_INSTANCE_MAX`), `RQC_Instancing` says the backend draws them.
- **Shader:** `SHADERFLAG_INSTANCED` takes `SHADERFLAG_WATER`'s bit (nothing on PC sets it: no `emu_SetWater`), as PS2
  Visuals' building colour took the gamma boost's. The object matrix's columns are four per-instance attributes
  (`InstanceMatrix0-3`, `RQ_INSTANCE_LOCATION` = the locations after the `VAT_` ones), made `ObjMatrix` again at
  `main`'s start, so the rest of the source is the set's own and the normals turn by the same 3x3. Android's
  `SHADERFLAG_WATER` tests (the camera position's uniform, `SCV_WaterSpecs`) are gone with it; the shader lists no
  longer drop the bit.
- **Backends:** Vulkan: an instance-rate binding (binding 8) from the frame's ring, the flag in the pipeline's key (and
  in the vertex input part's, #5785), an instanced set's pipelines warmed with its plain set's list entries. GL ES 2:
  `glVertexAttribDivisor` and `glDrawElementsInstanced` with GL ES 3.0 or GL 3.3; else a draw for each instance with
  the columns as the attributes' current values (`glVertexAttrib4fv`), and no instancing at all with fewer than 12
  vertex attributes. Metal: a vertex buffer (index 8) stepped per instance in the pipeline's vertex descriptor (no
  `[[instance_id]]` needed).
- **Emulator** (`gl2toes2/ImplArrays.cpp`): `emu_InstancesSet`/`emu_InstancesClear`; while a set is given, each
  stored array's indexed draw is instanced (the data queued once, at the first such draw); one without indices is
  drawn at each matrix in turn as the object matrix. The immediate arrays' draws never are.
- **Test path:** `$GTASA_PORT_INSTANCE_TEST=1` draws every mesh of the building pipelines as one instance through the
  instanced draw; `=2` as two at the same matrix where the draw doesn't blend and the pipeline's callback started with
  depth writes on.
- **Tables:** `tools/vkspirv.py`'s `instanced()` adds the instanced sets of the buildings' pipelines (plain, env map,
  PS2 Visuals' building colour and env pass) and the default one's: 2,308 sets became 2,744 (436 instanced), 2,857
  SPIR-V modules 3,517 (0.75 to 0.95 MiB packed). The pixel shaders differ too: the uniforms of both stages are one
  block, which loses `ObjMatrix`. The Metal backend's background compile takes the same sets.

**Learned:**
- In the test mode, Grove Street draws about 2,250 instanced draws a frame (every building mesh), so the path is the
  common one, not a corner.
- GL program binaries keep their cache version: the instance attributes' bindings only reach the new (instanced)
  sources.

**Measured**: the pull request has the harness's numbers (A-B interleaved, 7 scenes, Vulkan and GL ES 2) and the pixel
comparisons (the 7 scenes, a night and a rain one, the test path at one and two instances).
