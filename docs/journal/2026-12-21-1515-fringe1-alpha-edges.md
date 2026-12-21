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

**Next**
- The user tests the draft.
