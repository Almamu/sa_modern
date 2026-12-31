# 2026-12-31: night lights, glows and tags don't cast into the shadow map (#6025)

**Done.** The user asked: "night things on buildings (like light up windows) do not cast a shadow, right? we should
also make sure tags don't either". They did: `CShadowMap::RenderCasterList` drew every visible building, dummy and
object atomic. `CShadowMap::IsCasterModel` now leaves out three kinds of model, and it's checked in
`RenderCasterList`, which every cascade's sector and LOD lists go through. So the static-caster batch, the far
cascades and their LODs all use it. Peds and vehicles aren't tested.

- **Additive models** (the IDE's `0x8`, `MI_DRAW_ADDITIVE`): 85 models. 77 are night-only timed windows and neon
  (`lanitewin*`, `nitelites*`, `LTS*`, `VgsNnitlit*`). The other 8 are `jellyfish`, `jellyfish01`, `station_lights`,
  `vgs_fmtcasgn` and four Vegas `_nt` swaps drawn additive (`casinoblock2_nt`, `casinoblock3_nt`, `lodinoblock3_nt`,
  `vgsN_frntneon_nt`).
- **Night-only timed models that aren't half of a day and night swap.** These have a time on after their time off
  (20 to 6), no other time model, and no model names them as its other one. There are 39 beyond the additive ones:
  `CE_nitewindows*`, `LTSmanns_LAwN` and the `sunstr_lawn` lights, `nightlights0*_SFSE`, `WS_floodbeams`, the
  `vgsEcnstrct*` site lights, the Vegas neon (`flmngoneon01`, `lxorneon`, `burgershotneon*`...), `vegascowboy3`,
  `ClwnPockSgn_n`, `aptcanopynit_lvs01` and `GraveyardTr_LAwN` (night graffiti).
  - `CFileLoader::LoadTimeObject` sets only the first-loaded half's `m_otherModel`. So a model the first half names
    counts as a swap too: `FindPairedTimeModels` collects those once, sorted, on the first test.
  - The swaps keep casting: `vgEpyrmd_nt`, `casinoblock5_nt`, `csrElights_nt`, the `lod*_nt` and the hotel fans.
  - Three night models are real geometry, not light, and are left out with the overlays: `shutters01_LAwN`,
    `shutters02_LAwN` and `laeGlenPark05Nt`. They're roller shutters lying flat on their shop fronts (their textures
    are `shutter0*LA`), so their shadow falls on the wall they cover. `Liquorstore03_LAe2` (a lit sign's texture)
    is left out too.
- **Spray tags** (the IDE's `0x100000`, `CTagManager::IsTag`): 9 models (`tag_01`, `tag_front`, `tag_kilo`...).

In all, 129 models of the stock IDEs are left out. None is a tree, palm, bush, fence or plant: a name search for
palm, tree, bush, fence, plant, veg, hedge, leaf, grass, flower, shrub and cact matches only `vegascowboy3` and
`vegstadneon` ("veg" from Vegas).

**Learned.**
- **PC has no flag for "doesn't cast".** The entity's `bDontCastShadowsOn` comes from the IDE's `0x80` (our
  `IDE_FLAG_DONT_RECEIVE_SHADOWS`, `MI_DONT_CAST_SHADOWS`) and is set on every big building. It's a receiver's flag:
  `CShadows::CastShadowSectorList` doesn't project decal shadows onto those entities. 5,080 models carry it, 317 of
  them named as trees, palms, bushes, plants or fences, and the street lamps too, so the shadow map doesn't honour it.
- **PC's own stencil shadows** of buildings and objects take only `MI_TYPE_ATOMIC` models with a shadow mesh, never a
  timed one and never a procedural object (`CStencilShadows__ListEntities`). The real-time shadows are the peds' and
  the cutscene objects'.
- **`DRAW_LAST` can't be used.** 2,000-odd untimed models carry it, the alpha cut-outs (foliage, fences) among them,
  and the user asked for those to keep casting. So the night test doesn't look at it.
- **What the tag did:** at noon it cast a black copy of itself onto its wall, a few cm behind, offset by the sun.
- **What the lit windows did:** they're overlays a few cm off their facade. Before, their casting slightly darkened
  the window bands (a few hundred pixels of a 1024x768 frame downtown at 23:00). It's subtle, but it was light
  blocking light.

**Checked** (Linux x86-64 with the scene hook, Vulkan, Very High, RX 5700 XT, headless and offscreen, scratch user
folders, audio off):
- Downtown LA at 23:00: lit windows. Ganton at 12:00: a `tag_kilo` on a wall.
- Grove Street at 12:00 and Santa Maria Beach at 12:00: palms. These match apart from the palms' sway.
- Pixel compare of the stock daytime scenes, as the share of pixels more than 3% apart, before against after:
  grove-noon 0.18%, shadow-noon 0.04%, car-close 0.12%, skyline 0.35%, the beach 0.07%. The same build run twice
  gives grove-noon 0.09% and skyline 0.28%. Every difference is in the trees' and palms' sway.
- Builds:
  - x86-64 with `GTASA_PORT_WERROR=ON` and i386 build;
  - format, clang-tidy on ShadowMap.cpp and check-system-calls are clean;
  - `save-roundtrip.py codec` and `--ps2` give the same blocks as main's;
  - ctest: 13 of 14 pass. `crash_notice` fails ("Open folder ran the opener") on main's build too, in this sandbox.
- GL ES 2 isn't shot: the change is on the CPU side, where casters are chosen, and is the same for every renderer.
  No shader or table changed.

**Next:** none. Tags and night lights could be left out of the receivers too, but they show no odd self-shadow now.
