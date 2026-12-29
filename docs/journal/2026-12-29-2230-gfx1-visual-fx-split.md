# 2026-12-29: Visual FX Quality split into its own settings (gfx1, #6026 step 1)

**Done.** Every place PC's code read Visual FX Quality (`g_fx.GetFxQuality()`) now reads its own setting. Each is
kept in sa.ini's `[Display]`, by GraphicsQuality.cpp:

| setting | sites |
|---|---|
| Shadow Quality | StencilShadows, RealTimeShadow, `CPed::PreRender` |
| Particle Quality | fxManager, fxSystem, and fx.cpp's wheel sand and dust |
| Vegetation | PC_PlantsMgr, PC_GrassRenderer |
| Reflections | `CMirrors::CreateBuffer`, and both CustomCarEnvMapPipelines' specular pass on LODs |
| Cloud Quality | `CClouds::VolumetricCloudsRender` |
| Texture Filtering (`Anisotropy`) | `RwTextureGtaStreamRead` |

The levels are the user's (2026-12-29). Medium is PC at FX Very High, and PC's lower FX levels are the levels below it
wherever they differ: Shadow Quality has Very Low, Low, Medium-Low and Medium for FX Low to Very High. Anything above
Medium is the port's own and comes later (#6039's shadow map, #6026's step 4).

**Migration.** A sa.ini without the new keys (from before, or an imported `gta_sa.set`) takes them from
`VisualFXQuality` once (UserSettings.cpp's `GraphicsQualityRead`), and they are written. This is exact for every FX
level: the user's choice that Medium is FX Very High made it so. The old `ShadowQuality`'s 0 (Disabled) and 1 (blobs)
are kept, and its 2 followed Visual FX, so it takes the FX level's value. A new sa.ini starts at Medium, which is PC at
FX Very High: every ped gets a real-time shadow where PC's default (FX High) gave one to the player only.

**The Visual FX Quality row stays for now.** It sets every split setting to its level's, as PC's did, until the menu
step gives each setting a row of its own. Shadow Quality's row shows the new levels with sa_data_files#36's texts
(`FED_FVL`, `FED_FML`). It no longer says "(Original)": only the preset row will (the user's choice).

**Changes show at once.** Reflections frees the mirror's buffer, so it is made again at the new size. Texture Filtering
sets the anisotropy on the textures loaded already, where PC set it only as each texture loaded. Anisotropy works on
Direct3D 9 only: the ports' anisotropy plug-in is a stub, as before.

**Checked.**
- `ctest -R user_settings`: the migration from each FX level is exact and maps back to the same level. The old
  ShadowQuality is kept, a new sa.ini gets Medium, the keys read back, and unreadable values fall back to Medium.
- Grove Street shots (tools/bench.py, the scene hook in a scratch worktree): main against this branch with an old
  sa.ini at each FX level. The pull request has the counts.
