#pragma once

// Not PC's (#6025): Display > Graphics' "Shadow Quality" row, which decides
// the shadows of things (peds, vehicles, objects, poles) apart from Visual FX
// Quality, which keeps everything else it controlled on PC (particles, plants,
// grass, the mirror's buffer, the car specular pass, anisotropic filtering,
// clouds). Kept in sa.ini ([Display] ShadowQuality).
//   Disabled: none of them; the world's baked lighting, the light pools
//     (headlights, lamps, fires, pickups), blood, scorch marks and the
//     scripts' shadows stay.
//   Low: PC's blobs for peds and vehicles, and the poles' and objects'
//     projected shadows (PC's at Visual FX Low).
//   Medium (Original): PC's, following Visual FX Quality exactly as PC did:
//     the stencil shadows at FX medium and up, the player's real-time shadow
//     at high, every ped's at very high, blobs otherwise. The default.
//   High: the sun's (or the moon's) shadow map around the camera
//     (ShadowMap.cpp, the ports' renderers): the whole world but its LODs
//     casts into it (peds, vehicles, objects, buildings, trees and props),
//     everything 3D receives it. Within its range no stencil, real-time,
//     blob or pole shadows; the blobs and pole shadows beyond it and the
//     light pools stay. A renderer that can't draw it (D3D9) draws Medium's.
enum eShadowQuality {
  SHADOW_QUALITY_DISABLED,
  SHADOW_QUALITY_LOW,
  SHADOW_QUALITY_MEDIUM, // PC's (the original)
  SHADOW_QUALITY_HIGH,   // the shadow map (#6025)
  NUM_SHADOW_QUALITIES,
};

// Frontend_PC.cpp: sa.ini's value, read once (SHADOW_QUALITY_MEDIUM without
// one), and the row's change, written back
int GetShadowQuality();
void SetShadowQuality(int quality);

// ShadowMap.cpp: whether the renderer draws the shadow map (High's; D3D9's
// doesn't)
bool IsShadowMapSupported();

// whether PC's Visual FX tests decide the stencil and real-time shadows
// (Medium, and High where the renderer can't draw the map); below it neither
// is drawn, and at High the shadow map stands for them
inline bool ShadowsFollowVisualFx() {
  return GetShadowQuality() == SHADOW_QUALITY_MEDIUM ||
         (GetShadowQuality() == SHADOW_QUALITY_HIGH && !IsShadowMapSupported());
}

// whether the shadows of things are drawn at all (not Disabled)
inline bool AreObjectShadowsEnabled() {
  return GetShadowQuality() != SHADOW_QUALITY_DISABLED;
}
