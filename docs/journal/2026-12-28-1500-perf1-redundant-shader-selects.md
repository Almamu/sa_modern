# 2026-12-28: perf1 (1a), a select of the shader already selected is left out

**Done**:
- **When a select is left out:** `VKShader::Select`, `ES2Shader::Select` and `MTLRQShader::Select` leave out an
  `rqSelectShader` when the shader is the last one queued (each backend's `lastQueued`, the main thread's) and nothing
  the select would queue has changed: a dirty vector or matrix the shader has (or may have, its offset not known yet,
  -2; for GL, a uniform ID other than -1, as `Apply` tests), or the colour attribute.
- **How it's tracked:** a flag per shader, `anyDirty`, set by `Set*Constant` when it dirties such a binding and
  cleared by the select that sends them. A first form looped over every binding at every select to find out, and
  cost about as much as it saved on Vulkan.
- `SetBonesConstant`'s select counts as a select, and a deleted shader is forgotten (its address could come back for
  a new one).

**Learned** (perf1's counters in the scene hook, downtown LS at the user's settings): every draw selects its shader
again (`RQDrawIndexed`). Of 3,466 selects a frame, 2,628 were of the shader already selected, and 1,941 of those
queued nothing but the shader, which the queue's thread already had (Vulkan's `activeShader`, GL's `SetActive`,
which already skips `glUseProgram` for the same program). Texture selects were already left out by RWMBR's raster
check (19 a frame the same). Of 3,395 vertex descriptions, 3,339 were sent again only because the buffer changed;
that needs a command of its own, left for later.

**Measured**: the pull request has the harness's numbers (7 scenes, Vulkan and GL ES 2) and the pixel comparison.
