#pragma once

#include "../Maths/Vector.h"

// Not PC's (#6025): Shadow Quality High's shadow map (ShadowQuality.h). One
// 5120x5120 map of the sun's light (the moon's at night, a near-vertical one
// indoors), about 160 m around the camera (3.1 cm a texel; 128 m over 4096
// before smap7) and shifted towards where it looks, a box of a fixed size
// snapped to the map's texels so it doesn't shimmer as the camera moves.
// Everything drawn of the world casts into it but its LODs: peds (with their
// weapons), vehicles (with who's in them), objects, buildings and dummies, the
// trees and props among them (their cut-outs alpha-tested), and the poles,
// whose projected shadows stand down in its range; the world's copies of a
// model are drawn as instances. Everything 3D drawn in the scene and its
// mirror receives it: the renderers' (RWMBR's) stored meshes, never Im2D or
// Im3D (water, sky, clouds, coronas, particles, decals, light pools, HUD).
// Very High adds a near cascade: a 4096x4096 map beside the first in one
// raster (the atlas), over a 32 m box ahead of the camera (0.78 cm a texel),
// drawn with the same casters, and the receivers soften the edges with the
// casters' height over them (#6025's review).
// Beyond the box, at High and Very High outdoors (smap7), two far rings of
// 2048x2048 out towards the draw distance: 512 m across, and as far as the
// Draw Distance setting and the far clip reach (1 km ahead at 4.0), drawn
// every second and fourth frame with only the buildings and their LODs, each
// taking over from the one before over its last 15% (ShadowMap.cpp's
// RING_...). Indoors only the player casts, and there are no rings.
// Real names unknown: new
class CEntity;

class CShadowMap {
public:
  // after the real-time shadows' update: the light, the box and the casters'
  // pass (passes, at Very High), when Shadow Quality is High or Very High and
  // the renderer draws the map; else off
  static void Update();
  // around the scene's draws (the mirror's buffer, RenderScene and the peds'
  // weapons): the stored meshes drawn between them receive the map
  static void BeginReceivers();
  static void EndReceivers();
  // whether this frame's map is drawn (Update's), and whether a point is in
  // its range (inside the box, short of where its shadows fade): the stencil,
  // real-time and blob shadows it stands for aren't drawn there. Indoors only
  // the player (and the vehicle he's in) casts into the map, so the others
  // keep their blobs there
  static bool IsOn();
  static bool Covers(const CVector &point, CEntity *pEntity);
  static void Shutdown();
  // #6075: the casters the last frame's passes drew (the performance
  // overlay's), and a pass's count of them
  static int32 GetNumCasters() { return ms_nCastersLastFrame; }
  static void CountCasters(int32 count) { ms_nCastersDrawn += count; }

private:
  static int32 ms_nCastersDrawn;     // this frame's passes'
  static int32 ms_nCastersLastFrame; // the last frame's
};
