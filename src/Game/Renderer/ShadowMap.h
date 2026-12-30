#pragma once

#include "../Maths/Vector.h"

// Not PC's (#6025): Shadow Quality High's shadow map (ShadowQuality.h), of
// the sun's light (the moon's at night, a near-vertical one indoors):
// cascaded (smap7). Four 4096x4096 cascades fitted to slices of the view out
// to where the time cycle's fog ends (a log/linear split; each slice's
// bounding sphere, so a cascade keeps its size as the camera turns, snapped
// to its texels so its edges don't crawl), and a near cascade over a 32 m box
// ahead of the camera (0.78 cm a texel), all in one atlas and drawn every
// frame. The box (cascade 0) and the near cascade take everything drawn of
// the world but its LODs: peds (with their weapons), vehicles (with who's in
// them), objects, buildings and dummies, the trees and props among them
// (their cut-outs alpha-tested); the far cascades what the scene draws there
// (a loaded building, else its LOD), every size, the farthest the buildings
// and LODs alone. The world's copies of a model are drawn as instances.
// Everything 3D drawn in the scene and its mirror receives it: the renderers'
// (RWMBR's) stored meshes, never Im2D or Im3D (water, sky, clouds, coronas,
// particles, decals, light pools, HUD). The receivers soften the near edges
// with the casters' height over them, and spread the far cascades' taps over
// each pixel's footprint. Indoors only the player casts, and there are no
// far cascades.
// Real names unknown: new
class CEntity;

class CShadowMap {
public:
  // after the real-time shadows' update: the light, the cascades and their
  // casters' passes, when Shadow Quality is High and the renderer draws the
  // map; else off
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
