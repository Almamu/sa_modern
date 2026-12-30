// Not PC's (#6025): Shadow Quality High's shadow map (ShadowMap.h). The map
// is drawn by RWMBR's renderers (port/linux/renderer: the caster and receiver
// shaders, SHADERFLAG_SHADOWCASTER and SHADERFLAG_SHADOWMAP, RQShader.h)
// through the PortShadowMap calls (bawines2.cpp); D3D9's driver answers
// PortShadowMapSupported with FALSE, and High draws Medium's shadows there.
// Real names unknown: new
#include "ShadowMap.h"
#include "../Core/Camera.h"
#include "../Core/Entity.h"
#include "../Core/Game.h"
#include "../Core/Renderer.h"
#include "../Core/TimeCycle.h"
#include "../Core/World.h"
#include "../Core/player.h"
#include "../Maths/Maths.h"
#include "../ModelInfo/ModelInfo.h"
#include "../Objects/Object.h"
#include "../Peds/Ped.h"
#include "../Peds/PlayerPed.h"
#include "../Vehicles/Vehicle.h"
#include "PostEffects.h"
#include "RealTimeShadow.h"
#include "ShadowQuality.h"

#include <rpworld.h>
#include <stdlib.h>
#include <string.h>

#include <rwcore.h>

// RWMBR's (bawines2.cpp), D3D9's (d3d9device.c), the null device's
// (render_null.cpp)
extern "C" RwBool PortShadowMapSupported(void);
extern "C" RwBool PortShadowMapRasterSetup(RwRaster *raster);
extern "C" void PortShadowMapBeginCasters(RwReal *matrix, RwInt32 viewportX,
                                          RwInt32 viewportY,
                                          RwInt32 viewportSize);
extern "C" void PortShadowMapEndCasters(void);
extern "C" void PortShadowMapBeginReceivers(RwRaster *map, const RwReal *matrix,
                                            const RwReal *params,
                                            const RwReal *light,
                                            const RwReal *cascade,
                                            const RwReal *rings);
extern "C" void PortShadowMapEndReceivers(void);
// RWMBR's (bawines2.cpp, perf1 #6005): the copies of a model as instances
extern "C" RwBool PortInstancingSupported(void);
extern "C" void PortInstancesSet(const RwReal *matrices, RwUInt32 count);
extern "C" void PortInstancesClear(void);

