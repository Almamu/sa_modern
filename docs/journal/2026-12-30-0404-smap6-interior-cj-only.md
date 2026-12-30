# 2026-12-30: smap6 (#6025): indoors, only CJ casts into the shadow map

**Asked** (the user, after testing #6095's build in Madd Dogg's mansion): in interiors only CJ should cast into the
shadow map. The furniture's, the walls', the objects' and the other peds' shadows clash with the interiors' baked
vertex shading and look wrong in places.

**Done** (`src/Game/Renderer/ShadowMap.cpp`, High and Very High, when `CGame::currArea != 0`):
- **Casters:** only the player. That includes his weapon and jetpack (`RenderCasterPed`) and the vehicle he's in, if
  any (`RenderInteriorCasters`). Nothing of the sector lists is scanned indoors.
- **Receivers:** unchanged, so CJ's shadow falls on the floors and the furniture.
- **Light and fades:** unchanged: the near vertical light, (0.05, 0.03, 1), the indoor lit level (0.5) and the
  receivers' cover and grazing fades.
- **The near-plane cut is gone.** #6039 put the light camera's near plane 1.3 m over the player's centre indoors, so the
  ceiling and the floors above cast nothing. With only CJ casting, the cut had nothing left to do. It would also have
  clipped his head when he jumps.
- **The others' blobs come back indoors.** `CShadowMap::Covers` takes the entity now. Indoors it's true only for the
  player and his vehicle, so the other peds, the objects and the poles keep the blob shadows PC gives them, as they do
  beyond the map's range outdoors. The stencil and real-time shadows stay off at High and Very High, as before.

**Medium, Low and Disabled:** unchanged (the map isn't drawn there).

**Checked:** Linux x86-64, Vulkan, headless: CJ's house (two fixed views by the door and the stairs, and play mode
through its door) and Madd Dogg's mansion hall (warp1's play mode, `GTASA_SCENE_PLAY` and `GTASA_SCENE_ENEX=MADDOGS`).
The furniture's and walls' shadows are gone, and CJ's own shadow is still on the floor.

**Based on** #6095's branch (smap5), which hadn't merged yet.
