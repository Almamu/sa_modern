#pragma once

// Not PC's (#6025, #6026): Display > Graphics' "Shadow Quality" row, which
// decides the shadows of things (peds, vehicles, objects, poles) apart from
// Visual FX Quality, which decided them on PC. Kept in sa.ini ([Display]
// ShadowQuality). #6026 (the user's levels, 2026-12-29): PC's Visual FX levels
// are Medium and below, Medium being PC's at FX Very High; above Medium is the
// port's own (#6039's shadow map).
//   Disabled: none of them; the world's baked lighting, the light pools
//     (headlights, lamps, fires, pickups), blood, scorch marks and the
//     scripts' shadows stay.
//   Very Low: PC's at FX Low: blobs for peds and vehicles, and the poles' and
//     objects' projected shadows.
//   Low: PC's at FX Medium: the vehicles' stencil shadows.
//   Medium-Low: PC's at FX High (PC's default): and the player's real-time
//     shadow.
//   Medium: PC's at FX Very High: and every ped's real-time shadow. The
//     default.
enum eShadowQuality {
  SHADOW_QUALITY_DISABLED,
  SHADOW_QUALITY_VERY_LOW,
  SHADOW_QUALITY_LOW,
  SHADOW_QUALITY_MEDIUM_LOW,
  SHADOW_QUALITY_MEDIUM,
  NUM_SHADOW_QUALITIES,
};

// GraphicsQuality.cpp: sa.ini's value (SHADOW_QUALITY_MEDIUM without one), and
// the row's change, written back
int GetShadowQuality();
void SetShadowQuality(int quality);

// whether the vehicles' stencil shadows are drawn (PC's FX Medium and up)
inline bool AreStencilShadowsWanted() {
  return GetShadowQuality() >= SHADOW_QUALITY_LOW;
}

// whether a ped (the player or not) has a real-time shadow: the player's at
// PC's FX High and up, everyone's at FX Very High
inline bool IsRealTimeShadowWanted(bool isPlayer) {
  return GetShadowQuality() >= SHADOW_QUALITY_MEDIUM ||
         (isPlayer && GetShadowQuality() >= SHADOW_QUALITY_MEDIUM_LOW);
}

// whether the shadows of things are drawn at all (not Disabled)
inline bool AreObjectShadowsEnabled() {
  return GetShadowQuality() != SHADOW_QUALITY_DISABLED;
}