namespace {

const int32 MAP_SIZE = 5120;       // texels a side
const float MAP_HALF = 80.0f;      // the box's half width, metres (a tall
                                   // tree's crown, 60 m up, casts 50 m away;
                                   // smap7: was 64 m over 4096 texels, the
                                   // same 3.1 cm a texel 16 m further out)
const float MAP_AHEAD = 0.5f;      // how far ahead of the camera its centre
                                   // is, of the half width
const float MAP_DEPTH = 1000.0f;   // the box's depth each side of its centre
                                   // (RQES2ShaderBuilder.cpp's
                                   // SHADOW_DEPTH_RANGE is twice it): far
                                   // enough towards the light for the tallest
                                   // casters' tops at the scan's reach (the LS
                                   // tower, 330 m up, under an evening sun);
                                   // 300 m cut them off (#6025's review)
const float MAP_COVERED = 0.85f;   // where the shadows start to fade (of the
                                   // half width; the receiver's 0.85)
const float DARKNESS = 0.75f;      // the darkness at full shadow strength
const float NORMAL_OFFSET = 0.04f; // the receivers' normal offset, metres
const float DEPTH_BIAS = 0.12f;    // the receivers' depth bias, metres
const float MOON_MIN_SIN = 0.342f; // the moon kept at 20 degrees or more
// the scan's heights: the tallest casters' tops (Mount Chiliad's, 530 m up;
// downtown Los Santos' towers reach 330 m) and the lowest receivers (the sea
// bed's shallows and the canals), the box's column across the light between
// them, as far as these reaches
const float CASTER_TOP_Z = 550.0f;
const float RECEIVER_BOTTOM_Z = -10.0f;
const float CASTER_REACH_MAX = 700.0f;   // towards the light, metres
const float RECEIVER_REACH_MAX = 200.0f; // away from it
const uint8 CASTER_ALPHA_REF = 128;    // the cut-outs' alpha test in the pass:
                                       // half (a DXT1 cut-out's edge; texels
                                       // fainter than half, glass and the soft
                                       // fringes, cast nothing)
const int32 MAX_STATIC_CASTERS = 4096; // the world's casters gathered at once
const int32 MAX_INSTANCES = 1024;      // a set's most (RWMBR's RQ_INSTANCE_MAX)
const float LIT_LEVEL_NIGHT = 0.3f;    // the lit level at night
const float LIT_LEVEL_INDOORS = 0.5f;  // and indoors
// Very High's near cascade (#6025's review: a palm leaf's slim parts were
// lost from its shadow near CJ): a second map as large as the first, beside
// it in one raster, over a box four times smaller (0.78 cm a texel), ahead of
// the camera; with smaller biases than High's. The receivers soften the
// edges with the casters' height (RQES2ShaderBuilder.cpp's
// BuildShadowSoftPixel)
const int32 NEAR_SIZE = 4096;  // the near map's texels a side
const float NEAR_HALF = 16.0f; // the near box's half width, metres
const float NEAR_AHEAD = 0.5f; // how far ahead of the camera its centre is,
                               // of its half width (CJ is in it)
const float NEAR_NORMAL_OFFSET = 0.02f; // Very High's normal offset, metres
const float NEAR_DEPTH_BIAS = 0.03f;    // the near cascade's depth bias
const float FAR_DEPTH_BIAS = 0.08f;     // and the far one's at Very High
// smap7 (#6025's phase 2): the far rings, beyond the box out to the draw
// distance, at High and Very High, outdoors. Each is a 2048x2048 square of the
// atlas over a larger box, with only the large casters: the buildings (no
// peds, vehicles, objects or dummies) at least so large, without the cut-out
// and see-through models (draw last or additive: foliage, glass), and the
// LODs, which stand in for a building whose LOD is loaded (so a tower past
// its own streaming range casts). Ring 0 is 512 m across (25 cm a texel),
// drawn every second frame; ring 1 reaches as far as the Draw Distance
// setting and the time cycle's far clip let things be drawn (RING_REACH
// times the setting: 1 km at 4.0), drawn every fourth; off when that's
// hardly further than ring 0. Each keeps the matrix it was drawn with, so a
// ring drawn a few frames ago is still where it was; only buildings are in
// them, so nothing in them moves meanwhile. Each ring has its own depth
// range, RING_DEPTH each side of its centre along the light (the corners of
// a 1.7 km box under a low sun are more than MAP_DEPTH away)
const int32 RING_SIZE = 2048; // texels a side
const int32 NUM_RINGS = 2;
const float RING0_HALF = 256.0f; // ring 0's half width, metres
const float RING_AHEAD[NUM_RINGS] = {0.5f, 0.35f}; // of each one's half width
const float RING_MIN_RADIUS[NUM_RINGS] = {8.0f, 16.0f}; // the casters' bounds
const float RING_REACH = 250.0f;     // metres ahead per unit of Draw Distance
const float RING1_MIN_HALF = 384.0f; // ring 1's least, or none
// ring 1's half width in whole steps, so its texels keep their size while the
// far clip changes with the hour and the weather (else its shadows' edges
// crawled as it was drawn again at a slightly different size)
const float RING1_HALF_STEP = 64.0f;
// the receivers' filter lattice in each ring, in texels
// (RQES2ShaderBuilder.cpp's SHADOW_RING_STEP): its 4x4 cubic B-spline about as
// wide in metres in both rings. Each ring's centre is snapped to it, so the
// filtered edges don't crawl as the camera moves
const int32 RING_STEP[NUM_RINGS] = {2, 1};
const float RING_DEPTH = 2000.0f; // each side of a ring's centre
// a ring's depth bias, in its texels, and slope bias, in its lattice's steps
// (per step of a comparison's distance from the point): a LOD's ground and the
// detailed ground it stands for are a little apart, and at a low sun one
// shadowed the other in streaks without the larger bias (Red County's hills)
const float RING_DEPTH_BIAS = 3.0f;
const float RING_SLOPE_BIAS = 1.5f;
// a ring drawn again before its turn: when the light has turned more than
// about 0.3 degrees, or the camera moved more than so much of its half width
const float RING_TURN_COS = 0.999986f;
const float RING_MOVE = 0.15f;
// the atlas (RQES2ShaderBuilder.cpp's SHADOW_ATLAS_...): the box's map at the
// left, the rings' column next to it (ring 0 at its bottom, ring 1 above),
// and at Very High the near cascade's map last
const int32 RING_X = MAP_SIZE;
const int32 NEAR_X = MAP_SIZE + RING_SIZE;

RwCamera *pCamera;
RwCamera *pNearCamera; // Very High's
RwRaster *pRaster;     // the atlas
bool bCascades;        // whether it holds the near map (Very High's)
bool bOn;
bool bReceiving;
CVector vecCentre, vecRight, vecUp, vecAt; // the box and the light's axes
CVector vecNearCentre;                     // Very High's near box
CVector vecBoxCentre; // the box being drawn (the far or the near one)
float fBoxHalf;       // and its half width
float aMatrix[16];
float aNearMatrix[16];
float aParams[4];
float aLight[4];
float aCascade[4];
float fBoxDepth;    // the box being drawn's depth each side of its centre
float fMinRadius;   // and its casters' least bound (0: all, the box's)
bool bRingLodsOnly; // and whether they're the big buildings' alone (ring 1)
// the far rings (smap7)
struct ShadowRing {
  RwCamera *pCamera;
  bool bValid;       // drawn since the atlas was made, and outdoors
  float fHalf;       // its half width, as drawn
  CVector vecCentre; // and where
  CVector vecAt;     // with the light's way then
  float aMatrix[16]; // the world to its clip space, then
};
ShadowRing aRingCascades[NUM_RINGS];
uint32 nFrame;
// the receivers' (ShadowRing0, ShadowRing1, ShadowRings): each ring's matrix
// from the map's coordinates to its own, then their biases
float aRings[2 * 16 + 4];

RwCamera *CreateMapCamera(float half, float depth) {
  RwCamera *camera = RwCameraCreate();
  if (!camera)
    return nullptr;
  RwCameraSetFrame(camera, RwFrameCreate());
  RwCameraSetRaster(camera, pRaster);
  RwCameraSetProjection(camera, rwPARALLEL);
  RwCameraSetNearClipPlane(camera, 1.0f);
  RwCameraSetFarClipPlane(camera, 2.0f * depth);
  RwV2d window = {half, half};
  RwCameraSetViewWindow(camera, &window);
  return camera;
}

void DestroyMapCamera(RwCamera *&camera) {
  if (!camera)
    return;
  RwFrame *frame = RwCameraGetFrame(camera);
  RwCameraSetRaster(camera, nullptr);
  if (frame) {
    RwCameraSetFrame(camera, nullptr);
    RwFrameDestroy(frame);
  }
  RwCameraDestroy(camera);
  camera = nullptr;
}

// the atlas and its cameras: the box's map and the rings' column (High's,
// 7168x5120), and at Very High the near map after them (11264x5120)
bool CreateCamera(bool cascades) {
  bCascades = cascades;
  pRaster = RwRasterCreate(cascades ? NEAR_X + NEAR_SIZE : NEAR_X, MAP_SIZE, 0,
                           rwRASTERTYPECAMERATEXTURE);
  if (!pRaster || !PortShadowMapRasterSetup(pRaster)) {
    CShadowMap::Shutdown();
    return false;
  }
  pCamera = CreateMapCamera(MAP_HALF, MAP_DEPTH);
  if (cascades)
    pNearCamera = CreateMapCamera(NEAR_HALF, MAP_DEPTH);
  bool made = pCamera && RwCameraGetFrame(pCamera) &&
              (!cascades || (pNearCamera && RwCameraGetFrame(pNearCamera)));
  for (int32 k = 0; k < NUM_RINGS; k++) {
    ShadowRing &ring = aRingCascades[k];
    ring.pCamera = CreateMapCamera(RING0_HALF, RING_DEPTH);
    ring.bValid = false;
    made = made && ring.pCamera && RwCameraGetFrame(ring.pCamera);
  }
  if (!made) {
    CShadowMap::Shutdown();
    return false;
  }
  return true;
}

// the direction to the light and the darkness of its shadows: the sun by day,
// the moon (the opposite way, at 20 degrees or more) by night, each fading to
// nothing near the horizon so the change between them never shows; a near
// vertical light indoors. None under night vision or infrared. Also the
// scene's lit level, the pre-lit brightness the receivers' shadows fade
// under (1 by day, LIT_LEVEL_NIGHT at night, LIT_LEVEL_INDOORS indoors)
float SmoothStep(float from, float to, float x) {
  float t = (x - from) / (to - from);
  t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
  return t * t * (3.0f - 2.0f * t);
}

float FindLight(CVector &toLight, float &litLevel) {
  toLight = CVector(0.0f, 0.0f, 1.0f);
  litLevel = 1.0f;
  if (CPostEffects::m_bNightVision || CPostEffects::m_bInfraredVision)
    return 0.0f;
  float darkness = CTimeCycle::GetShadowStrength() / 255.0f * DARKNESS;
  if (CGame::currArea != 0) {
    toLight = CVector(0.05f, 0.03f, 1.0f);
    toLight.Normalise();
    litLevel = LIT_LEVEL_INDOORS;
    return darkness;
  }
  const CVector &toSun =
      CTimeCycle::m_VectorToSun[CTimeCycle::m_CurrentStoredValue];
  litLevel = LIT_LEVEL_NIGHT +
             (1.0f - LIT_LEVEL_NIGHT) * SmoothStep(-0.05f, 0.1f, toSun.z);
  float fade;
  if (toSun.z >= 0.0f) {
    toLight = toSun;
    fade = toSun.z;
  } else {
    toLight = CVector(-toSun.x, -toSun.y, -toSun.z);
    fade = toLight.z;
    if (toLight.z < MOON_MIN_SIN) {
      float flat = CMaths::Sqrt(toLight.x * toLight.x + toLight.y * toLight.y);
      float scale = CMaths::Sqrt(1.0f - MOON_MIN_SIN * MOON_MIN_SIN) /
                    (flat > 0.0001f ? flat : 1.0f);
      toLight = CVector(toLight.x * scale, toLight.y * scale, MOON_MIN_SIN);
    }
  }
  // from 0.02 to 0.12 of the sine of the light's height
  return darkness * SmoothStep(0.02f, 0.12f, fade);
}

// a box's centre, so far ahead of the camera, snapped to its map's texels
// (size a side) across the light (along it, the depth needs no snapping), and
// its camera placed there, depth back along the light. The near box's centre
// is as deep along the light as the far one's (depthAlong), so the two maps'
// depths are the same
CVector PlaceMapCamera(RwCamera *camera, float half, float ahead, int32 size,
                       float depth, const float *depthAlong) {
  CVector front = TheCamera.Cams[TheCamera.ActiveCam].Front;
  front.z = 0.0f;
  float flat = front.Magnitude();
  CVector centre = TheCamera.GetPosition();
  if (flat > 0.0001f)
    centre += front * (half * ahead / flat);

  const float texel = 2.0f * half / size;
  float r = CMaths::Floor(DotProduct(centre, vecRight) / texel + 0.5f) * texel;
  float u = CMaths::Floor(DotProduct(centre, vecUp) / texel + 0.5f) * texel;
  float a = depthAlong ? *depthAlong : DotProduct(centre, vecAt);
  CVector snapped = vecRight * r + vecUp * u + vecAt * a;

  RwFrame *frame = RwCameraGetFrame(camera);
  RwMatrix *m = RwFrameGetMatrix(frame);
  m->right = *(RwV3d *)&vecRight;
  m->up = *(RwV3d *)&vecUp;
  m->at = *(RwV3d *)&vecAt;
  CVector pos = snapped - vecAt * depth;
  m->pos = *(RwV3d *)&pos;
  RwMatrixUpdate(m);
  RwFrameUpdateObjects(frame);
  return snapped;
}

// the light's axes and the boxes' centres
void PlaceBox(const CVector &toLight) {
  vecAt = CVector(-toLight.x, -toLight.y, -toLight.z);
  vecRight = CrossProduct(CVector(0.0f, 1.0f, 0.0f), vecAt);
  vecRight.Normalise();
  vecUp = CrossProduct(vecAt, vecRight);
  vecUp.Normalise();

  vecCentre = PlaceMapCamera(pCamera, MAP_HALF, MAP_AHEAD, MAP_SIZE, MAP_DEPTH,
                             nullptr);
  if (pNearCamera) {
    const float along = DotProduct(vecCentre, vecAt);
    vecNearCentre = PlaceMapCamera(pNearCamera, NEAR_HALF, NEAR_AHEAD,
                                   NEAR_SIZE, MAP_DEPTH, &along);
  }
}

// whether a sphere's shadow can fall in the box being drawn: across the
// light, inside it
bool InBox(const CVector &centre, float radius) {
  CVector d = centre - vecBoxCentre;
  return CMaths::Abs(DotProduct(d, vecRight)) < fBoxHalf + radius &&
         CMaths::Abs(DotProduct(d, vecUp)) < fBoxHalf + radius &&
         CMaths::Abs(DotProduct(d, vecAt)) < fBoxDepth;
}

RpAtomic *RenderCasterAtomicCB(RpAtomic *atomic, void *) {
  if (RpAtomicGetFlags(atomic) & rpATOMICRENDER)
    AtomicDefaultRenderCallBack(atomic);
  return atomic;
}

// an entity's atomics as they're drawn now, past the visibility plugins'
// callbacks (which would sort the translucent ones into the scene's lists)
void RenderCasterObject(CEntity *pEntity) {
  RwObject *object = pEntity->GetRwObject();
  if (!object)
    return;
  CShadowMap::CountCasters(1); // #6075
  if (RwObjectGetType(object) == rpATOMIC)
    RenderCasterAtomicCB((RpAtomic *)object, nullptr);
  else if (RwObjectGetType(object) == rpCLUMP)
    RpClumpForAllAtomics((RpClump *)object, RenderCasterAtomicCB, nullptr);
}

void RenderCasterPed(CPed *pPed) {
  if (!pPed || !pPed->GetRwObject() || !pPed->GetIsVisible())
    return;
  if (pPed->GetScanCode() == CWorld::GetCurrentScanCode())
    return;
  pPed->SetScanCode(CWorld::GetCurrentScanCode());
  RenderCasterObject(pPed);
  RenderPedWeaponAndJetPackForShadow(pPed);
}

// the world's casters drawn as one atomic each (buildings, dummies, objects:
// the trees and props among them), gathered by the scan and drawn by geometry,
// the copies of a model as instances where the renderer draws them
// (PortInstancesSet, as CRenderer::GroupInstances does for the scene)
struct StaticCaster {
  RpGeometry *pGeometry;
  RpAtomic *pAtomic;
};
StaticCaster aStaticCasters[MAX_STATIC_CASTERS];
int32 numStaticCasters;
RwReal aInstanceMatrices[MAX_INSTANCES][16];

int CompareStaticCasters(const void *a, const void *b) {
  const uintptr_t ga = (uintptr_t)((const StaticCaster *)a)->pGeometry;
  const uintptr_t gb = (uintptr_t)((const StaticCaster *)b)->pGeometry;
  return ga < gb ? -1 : (ga > gb ? 1 : 0);
}

void RenderStaticCasters() {
  CShadowMap::CountCasters(numStaticCasters); // #6075
  qsort(aStaticCasters, numStaticCasters, sizeof(StaticCaster),
        CompareStaticCasters);
  const bool instancing = PortInstancingSupported() != FALSE;
  for (int32 first = 0; first < numStaticCasters;) {
    int32 end = first + 1;
    while (end < numStaticCasters && end - first < MAX_INSTANCES &&
           aStaticCasters[end].pGeometry == aStaticCasters[first].pGeometry)
      end++;
    if (instancing && end - first >= 2) {
      // the object matrix as RWMBR's atomic node loads it (Renderer.cpp's
      // GroupInstances)
      for (int32 c = first; c < end; c++) {
        RwReal *pMatrix = aInstanceMatrices[c - first];
        memcpy(pMatrix,
               RwFrameGetLTM(RpAtomicGetFrame(aStaticCasters[c].pAtomic)),
               15 * sizeof(RwReal));
        pMatrix[3] = pMatrix[7] = pMatrix[11] = 0.0f;
        pMatrix[15] = 1.0f;
      }
      PortInstancesSet(aInstanceMatrices[0], end - first);
      AtomicDefaultRenderCallBack(aStaticCasters[first].pAtomic);
      PortInstancesClear();
    } else {
      for (int32 c = first; c < end; c++)
        AtomicDefaultRenderCallBack(aStaticCasters[c].pAtomic);
    }
    first = end;
  }
  numStaticCasters = 0;
}

// what casts into a far ring (smap7): a building (the lists RenderCasters
// gives the rings are the buildings') at least so large, not drawn last or
// additive (foliage, glass), and not one whose LOD is loaded: the LOD casts
// for it (a LOD casts, and its children's LODs, so a tower beyond its own
// streaming range casts)
bool IsRingCaster(CEntity *pEntity) {
  if (pEntity->GetBoundRadius() < fMinRadius)
    return false;
  CBaseModelInfo *pModelInfo =
      CModelInfo::GetModelInfo(pEntity->GetModelIndex());
  if (!pModelInfo || pModelInfo->GetDrawLast() || pModelInfo->GetDrawAdditive())
    return false;
  CEntity *pLod = pEntity->GetLod();
  return !pLod || !pLod->GetRwObject();
}

// what in a sector's lists casts: everything drawn of the world but its LODs
// (an entity that stands in for others far away: GetNumLodChildren; a
// big building without them, a tall tree, casts)
// (#6025's review: the user found a world where only some things cast looks
// wrong). Each is drawn once (the scan code), in the current area, inside the
// box; the dynamic things at once, the world's single atomics gathered for
// RenderStaticCasters
void RenderCasterList(CPtrNode *pNode) {
  for (; pNode; pNode = pNode->GetNextPtr()) {
    CEntity *pEntity = (CEntity *)pNode->GetPtr();
    if (pEntity->GetScanCode() == CWorld::GetCurrentScanCode())
      continue;
    if (!pEntity->GetRwObject() || !pEntity->GetIsVisible() ||
        !pEntity->IsInCurrentArea())
      continue;
    if (fMinRadius > 0.0f) {
      if (!IsRingCaster(pEntity))
        continue;
    } else if (pEntity->GetNumLodChildren() > 0)
      continue;
    if (pEntity->GetIsTypeObject()) {
      CObject *pObject = (CObject *)pEntity;
      if (pObject->m_nObjectFlags.bHasExploded ||
          pObject->m_nObjectFlags.bHasBeenShattered)
        continue;
    }
    CVector centre;
    pEntity->GetBoundCentre(centre);
    if (!InBox(centre, pEntity->GetBoundRadius()))
      continue;
    if (pEntity->GetIsTypePed()) {
      RenderCasterPed((CPed *)pEntity);
      continue;
    }
    pEntity->SetScanCode(CWorld::GetCurrentScanCode());
    RwObject *object = pEntity->GetRwObject();
    if (!pEntity->GetIsTypeVehicle() && RwObjectGetType(object) == rpATOMIC) {
      RpAtomic *pAtomic = (RpAtomic *)object;
      if (!(RpAtomicGetFlags(pAtomic) & rpATOMICRENDER))
        continue;
      if (numStaticCasters == MAX_STATIC_CASTERS)
        RenderStaticCasters();
      aStaticCasters[numStaticCasters].pGeometry = RpAtomicGetGeometry(pAtomic);
      aStaticCasters[numStaticCasters].pAtomic = pAtomic;
      numStaticCasters++;
      continue;
    }
    RenderCasterObject(pEntity);
    if (pEntity->GetIsTypeVehicle()) {
      CVehicle *pVehicle = (CVehicle *)pEntity;
      RenderCasterPed(pVehicle->pDriver);
      for (int32 i = 0; i < pVehicle->m_nMaxPassengers && i < MAX_PASSENGERS;
           i++)
        RenderCasterPed(pVehicle->pPassengers[i]);
    }
  }
}

// the sectors the box's column crosses: everything whose shadow can fall in the
// box lies in it, across the light, at some height. The column leans towards
// the light going up and away from it going down, so the sectors are a strip
// along the light's way: from the lowest receivers' height (the street under a
// rooftop camera) to the tallest casters' tops (the downtown towers over it).
// Each entity's sphere is tested against the column itself (InBox). Was: the
// box at the camera's height and towards the light as far as an 80 m caster's
// shadow, at most 120 m (#6025's review: the towers by the LS tower lost their
// shadows on the roofs, or had them come and go as the camera moved, and on a
// rooftop the street below lost every shadow)
void RenderCasters(const CVector &toLight) {
  const float flat =
      CMaths::Sqrt(toLight.x * toLight.x + toLight.y * toLight.y);
  float up = 0.0f, down = 0.0f; // the strip's ends, along the light's way
  float dirX = 0.0f, dirY = 0.0f;
  if (flat > 0.0001f) {
    dirX = toLight.x / flat;
    dirY = toLight.y / flat;
    // metres across per metre of height (toLight.z is 0.342 or more by night,
    // and the shadows are gone below 0.02 by day)
    const float lean = flat / CMaths::Max(toLight.z, 0.01f);
    up = CMaths::Min(CMaths::Max(CASTER_TOP_Z - vecBoxCentre.z, 0.0f) * lean,
                     CASTER_REACH_MAX);
    down = CMaths::Min(CMaths::Max(vecBoxCentre.z - RECEIVER_BOTTOM_Z, 0.0f) *
                           lean,
                       RECEIVER_REACH_MAX);
  }
  const float side = fBoxHalf * 1.42f; // the box's corners, at any turn
  const float fromX = vecBoxCentre.x - dirX * down;
  const float fromY = vecBoxCentre.y - dirY * down;
  const float length = up + down;
  const float minX = CMaths::Min(fromX, fromX + dirX * length) - side;
  const float maxX = CMaths::Max(fromX, fromX + dirX * length) + side;
  const float minY = CMaths::Min(fromY, fromY + dirY * length) - side;
  const float maxY = CMaths::Max(fromY, fromY + dirY * length) + side;
  int32 left = MAX((int32)SECTOR_FROM_COORD(minX), 0);
  int32 top = MAX((int32)SECTOR_FROM_COORD(minY), 0);
  int32 right = MIN((int32)SECTOR_FROM_COORD(maxX), NUM_SECTORS_X - 1);
  int32 bottom = MIN((int32)SECTOR_FROM_COORD(maxY), NUM_SECTORS_Y - 1);
  // a sector is in the strip when its centre is within the box's corners and
  // half a sector's diagonal (35.4 m) of the strip's middle line
  const float reach = side + 35.4f;

  CWorld::AdvanceCurrentScanCode();
  // a far ring's (smap7): the big buildings (the LODs, and the buildings
  // drawn so far they're kept with them) are in the LOD sectors' lists (200 m
  // a side), not the sectors'; ring 1 has those alone, ring 0 the sectors'
  // buildings too
  if (fMinRadius > 0.0f) {
    const int32 lodLeft = MAX((int32)WORLD_TO_LOD_SECTOR(minX), 0);
    const int32 lodTop = MAX((int32)WORLD_TO_LOD_SECTOR(minY), 0);
    const int32 lodRight =
        MIN((int32)WORLD_TO_LOD_SECTOR(maxX), NUM_LOD_SECTORS_X - 1);
    const int32 lodBottom =
        MIN((int32)WORLD_TO_LOD_SECTOR(maxY), NUM_LOD_SECTORS_Y - 1);
    const float lodReach = side + 141.5f; // half a LOD sector's diagonal
    for (int32 y = lodTop; y <= lodBottom; y++) {
      for (int32 x = lodLeft; x <= lodRight; x++) {
        const float cx = (x - 15 + 0.5f) * 200.0f - fromX;
        const float cy = (y - 15 + 0.5f) * 200.0f - fromY;
        float along = cx * dirX + cy * dirY;
        along = along < 0.0f ? 0.0f : (along > length ? length : along);
        const float ox = cx - dirX * along, oy = cy - dirY * along;
        if (ox * ox + oy * oy <= lodReach * lodReach)
          RenderCasterList(CWorld::GetLodPtrList(x, y).GetHeadPtr());
      }
    }
    if (bRingLodsOnly) {
      RenderStaticCasters();
      return;
    }
  }
  for (int32 y = top; y <= bottom; y++) {
    for (int32 x = left; x <= right; x++) {
      const float cx = (x - 60 + 0.5f) * 50.0f - fromX;
      const float cy = (y - 60 + 0.5f) * 50.0f - fromY;
      float along = cx * dirX + cy * dirY;
      along = along < 0.0f ? 0.0f : (along > length ? length : along);
      const float ox = cx - dirX * along, oy = cy - dirY * along;
      if (ox * ox + oy * oy > reach * reach)
        continue;
      CRepeatSector &repeat = CWorld::GetRepeatSector(x, y);
      CSector &sector = CWorld::GetSector(x, y);
      if (fMinRadius > 0.0f) {
        // ring 0's: the buildings alone
        RenderCasterList(sector.GetOverlapBuildingPtrList().GetHeadPtr());
        continue;
      }
      RenderCasterList(repeat.GetOverlapVehiclePtrList().GetHeadPtr());
      RenderCasterList(repeat.GetOverlapPedPtrList().GetHeadPtr());
      RenderCasterList(repeat.GetOverlapObjectPtrList().GetHeadPtr());
      RenderCasterList(sector.GetOverlapBuildingPtrList().GetHeadPtr());
      RenderCasterList(sector.GetOverlapDummyPtrList().GetHeadPtr());
    }
  }
  RenderStaticCasters();
}

// indoors only the player casts, with his weapon and jetpack, and the vehicle
// he's in (#6025's review in Madd Dogg's mansion: the furniture's, the walls'
// and the other peds' shadows clashed with the interiors' baked shading and
// looked wrong). Was: everything below a cut 1.3 m over the player's centre
// (the map's near plane), so the ceiling and the floors above cast nothing
bool IsPlayerCaster(CEntity *pEntity) {
  CPlayerPed *pPlayer = FindPlayerPed();
  return pPlayer && (pEntity == pPlayer || (pPlayer->m_nPedFlags.bInVehicle &&
                                            pEntity == pPlayer->m_pMyVehicle));
}

void RenderInteriorCasters() {
  CPlayerPed *pPlayer = FindPlayerPed();
  if (!pPlayer)
    return;
  CWorld::AdvanceCurrentScanCode();
  CVehicle *pVehicle =
      pPlayer->m_nPedFlags.bInVehicle ? pPlayer->m_pMyVehicle : nullptr;
  if (pVehicle && pVehicle->GetRwObject() && pVehicle->GetIsVisible())
    RenderCasterObject(pVehicle);
  RenderCasterPed(pPlayer);
}

// a box's caster pass: its camera on the atlas, its square of it (from the
// atlas's bottom left) cleared and the casters drawn, with its matrix kept;
// a far ring's (ring, else -1) with only its large casters
bool RenderMap(RwCamera *camera, const CVector &centre, float half, float depth,
               int32 x, int32 y, int32 size, int32 ring, float *matrix,
               const CVector &toLight) {
  if (!RwCameraBeginUpdate(camera))
    return false;
  vecBoxCentre = centre;
  fBoxHalf = half;
  fBoxDepth = depth;
  fMinRadius = ring >= 0 ? RING_MIN_RADIUS[ring] : 0.0f;
  bRingLodsOnly = ring == NUM_RINGS - 1;
  PortShadowMapBeginCasters(matrix, x, y, size);
  if (CGame::currArea != 0)
    RenderInteriorCasters();
  else
    RenderCasters(toLight);
  PortShadowMapEndCasters();
  RwCameraEndUpdate(camera);
  return true;
}

// the far rings' matrices (smap7): 4x4, column-major (GL's, as the map's)
void MultiplyMatrices(const float *a, const float *b, float *out) {
  for (int32 c = 0; c < 4; c++)
    for (int32 r = 0; r < 4; r++) {
      float sum = 0.0f;
      for (int32 k = 0; k < 4; k++)
        sum += a[k * 4 + r] * b[c * 4 + k];
      out[c * 4 + r] = sum;
    }
}

// an affine matrix's inverse (the maps' are: orthographic, w 1)
void InvertAffine(const float *m, float *out) {
  const float a = m[0], b = m[4], c = m[8];
  const float d = m[1], e = m[5], f = m[9];
  const float g = m[2], h = m[6], i = m[10];
  const float co0 = e * i - f * h, co1 = f * g - d * i, co2 = d * h - e * g;
  float det = a * co0 + b * co1 + c * co2;
  det = CMaths::Abs(det) > 1e-30f ? 1.0f / det : 0.0f;
  out[0] = co0 * det;
  out[1] = co1 * det;
  out[2] = co2 * det;
  out[4] = (c * h - b * i) * det;
  out[5] = (a * i - c * g) * det;
  out[6] = (b * g - a * h) * det;
  out[8] = (b * f - c * e) * det;
  out[9] = (c * d - a * f) * det;
  out[10] = (a * e - b * d) * det;
  for (int32 r = 0; r < 3; r++)
    out[12 + r] = -(out[r] * m[12] + out[4 + r] * m[13] + out[8 + r] * m[14]);
  out[3] = out[7] = out[11] = 0.0f;
  out[15] = 1.0f;
}

// a ring's matrix for the receivers: the map's coordinates (0 to 1, the clip
// space's halved and moved) back to the world, then to the ring's clip space
// as it was drawn, and to its coordinates
void RingReceiverMatrix(const float *ringClip, float *out) {
  static const float toClip[16] = {2.0f,  0.0f,  0.0f,  0.0f, 0.0f, 2.0f,
                                   0.0f,  0.0f,  0.0f,  0.0f, 2.0f, 0.0f,
                                   -1.0f, -1.0f, -1.0f, 1.0f};
  static const float fromClip[16] = {0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f,
                                     0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f,
                                     0.5f, 0.5f, 0.5f, 1.0f};
  float inverse[16], a[16], b[16];
  InvertAffine(aMatrix, inverse);
  MultiplyMatrices(inverse, toClip, a);
  MultiplyMatrices(ringClip, a, b);
  MultiplyMatrices(fromClip, b, out);
}

// ring 1's half width from how far things are drawn (none when it would be
// hardly larger than ring 0)
float RingHalf(int32 k) {
  if (k == 0)
    return RING0_HALF;
  const float reach = CMaths::Min(RING_REACH * CRenderer::GetLodDistanceScale(),
                                  CTimeCycle::GetFarClip());
  float half = reach / (RING_AHEAD[1] + MAP_COVERED);
  half =
      -CMaths::Floor(-half / RING1_HALF_STEP) * RING1_HALF_STEP; // rounded up
  return half >= RING1_MIN_HALF ? half : 0.0f;
}

// the far rings due this frame drawn: ring 0 on odd frames, ring 1 on every
// fourth, each sooner when it's never been drawn, its size changed, the light
// turned or the camera moved far. Indoors they're off
bool RenderRings(const CVector &toLight) {
  nFrame++;
  for (int32 k = 0; k < NUM_RINGS; k++) {
    ShadowRing &ring = aRingCascades[k];
    const float half = CGame::currArea != 0 ? 0.0f : RingHalf(k);
    if (half <= 0.0f) {
      ring.bValid = false;
      continue;
    }
    bool due = !ring.bValid ||
               (k == 0 ? (nFrame & 1) != 0 : (nFrame & 3) == 2) ||
               CMaths::Abs(half - ring.fHalf) > 0.05f * half ||
               DotProduct(ring.vecAt, vecAt) < RING_TURN_COS;
    if (!due) {
      CVector moved = TheCamera.GetPosition() - ring.vecCentre;
      moved.z = 0.0f;
      due = moved.Magnitude() > (RING_AHEAD[k] + RING_MOVE) * ring.fHalf;
    }
    if (!due)
      continue;
    RwV2d window = {half, half};
    RwCameraSetViewWindow(ring.pCamera, &window);
    const CVector centre =
        PlaceMapCamera(ring.pCamera, half, RING_AHEAD[k],
                       RING_SIZE / RING_STEP[k], RING_DEPTH, nullptr);
    ring.bValid = false;
    if (!RenderMap(ring.pCamera, centre, half, RING_DEPTH, RING_X,
                   k * RING_SIZE, RING_SIZE, k, ring.aMatrix, toLight))
      return false;
    ring.bValid = true;
    ring.fHalf = half;
    ring.vecCentre = centre;
    ring.vecAt = vecAt;
  }
  return true;
}

// the receivers' ring matrices and biases from the rings as last drawn
void SetRingReceivers() {
  memset(aRings, 0, sizeof(aRings));
  for (int32 k = 0; k < NUM_RINGS; k++) {
    const ShadowRing &ring = aRingCascades[k];
    if (!ring.bValid)
      continue; // a matrix of zeroes: the ring's edge everywhere
    RingReceiverMatrix(ring.aMatrix, aRings + 16 * k);
    const float texel = 2.0f * ring.fHalf / RING_SIZE;
    aRings[32 + 2 * k] = RING_DEPTH_BIAS * texel / (2.0f * RING_DEPTH);
    aRings[33 + 2 * k] =
        RING_SLOPE_BIAS * texel * RING_STEP[k] / (2.0f * RING_DEPTH);
  }
}

} // namespace

