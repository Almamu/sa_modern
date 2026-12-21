# 2026-12-21: interiors' translucent texture edges drawn after what's behind them (#5749)

**Done**
- #5749 (drequivalent): a light blue outline round the cactus in Cut Throat Business's last cutscene (BHILL5b, area 3,
  OG Loc's studio), there on PC too; the reporter adds that see-through edges sometimes show "the sky".
- Found the model and texture from the data: the cut's offset (1040.2, -4.7, 1000.3) is in `gen_int3_stream0.ipl`'s
  studio (gta_int.img), whose furniture model `StudioHall_Furn` (model 14813, .ide flags 0) has the cactus as material
  `cactusL` of TXD `LEE_StudHall`: DXT3, 128x128, one level. Its fully transparent texels are black (0,0,0 and 8,8,8),
  not blue, so it isn't colour bleeding at texture load.
- Reproduced it headless (scene hook, area 3, camera by the cactus) on the x86-64 port's Vulkan and GL ES and on PC's
  D3D9 driver (the cl 13 non-matching exe under wine): the same outline on all three.
- Fix (`src/Game/Core/Renderer.cpp`): `RenderEverythingBarRoads` draws an entity with a translucent material that
  isn't "draw last" twice where the loop's alpha test reference is under 140: in the loop at 254 (opaque texels only),
  then in `RenderAlphaEdges` after the loop and the LODs, farthest first, at PC's reference. sa.ini's
  `[Display] FixAlphaEdges` (1; 0 is PC's).

**Learned**
- The cause is draw order plus the alpha test, not the texture: the cactus is drawn before the room (same opaque
  list, no flag 4), its DXT3 edge texels (alpha 17 to 238) blend over the clear colour and write depth, and the wall,
  sofa and peds drawn later fail the depth test there. The blue is the clear colour.
- `RenderEverythingBarRoads` sets the reference to 140 only on the main map; in an interior it's what the 2-D default
  left, 2 (logged in the studio). So outdoors the effect is mostly hidden, in interiors it's whole.
- The second draw redraws the opaque texels at equal depth in the same colour, so each texel PC drew is drawn once in
  PC's colour; only what the edges blend with changes. The second draw is the atomic alone (no road-sign text, tags,
  jellyfish, pre-render-only objects or car parts, which draw more than the atomic).
- Outdoors the same two passes changed a handful of pixels in six street scenes (no more than run-to-run noise) and
  drew 30 to 130 entities twice, 10 to 20% of the frame rate on an RX 5700 XT (grove 248 to 218 fps, idlewood 128 to
  105). So it's on only below the main map's reference. Interiors have 1 to 4 such entities in view: about 40 µs a
  frame.
- Setting 0 is pixel for pixel the build before (Vulkan, and the D3D9 exe through an environment switch).
- Many interior props have alpha textures and no flag 4 (a scan of the interiors' IPLs, IDEs, DFFs and TXDs: the office plants, CJ's house's
  plant pots, the casino's bottles, glass cabinets); they're covered by the same pass.
- Playing BHILL5b itself under the scene hook didn't work (the hook's fixed camera and streaming fight the cutscene's),
  so the evidence is a fixed camera by the same cactus.

**Later the same day (the user's tests of the draft)**
- Outdoors, near Denise's house, her car disappeared behind the bushes and leaves hid other leaves. The bushes aren't
  her house's model: Grove Street's plants are `hubst3_alpha` (flags 0x200084, draw last), one model 70 by 90 m whose
  centre is 55 m away. The sorted list orders by centre, so it's drawn before the nearer car, and its leaves' mip
  levels (alpha over the list's reference of 100 in the gaps) wrote depth where the car goes.
  - The second pass now runs after the sorted list and takes its non-fading draw-last entities too. On the main map
    only within 40 m of the camera (to the bounding sphere): 5 to 17 entities in the street scenes, the frame rate
    within run-to-run noise (it was 30 to 130 entities and 10 to 20% with every one).
- CJ's house's reflective floor broke at some angles: a mirror's frame is the reflection, drawn before the scene, and
  the floor is a translucent material drawn with its depth before what's below it. Deferring it let that draw over
  the reflection. While a mirror is in view (`CMirrors::TypeOfMirror`) the frame is drawn as PC drew it; on and off
  then differ no more than two runs do (Vulkan, GL ES, D3D9).
- Translucent over translucent still looked "as if nothing were behind": the second pass wrote every texel's depth,
  and neither one entity's triangles nor entities sorted by centre come in their pixels' order. Without depth writes
  the far leaves painted over near ones in close-ups. Now each entity's second pass is two draws, texels over half
  opaque with their depth, then the fainter ones without, both with the depth test strictly less (`D3DRS_ZFUNC`;
  the ports' RWMBR renderers take it through `render_null.cpp`'s `RwD3D9SetRenderState`), so nothing is blended twice.
- Still "multiple draws hide what's behind" in Grove Street (the user): within one mesh (a palm's fronds,
  `hubst3_alpha`'s leaf cards) the half-opaque texels written with their depth in mesh order hid the cards behind
  them (the palm's sky-blue streaks, PC's too, fewer but still there). With multisampling the second pass now uses
  alpha to coverage on the ports' renderers: a render queue command (`rqAlphaToCoverage`: Vulkan's pipeline
  `alphaToCoverageEnable`, GL's `GL_SAMPLE_ALPHA_TO_COVERAGE`, Metal's `alphaToCoverageEnabled`), reached through
  `render_null.cpp`'s `RwD3D9SetRenderState` as NVIDIA's D3D9 switch (`D3DRS_ADAPTIVETESS_Y` = 'ATOC'), with
  blending off for those draws. Each texel covers its share of the samples with its depth, so any order is right; the
  palm's streaks are gone. Its edges are the samples' steps (4 at 4x), not an 8-bit blend: at 1:1 they look like
  PC's, a little crisper. PC's D3D9 driver and no multisampling keep the two blended draws.
- The scene hook spawns a car where the script's doesn't; a scratch-only switch (a file's presence) toggled the setting
  inside one run, so before and after are the same frame of the same run.

- The user approved the look of 689fd776a ("way better"). The D3D9 runs under wine use the scratch matching copy with
  the same change; a few runs stalled in the menu before the scene (the harness, not the game: a rerun went through).

**Next**
- Review and merge.
