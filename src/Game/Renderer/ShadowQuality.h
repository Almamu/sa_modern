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
enum eShadowQuality {
  SHADOW_QUALITY_DISABLED,
  SHADOW_QUALITY_LOW,
  SHADOW_QUALITY_MEDIUM, // PC's (the original)
  NUM_SHADOW_QUALITIES,
};

// Frontend_PC.cpp: sa.ini's value, read once (SHADOW_QUALITY_MEDIUM without
// one), and the row's change, written back
int GetShadowQuality();
void SetShadowQuality(int quality);

// whether PC's Visual FX tests decide the stencil and real-time shadows
// (Medium); below it neither is drawn
inline bool ShadowsFollowVisualFx() {
  return GetShadowQuality() >= SHADOW_QUALITY_MEDIUM;
}

// whether the shadows of things are drawn at all (not Disabled)
inline bool AreObjectShadowsEnabled() {
  return GetShadowQuality() != SHADOW_QUALITY_DISABLED;
}