bool IsShadowMapSupported() { return PortShadowMapSupported() != FALSE; }

int32 CShadowMap::ms_nCastersDrawn;
int32 CShadowMap::ms_nCastersLastFrame;

void CShadowMap::Update() {
  ms_nCastersLastFrame = ms_nCastersDrawn; // #6075
  ms_nCastersDrawn = 0;
  bOn = false;
  if (!IsShadowMapChosen() || !IsShadowMapSupported())
    return;
  const bool cascades = GetShadowQuality() == SHADOW_QUALITY_VERY_HIGH;
  CVector toLight;
  float litLevel;
  float darkness = FindLight(toLight, litLevel);
  if (darkness <= 0.001f)
    return;
  if (pCamera && bCascades != cascades)
    Shutdown();
  if (!pCamera && !CreateCamera(cascades))
    return;
  PlaceBox(toLight);

  void *fog, *cull, *alphaFunction, *alphaRef, *address;
  RwRenderStateGet(rwRENDERSTATEFOGENABLE, &fog);
  RwRenderStateGet(rwRENDERSTATECULLMODE, &cull);
  RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &alphaFunction);
  RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &alphaRef);
  RwRenderStateGet(rwRENDERSTATETEXTUREADDRESS, &address);
  // the casters' textures repeat, as in the scene's draws: RWMBR's renderers
  // take a texture's addressing from this state when its raster is set, not
  // from the texture, and what's drawn before the map leaves it clamped. A
  // texture that tiles (the redwoods' sm_pinetreebit crowns, whose coordinates
  // run past 1) read only its transparent edge clamped, and its cut-outs cast
  // nothing. No raster set first, so the first caster's is set again with it
  RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
  RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void *)rwTEXTUREADDRESSWRAP);
  RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
  RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLNONE);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION,
                   (void *)rwALPHATESTFUNCTIONGREATEREQUAL);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF,
                   (void *)(uintptr_t)CASTER_ALPHA_REF);

  // each square cleared as it's drawn (a ring not due keeps what it holds)
  bool drawn = RenderMap(pCamera, vecCentre, MAP_HALF, MAP_DEPTH, 0, 0,
                         MAP_SIZE, -1, aMatrix, toLight);
  if (drawn && cascades)
    drawn = RenderMap(pNearCamera, vecNearCentre, NEAR_HALF, MAP_DEPTH, NEAR_X,
                      0, NEAR_SIZE, -1, aNearMatrix, toLight);
  if (drawn)
    drawn = RenderRings(toLight);

  RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, address);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, alphaRef);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, alphaFunction);
  RwRenderStateSet(rwRENDERSTATECULLMODE, cull);
  RwRenderStateSet(rwRENDERSTATEFOGENABLE, fog);
  if (!drawn)
    return;

  aParams[0] = darkness;
  aParams[1] = cascades ? NEAR_NORMAL_OFFSET : NORMAL_OFFSET;
  aParams[2] = (float)RwRasterGetWidth(pRaster); // the atlas's width
  aParams[3] = (cascades ? FAR_DEPTH_BIAS : DEPTH_BIAS) / (2.0f * MAP_DEPTH);
  aLight[0] = toLight.x;
  aLight[1] = toLight.y;
  aLight[2] = toLight.z;
  aLight[3] = litLevel;
  aCascade[0] = aCascade[1] = aCascade[2] = aCascade[3] = 0.0f;
  if (cascades) {
    // the near map's coordinates from the far one's: the boxes share the
    // light's axes and depth, so near = (far - corner) * scale. The corner
    // from where both matrices put one point (the near box's centre), which
    // keeps each camera's half-texel shift
    const float scale = MAP_HALF / NEAR_HALF;
    const CVector &p = vecNearCentre;
    float farU = 0.5f + 0.5f * (aMatrix[0] * p.x + aMatrix[4] * p.y +
                                aMatrix[8] * p.z + aMatrix[12]);
    float farV = 0.5f + 0.5f * (aMatrix[1] * p.x + aMatrix[5] * p.y +
                                aMatrix[9] * p.z + aMatrix[13]);
    float nearU = 0.5f + 0.5f * (aNearMatrix[0] * p.x + aNearMatrix[4] * p.y +
                                 aNearMatrix[8] * p.z + aNearMatrix[12]);
    float nearV = 0.5f + 0.5f * (aNearMatrix[1] * p.x + aNearMatrix[5] * p.y +
                                 aNearMatrix[9] * p.z + aNearMatrix[13]);
    aCascade[0] = scale;
    aCascade[1] = farU - nearU / scale;
    aCascade[2] = farV - nearV / scale;
    aCascade[3] = NEAR_DEPTH_BIAS / (2.0f * MAP_DEPTH);
  }
  SetRingReceivers();
  bOn = true;
}

