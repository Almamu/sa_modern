# 2026-12-29: inst1 (perf1's 2d, step 2), the copies of a model drawn as instances

**Done** (#6005, item 2d's second step, on step 1's instanced draw):
- **Where:** `CRenderer::RenderEverythingBarRoads`' loop. `GroupInstances` sorts the frame's visible entities that can be
  drawn as copies by geometry, pipeline and backface culling; a group of two or more (at most 1,024) is drawn at its
  first entity's place with every copy's object matrix (`PortInstancesSet`, RWMBR's `emu_InstancesSet`), and the other
  copies run `RenderOneNonRoad` and `CEntity::Render` as before but leave out their atomic (`IsInstanceDrawn`), so
  their streaming use and effects stay where they were.
- **Only where nothing but the matrix can differ:** a building, dummy or object drawn as one atomic by `CEntity::Render`
  alone (not a tag, a road sign with its text, a jellyfish, an object drawn only for its pre-render or a car's part);
  the default render callback; one of the building pipelines; a frame matrix that isn't the identity; no
  `bLightObject` or scorching (so `SetupLighting` changes nothing); the model's alpha and the entity's fade in at 255;
  no translucent material and no prelit alpha under 255 (so no draw blends, and neither the alpha edges' nor PS2
  Visuals' two passes apply); no MatFX effect (PS2 Visuals' env map pass takes the atomic's matrix).
- **Always on** where the renderer can (the user's decision: no setting). `$GTASA_PORT_INSTANCING=0` turns it off, a
  debug aid for checking that the groups change nothing.
- **D3D9 and the null device:** `PortInstancingSupported` is FALSE (render-sets.txt's dispatched names), so nothing is
  grouped.

**Learned:**
- The copies the plan counted (300-470 a frame in 13-20 models) are mostly trees, bushes and fences, whose textures
  have alpha. RWMBR blends a texture with alpha (barstate.cpp's `_rwGLHandleBlend`, as D3D9's
  `textureAlphaBlendEnable`), so their draws depend on what was drawn before them: drawn out of the list's order their
  edges would change. They're left out: the groups save 330-600 draws a frame, not 1,500-2,500.
- The equal-depth case (copies drawn earlier than their place) didn't show: GL ES 2's ls-downtown, where the groups
  remove about 600 draws, came out with 0 pixels different from main.

**Measured**: the pull request has the harness's numbers (A-B interleaved against step 1, 7 scenes, Vulkan and GL ES 2)
and the pixel comparisons.
