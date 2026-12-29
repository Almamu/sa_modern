# 2026-12-29: smap1 (#6025, step 1), the Shadow Quality setting

**Done** (#6025): Display > Graphics has a **Shadow Quality** row under Visual FX Quality (sa.ini's `[Display]
ShadowQuality`, ShadowQuality.h, `GetShadowQuality` / `SetShadowQuality` in Frontend_PC.cpp), used at once:
- `0` **Disabled**: no shadows of things. `StoreShadowForVehicle`, `StoreShadowForPedObject` (the peds' and the
  cutscene objects' blobs), `StoreShadowForPole` and the beach ball's and the crane harness's shadows
  (`CEntity::PreRender`) store nothing, and neither the stencil shadows nor the real-time shadows are drawn. The baked
  world lighting, the light pools (headlights, lamps, fires, pickups), blood, scorch marks and the scripts' shadows
  stay: they aren't the shadow of a thing.
- `1` **Low**: PC's blobs and the poles' and objects' shadows, whatever Visual FX says (PC's set at Visual FX low).
- `2` **Medium (Original)**, the default: PC's. The three shadow tests read Visual FX Quality exactly as before: the
  stencil shadows at FX medium and up (`AreStencilShadowsEnabled`), the player's real-time shadow at FX high and every
  ped's at very high (`CRealTimeShadowManager::DoShadowThisFrame`, `CPed::PreRender`), blobs at low.

Only those three tests (and the stores above for Disabled) read the new setting. Visual FX Quality keeps everything
else it controlled, unchanged: particles, wheel dust, plants, grass, the mirror's buffer, the car specular pass,
anisotropic filtering and the clouds. A sa.ini without the key, or with a value outside 0-2, gets 2, so every old file
plays as before.

**Decided** (the user, through the coordinator):
- Medium keeps PC's behaviour, Visual FX included, so it's byte for byte today's game at every FX level. Taking who
  gets a real-time shadow off Visual FX is #6026's.
- The value that is PC's own says so: "Medium (Original)" (`FED_SHO`). #6026's presets and split settings will mark
  theirs the same way.
- The texts are sa_data_files#35: `FED_SHQ` (the row), `FED_SHD` (Disabled), `FED_SHO`, in the five languages; Low
  reuses Visual FX Quality's `FED_FXL`.
- High (the shadow map, step 2) adds `3`. Its casters are the dynamic things and the buildings with collision shadow
  meshes (the cables); trees and props without one don't cast for now (#6028).
