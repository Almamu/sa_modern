#pragma once

// Not PC's (#6025, #6026): Display > Graphics' "Shadow Quality" row, which
// decides the shadows of things (peds, vehicles, objects, poles) apart from
// Visual FX Quality, which decided them on PC. Kept in sa.ini ([Display]
// ShadowQuality). #6026 (the user's levels, 2026-12-29): PC's Visual FX levels
// are Medium and below, Medium being PC's at FX Very High; above Medium is the
// port's own, #6025's shadow map.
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
//   High: the sun's (or the moon's) shadow map around the camera
//     (ShadowMap.cpp, the ports' renderers): the whole world but its LODs
//     casts into it (peds, vehicles, objects, buildings, trees and props),
//     everything 3D receives it. Within its range no stencil, real-time,
//     blob or pole shadows; the blobs and pole shadows beyond it and the
//     light pools stay. A renderer that can't draw it (D3D9) draws Medium's.
//   Very High: High's map and a near one, four times finer, over 32 m ahead
//     of the camera, with softer edges that widen with the distance from
//     the caster (#6025's review: a palm leaf's thin parts stay in its
//     shadow near CJ). Medium's where the renderer can't draw the map.
enum eShadowQuality {
  SHADOW_QUALITY_DISABLED,
  SHADOW_QUALITY_VERY_LOW,
  SHADOW_QUALITY_LOW,
  SHADOW_QUALITY_MEDIUM_LOW,
  SHADOW_QUALITY_MEDIUM,
  SHADOW_QUALITY_HIGH,      // the shadow map (#6025)
  SHADOW_QUALITY_VERY_HIGH, // and its near cascade, soft edges (#6025)
  NUM_SHADOW_QUALITIES,
};

// GraphicsQuality.cpp: sa.ini's value (SHADOW_QUALITY_MEDIUM without one), and
// the row's change, written back
int GetShadowQuality();
void SetShadowQuality(int quality);

// ShadowMap.cpp: whether the renderer draws the shadow map (High's and Very
// High's; D3D9's doesn't)
bool IsShadowMapSupported();

// whether the shadow map is the chosen kind of shadows (High or Very High)
inline bool IsShadowMapChosen() {
  return GetShadowQuality() >= SHADOW_QUALITY_HIGH;
}

// whether the shadow map stands for the stencil and real-time shadows: chosen,
// and the renderer draws it. Where it can't, High and Very High draw Medium's
inline bool IsShadowMapDrawn() {
  return IsShadowMapChosen() && IsShadowMapSupported();
}

// whether the vehicles' stencil shadows are drawn (PC's FX Medium and up)
inline bool AreStencilShadowsWanted() {
  return GetShadowQuality() >= SHADOW_QUALITY_LOW && !IsShadowMapDrawn();
}

// whether a ped (the player or not) has a real-time shadow: the player's at
// PC's FX High and up, everyone's at FX Very High
inline bool IsRealTimeShadowWanted(bool isPlayer) {
  return !IsShadowMapDrawn() &&
         (GetShadowQuality() >= SHADOW_QUALITY_MEDIUM ||
          (isPlayer && GetShadowQuality() >= SHADOW_QUALITY_MEDIUM_LOW));
}

// whether the shadows of things are drawn at all (not Disabled)
inline bool AreObjectShadowsEnabled() {
  return GetShadowQuality() != SHADOW_QUALITY_DISABLED;
}
