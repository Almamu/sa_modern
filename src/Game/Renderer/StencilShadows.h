// PC only: StencilShadows.cpp's functions that other units call. libGTASA has
// no stencil shadows; these are their home, with StencilShadows.cpp's
// signatures.
#pragma once

#include "../Core/dma.h"

class CEntity;
class CVector;

bool AreStencilShadowsEnabled();
bool InitStencilShadows();
bool SetStencilShadowLightDirection(const CVector &vecDirection);
void ShutdownStencilShadows();
bool RenderStencilShadows();
bool CStencilShadows__Process(const CVector &vecCentre);

class CColTriangle;
class CRGBA;
class CStencilShadowObject;
class CCollisionData;

// Not PC's (#6145): sa_modern's own state and helpers of the stencil shadows,
// whose PC code is the free functions above and StencilShadows.cpp's
// CStencilShadowObject. Real names unknown: none of this is PC's.
class CStencilShadows {
public:
  // #6013: one entity's stencil shadow drawn at this fraction of its strength
  // (a bike crossfading into its rider's real-time shadow); nullptr for none
  static void SetStencilShadowFade(CEntity *pEntity, float fade);

private:
  // PC's free functions and CStencilShadowObject call the helpers below
  friend class CStencilShadowObject;
  friend bool RenderStencilShadows();
  friend bool RenderStencilShadowVolumes(const CRGBA &colourArg);
  friend bool someShittyCrash_afterCarBlownUp(CStencilShadowObject *pObject,
                                              const CVector &vecCentre);
  friend bool CStencilShadows__Process(const CVector &vecCentre);

  // #5948: a vehicle's shadow mesh's holes closed
  static int32 FindStencilShadowMeshCaps(const CCollisionData *pColData,
                                         CColTriangle **ppCaps);

  // #5788: a building's volume pushed to the first surface on each point's
  // way, a few rays a frame
  static int32 ms_nStencilShadowRaysLeft;
  static float FloorBuildingShadowPoint(const CVector &vecPoint,
                                        const CVector &vecLight, float fFloorZ);
  static float FindBuildingShadowFloor(const CVector *pPoints, int32 numPoints);
  static float CastBuildingShadowPoint(CEntity *pOwner, const CVector &vecPoint,
                                       const CVector &vecLight, float fFloorZ);
  static void UpdateBuildingShadowExtrudes(CStencilShadowObject *pObject,
                                           const CVector *pPoints,
                                           int32 numPoints,
                                           const CVector &vecLight);

  // #6013: SetStencilShadowFade's entity and fraction, and the volumes
  // RenderStencilShadowVolumes leaves out or draws alone
  static CEntity *ms_pStencilShadowFadedEntity;
  static float ms_fStencilShadowFade;
  static CEntity *ms_pStencilShadowVolumesSkip;
  static CEntity *ms_pStencilShadowVolumesOnly;
  static void RenderStencilShadowPass(float fade);
};