void CShadowMap::BeginReceivers() {
  if (!bOn || bReceiving)
    return;
  PortShadowMapBeginReceivers(pRaster, aMatrix, aParams, aLight, aCascade,
                              aRings);
  bReceiving = true;
}

void CShadowMap::EndReceivers() {
  if (!bReceiving)
    return;
  PortShadowMapEndReceivers();
  bReceiving = false;
}

bool CShadowMap::IsOn() { return bOn; }

bool CShadowMap::Covers(const CVector &point, CEntity *pEntity) {
  if (!bOn)
    return false;
  if (CGame::currArea != 0 && !IsPlayerCaster(pEntity))
    return false;
  CVector d = point - vecCentre;
  const float covered = MAP_HALF * MAP_COVERED;
  return CMaths::Abs(DotProduct(d, vecRight)) < covered &&
         CMaths::Abs(DotProduct(d, vecUp)) < covered;
}

void CShadowMap::Shutdown() {
  bOn = false;
  EndReceivers();
  DestroyMapCamera(pNearCamera);
  for (int32 k = 0; k < NUM_RINGS; k++) {
    DestroyMapCamera(aRingCascades[k].pCamera);
    aRingCascades[k].bValid = false;
  }
  DestroyMapCamera(pCamera);
  if (pRaster) {
    RwRasterDestroy(pRaster);
    pRaster = nullptr;
  }
}
