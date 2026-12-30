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
                                          RwInt32 viewportSize);
extern "C" void PortShadowMapEndCasters(void);
extern "C" void PortShadowMapBeginReceivers(RwRaster *map, const RwReal *matrix,
                                            const RwReal *params,
                                            const RwReal *light,
                                            const RwReal *cascade);
extern "C" void PortShadowMapEndReceivers(void);
// RWMBR's (bawines2.cpp, perf1 #6005): the copies of a model as instances
extern "C" RwBool PortInstancingSupported(void);
extern "C" void PortInstancesSet(const RwReal *matrices, RwUInt32 count);
extern "C" void PortInstancesClear(void);

namespace {

const int32 MAP_SIZE = 4096;       // texels a side
const float MAP_HALF = 64.0f;      // the box's half width, metres (a tall
                                   // tree's crown, 60 m up, casts 50 m away)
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
const float NEAR_HALF = 16.0f; // the near box's half width, metres
const float NEAR_AHEAD = 0.5f; // how far ahead of the camera its centre is,
                               // of its half width (CJ is in it)
const float NEAR_NORMAL_OFFSET = 0.02f; // Very High's normal offset, metres
const float NEAR_DEPTH_BIAS = 0.03f;    // the near cascade's depth bias
const float FAR_DEPTH_BIAS = 0.08f;     // and the far one's at Very High

RwCamera *pCamera;
RwCamera *pNearCamera; // Very High's
RwRaster *pRaster;     // its two maps side by side at Very High
bool bCascades;        // whether the raster holds two (Very High's)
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

RwCamera *CreateMapCamera(float half) {
  RwCamera *camera = RwCameraCreate();
  if (!camera)
    return nullptr;
  RwCameraSetFrame(camera, RwFrameCreate());
  RwCameraSetRaster(camera, pRaster);
  RwCameraSetProjection(camera, rwPARALLEL);
  RwCameraSetNearClipPlane(camera, 1.0f);
  RwCameraSetFarClipPlane(camera, 2.0f * MAP_DEPTH);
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

// the map's raster and cameras: one square map, or at Very High two side by
// side (the far one left, the near one right)
bool CreateCamera(bool cascades) {
  bCascades = cascades;
  pRaster = RwRasterCreate(cascades ? 2 * MAP_SIZE : MAP_SIZE, MAP_SIZE, 0,
                           rwRASTERTYPECAMERATEXTURE);
  if (!pRaster || !PortShadowMapRasterSetup(pRaster)) {
    CShadowMap::Shutdown();
    return false;
  }
  pCamera = CreateMapCamera(MAP_HALF);
  if (cascades)
    pNearCamera = CreateMapCamera(NEAR_HALF);
  if (!pCamera || !RwCameraGetFrame(pCamera) ||
      (cascades && (!pNearCamera || !RwCameraGetFrame(pNearCamera)))) {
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
// across the light (along it, the depth needs no snapping), and its camera
// placed there. The near box's centre is as deep along the light as the far
// one's (depthAlong), so the two maps' depths are the same
CVector PlaceMapCamera(RwCamera *camera, float half, float ahead,
                       const float *depthAlong) {
  CVector front = TheCamera.Cams[TheCamera.ActiveCam].Front;
  front.z = 0.0f;
  float flat = front.Magnitude();
  CVector centre = TheCamera.GetPosition();
  if (flat > 0.0001f)
    centre += front * (half * ahead / flat);

  const float texel = 2.0f * half / MAP_SIZE;
  float r = CMaths::Floor(DotProduct(centre, vecRight) / texel + 0.5f) * texel;
  float u = CMaths::Floor(DotProduct(centre, vecUp) / texel + 0.5f) * texel;
  float a = depthAlong ? *depthAlong : DotProduct(centre, vecAt);
  CVector snapped = vecRight * r + vecUp * u + vecAt * a;

  RwFrame *frame = RwCameraGetFrame(camera);
  RwMatrix *m = RwFrameGetMatrix(frame);
  m->right = *(RwV3d *)&vecRight;
  m->up = *(RwV3d *)&vecUp;
  m->at = *(RwV3d *)&vecAt;
  CVector pos = snapped - vecAt * MAP_DEPTH;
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

  vecCentre = PlaceMapCamera(pCamera, MAP_HALF, MAP_AHEAD, nullptr);
  if (pNearCamera) {
    const float along = DotProduct(vecCentre, vecAt);
    vecNearCentre = PlaceMapCamera(pNearCamera, NEAR_HALF, NEAR_AHEAD, &along);
  }
}

// whether a sphere's shadow can fall in the box being drawn: across the
// light, inside it
bool InBox(const CVector &centre, float radius) {
  CVector d = centre - vecBoxCentre;
  return CMaths::Abs(DotProduct(d, vecRight)) < fBoxHalf + radius &&
         CMaths::Abs(DotProduct(d, vecUp)) < fBoxHalf + radius &&
         CMaths::Abs(DotProduct(d, vecAt)) < MAP_DEPTH;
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
        !pEntity->IsInCurrentArea() || pEntity->GetNumLodChildren() > 0)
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

// a box's caster pass: its camera on the raster (its square of it, at Very
// High), the casters drawn with its matrix kept
bool RenderMap(RwCamera *camera, const CVector &centre, float half,
               int32 viewportX, float *matrix, const CVector &toLight) {
  if (!RwCameraBeginUpdate(camera))
    return false;
  vecBoxCentre = centre;
  fBoxHalf = half;
  PortShadowMapBeginCasters(matrix, viewportX, bCascades ? MAP_SIZE : 0);
  if (CGame::currArea != 0)
    RenderInteriorCasters();
  else
    RenderCasters(toLight);
  PortShadowMapEndCasters();
  RwCameraEndUpdate(camera);
  return true;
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

  // the whole raster (both maps at Very High)
  RwRGBA white = {255, 255, 255, 255};
  RwCameraClear(pCamera, &white, rwCAMERACLEARIMAGE | rwCAMERACLEARZ);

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

  bool drawn = RenderMap(pCamera, vecCentre, MAP_HALF, 0, aMatrix, toLight);
  if (drawn && cascades)
    drawn = RenderMap(pNearCamera, vecNearCentre, NEAR_HALF, MAP_SIZE,
                      aNearMatrix, toLight);

  RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, address);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, alphaRef);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, alphaFunction);
  RwRenderStateSet(rwRENDERSTATECULLMODE, cull);
  RwRenderStateSet(rwRENDERSTATEFOGENABLE, fog);
  if (!drawn)
    return;

  aParams[0] = darkness;
  aParams[1] = cascades ? NEAR_NORMAL_OFFSET : NORMAL_OFFSET;
  aParams[2] = (float)MAP_SIZE;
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
  bOn = true;
}

void CShadowMap::BeginReceivers() {
  if (!bOn || bReceiving)
    return;
  PortShadowMapBeginReceivers(pRaster, aMatrix, aParams, aLight, aCascade);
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
  DestroyMapCamera(pCamera);
  if (pRaster) {
    RwRasterDestroy(pRaster);
    pRaster = nullptr;
  }
}
