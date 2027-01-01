# 2027-01-01: flat signs and lettering don't cast into the shadow map (#6235)

**Done.** The user found Ganton gym's logo casting, and the text on the building beside it. At Shadow Quality High and
Very High a dark copy of each sign fell on the wall just behind it, offset by the sun.

- **The objects.** Both signs are part of the gym's own mesh, `scumgym1_LAe` (LAe2.ide, placed at 2260, -1707.7):
  - the "GYM" mural, `black256` (DXT3) in `ganton01_lae2.txd`, a quad 16-22 cm in front of the facade;
  - the shop's "Dollar DISCOUNT / ESTACIONAMIENTO" lettering, `comptsign7_lae` (DXT3), 14 cm in front.
- `grnd_alpha6` draws the mural a second time: same pivot, quad and texture, IDE flags `0xc0` (no z-write).
- The caster pass alpha-tests every texture at 128, so the letters' opaque texels cast. #6206's filter
  (`CShadowMap::IsCasterModel`) works on whole models, so it can't take a sign out of a building's mesh.
- **Rule A, the renderer** (`openglpipe.cpp`'s `_rxOpenGLMarkFlatOverlays`, run as an atomic is instanced). A mesh is
  a flat overlay, and casts nothing, if:
  - its material's texture has graded alpha (DXT3, DXT5, 8888): drawn artwork with soft edges;
  - every face lies within 0.5 m in front of an opaque, parallel face of the same mesh, tested at its centre and near
    each corner.

  1-bit cut-outs (DXT1 with alpha, 5551) are never overlays. The flag is `RxOpenGLMeshInstanceData::flatOverlay`, and
  `_rxOpenGLRenderMeshPC` skips those meshes in the caster pass.
- **Rule B, the game** (`CShadowMap::IsFlatOverlayModel`, called from `IsCasterModel`). A model drawn without the
  depth (the IDE's `0x40`) is left out if it's one flat sheet (every vertex within 2 cm of one plane) whose materials
  are all see-through (`CAtomicModelInfo::IsMaterialTranslucent`, now public). That catches `grnd_alpha6`.
- **Counts in the stock map** (an offline scan of every placed model, with the same tests):
  - A: 66 materials of 60 models, 122 placements. Almost all are shop signs, murals, painted lettering, road arrows
    and helipad marks. Also caught: the cranes' logos, glass in picture frames, one water surface, and the **window
    grilles of `ganghous01`-`04_LAx`** (18-22 cm in front of their windows).
  - B: 11 models. They are `grnd_alpha6`, `hosbibal3b_sfw` (the "SAN FIERRO MEDICAL CENTER" lettering) and nine patches
    of dirt or paint on the ground.
- **Kept casting:** foliage, fences, chain-link mesh, railings and pylons. The ladders (`cuntplant05`/`06`,
  `vegasplant04`/`05`) keep casting because they're DXT1 cut-outs. Free-standing flat signs keep casting too, as
  their own mesh has nothing behind them. The wires, fences and buntings drawn without the depth aren't flat, so they
  keep casting.
- #6206's night shutters (`shutters01_LAwN`, `shutters02_LAwN`, `laeGlenPark05Nt`) and `Liquorstore03_LAe2` don't
  match either rule: opaque textures, separate models, no `0x40`. #6206's night test still leaves them out.

**Decided.**
- No hand list: both rules come from the geometry and the textures, so a mod's signs are found the same way.
- The window grilles are caught by the same test as the signs, and no principled test separates them at that distance.
  The PR shows them as a pair of their own for the user to decide. If they should cast, a short exception list in
  data is the way.

**Learned.**
- RenderWare's mesh builder puts the signs into the building's own mesh, so a whole-model filter can't reach them.
  The test has to be done per material.
- The port's raster extension keeps `dxtFormat` as a byte, so it can't tell DXT1 from DXT3. `RQTexture::GetFormat()`
  can.

**Checked** (Linux x86-64 with the scene hook, RX 5700 XT, headless sway at 2560x1440, the user's sa.ini read only,
scratch user folders, input hidden, audio off):
- Vulkan at High and Very High: the gym at 12:00 and 08:00, the shop at 12:00 and 08:00, the Grove Street grilles, the
  palms, a forest and the fences by CJ's house. GL ES 2 at High and Very High: the gym at 12:00 and 08:00, and the
  palms.
- The mural's and the lettering's copies are gone. Palms, forest and fences differ only by the sway (0.0003-0.2% of
  pixels).
- x86-64 with `GTASA_PORT_WERROR=ON` and i386 build. format, check-system-calls and clang-tidy on the changed units
  are clean.
- ctest: 13 of 14 pass. `crash_notice` fails in this sandbox, as on main.
- No shader changed, so the SPIR-V and DXBC tables stay as they are. Windows and macOS are left to gates.

**Next:** the user's call on the window grilles.
