# 2026-12-31: PS2 Visuals' car shine in one draw (#5791)

**Done:**
- The next step of 2026-12-31-1601-ps2-visuals-draws.md: a car mesh with PS2 Visuals' shine (the mesh, then its
  environment map pass and its specular map pass, `VehicleShinePS2.h`) is drawn in one draw where the draw can be
  fused, docs/linux-port.md's "PS2 Visuals' car shine in one draw".
  - A shader variant, `SHADERFLAG_PS2SHINE` with `SHADERFLAG_LIGHTING` (`RQShader.h`'s `RQ_PS2SHINE_FUSED`; the passes
    are always unlit, so the pair was free): the mesh's lit colour, then both passes' colours added as the target's
    blend adds them. The first pass is in the env map's uniforms and unit 1, the second in new `PS2Shine*` uniforms and
    unit 2 (`ShineMap`, the shadow map's unit).
  - `EmuShader::EvaluateRenderFlags` fuses only a draw with no blending, no alpha test and no shadow map; otherwise
    the mesh is drawn alone and `PortPipeDrawMeshWithShinePS2` draws the passes after it, as before.
  - Every render queue backend sets `TargetLevels` at each draw from its target (255, or 65535 with Smooth
    Gradients' 16-bit targets): GL ES 2 in `ES2BindActiveTextures`, Vulkan, Direct3D 11 and 12 and Metal in their
    `PrepareDraw`. PC's Direct3D 9 keeps its own passes (`src/Game/Pipes/MBR`).
  - `tools/vkspirv.py`'s `fused()` adds the 96 sets (kept out of the instanced and shadow map sets); the SPIR-V and
    DXBC tables were made again (5,596 sets, 7,171 modules each), and Metal's background compile has them.

**Learned:**
- The maths is exact: the mesh's draw has no blending, so it writes its colour rounded to the target's levels
  whatever was under it, and each pass adds its colour clamped and rounded. A sum of whole levels rounds to itself,
  and the clamp at 1 of each addition is the clamp of the sum, so rounding each term in the shader and adding gives
  the three draws' result.
- At San Fierro downtown's traffic jam about 85% of the meshes with passes are fused (a scratch counter: 17,015 of
  20,000). The rest have blending or the alpha test (windows, see-through and alpha-textured materials).
- The frame-to-frame shots (`bench.py shots`) can't show identity here: the traffic is placed differently in every
  run, even main against main, and the no-traffic scenes have hardly any car in view. So a scratch build checked it
  inside one frame: every fusable mesh drawn the old way, then the fused draw compared with it by blends (on even
  frames whether the old result is at least the fused one, on odd frames the other way, the difference times 256),
  with the post effects off. Car pixels end at a marker colour where both agree.
  - 16-bit targets (Smooth Gradients, the default), Vulkan on RADV: 99.9% of the fused car pixels identical; the rest
    1-30 of 65535 apart, under an 8-bit level. GL on radeonsi: 14-32 of 65535 apart on most car pixels (its 16-bit
    export isn't exact either), still under an 8-bit level.
  - 8-bit targets, Vulkan on RADV: 3-5% of the fused pixels are one level (of 255) apart, in speckles, the old result
    the brighter. GL on radeonsi with 8-bit targets: identical.
  - Why RADV's 8-bit ones differ: it exports an 8-bit target's colour as a 16-bit float rounded toward zero, and the
    blend of the old passes sees that value. Rounding the shader's terms after the same truncation (a scratch build)
    made the mesh's own colour identical (0 pixels apart) and left 0.3% one level apart with the passes. That's
    RADV's export, not the API's rounding, so it isn't in the change.
  - A few hundred pixels a frame fail both checks; they look like a mesh's own triangles overlapping at the same depth,
    where the old passes add the shine of both and the fused draw writes the front one's. The check can't measure
    them exactly.

- The user's check (#6222): one car, no traffic, the same spot, heading and close 3/4 camera every run (the scene
  hook's car in GTASA_SCENE at Grove Street, the stepped clock, setarch -R), PS2 Visuals on, the user's sa.ini
  (MSAA 4x, FXAA, Smooth Gradients). Four cars with the PS2's environment map and specular map (Infernus, Sultan,
  Admiral in black, the LSPD car) at noon, at night under the street lights and in the rain (weather 8): main twice
  against the branch on Vulkan and GL, and the hooked Windows exes (CI's, from scratch branches with the hook) on
  Direct3D 11 (DXVK) and Direct3D 12 (vkd3d) under wine on the RX 5700 XT, in a headless sway with Xwayland.
  - In every one of the 48 scenes the branch's difference from main, round the car, is the size of main's own from
    run to run (pixels differing, the largest and the mean difference), and the difference pictures show the same
    places: the car's dirt texture and the exhaust's smoke, which differ from run to run even with the hook's
    repeatable switch, the rain and PS2 Visuals' grain.
  - Closer: one binary with the fusion switched off by a scratch variable, the post effects off, 16 scenes (no rain)
    on Vulkan and GL: fused against three draws differs as much as fused against fused and three draws against three
    draws, in the same places.
  - A trap on the way: main and the branch run from paths of different lengths (`.../base/` against `.../new/`)
    differed on the LSPD car's door more than two runs of either. It's the same run-to-run variation (the dirt), and
    it was gone with the binaries copied to paths of the same length and more runs to compare.

- The user saw the dirt look different in those pictures. The dirt is random: a car's dirt level is
  `CGeneral::GetRandomNumber() % 15` when it's made (`CVehicle`'s `nBodyDirtLevel`; the 16 dirt textures are swapped
  in by `CCarFXRenderer::RemapDirt`), and so are its extras. So a scratch patch on both builds (never committed) set
  every vehicle's dirt in `CVehicle::Render` from `$SHINE_DIRT` and took no extras, and the check was made again:
  the same four cars, dirt 15 at noon, night and rain, and dirt 0 and 7 at noon, main twice against the branch,
  Vulkan and GL (main at the branch's merge base, both from paths of the same length).
  - With the dirt pinned, the dirt panels are the same in every run. Vulkan: main against the branch is main against
    main in all 20 scenes; at night (the least noise) 887-2,218 pixels differ round the car, largest 2-4, against
    690-1,694 and 3-46 for main against main.
  - GL with Smooth Gradients: at night main against the branch has about 8,900-12,300 pixels one level apart on the
    light panels (the LSPD car's white door and roof, the Infernus and Sultan), where two runs of main have 220-4,200.
    It's the fused draw's rounding: radeonsi's 16-bit targets don't take the colour exactly (the 14-32 of 65535 of
    the check above), and a few of those land across an 8-bit step in the frame. With 8-bit targets (Smooth Gradients
    off) GL's night scenes match main within 146 pixels (largest 3). It isn't the dirt texture: that's the material's
    own texture, one texture swapped by level, drawn as any other.
- The bench (`bench.py run`, main and the branch in turn, a warm-up round and two of 20 s, Vulkan, 2560x1440, the
  user's sa.ini, PS2 Visuals on; medians of the rounds):

  | scene | draws (main / branch) | shader selects | scene phase ms | main thread CPU ms | frame ms |
  |---|---|---|---|---|---|
  | sf-downtown (traffic) | 1,943 / 1,544 | 1,236 / 862 | 2.11 / 1.71 | 4.23 / 3.90 | 4.73 / 4.04 |
  | ls-downtown | 2,598 / 2,595 | 1,119 / 1,124 | 2.48 / 2.52 | 4.11 / 4.28 | 4.42 / 4.49 |
  | grove | 3,084 / 3,065 | 1,873 / 1,853 | 3.08 / 3.21 | 4.97 / 5.01 | 5.41 / 5.33 |

  San Fierro's traffic jam loses about 400 draws a frame (21%) and 0.3-0.4 ms of the main thread. The traffic still
  sets how many cars are in view each round (the branch's first round had 1,979 draws), so the frame times move with
  it. Los Santos downtown and Grove Street have few shiny cars in view: no change beyond the rounds' noise.

**Decided:**
- Whether GL's one-level speckles with Smooth Gradients are acceptable, or GL should keep the three draws with 16-bit
  targets, is the user's call (#6222).
- The fused shader rounds by the API's rules (round to nearest at the target's levels), not by one driver's export:
  the differences left are under an 8-bit level with Smooth Gradients and one level in a few percent of a car's
  pixels without it on RADV. Whether that's close enough is the user's call (#5791's pull request).

**Next:**
- Direct3D 11 and 12 on a real Windows machine when the laptop is free (checked under wine here).
