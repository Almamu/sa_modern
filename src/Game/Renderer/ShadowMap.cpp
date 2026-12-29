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
#include "../Core/ModelIndices.h"
#include "../Core/TimeCycle.h"
#include "../Core/World.h"
#include "../Maths/Maths.h"
#include "../ModelInfo/ModelInfo.h"
#include "../Objects/Object.h"
#include "../Peds/Ped.h"
#include "../Vehicles/Vehicle.h"
#include "PostEffects.h"
#include "RealTimeShadow.h"
#include "ShadowQuality.h"

#include <rpworld.h>
#include <rwcore.h>

// RWMBR's (bawines2.cpp), D3D9's (d3d9device.c), the null device's
// (render_null.cpp)
extern "C" RwBool PortShadowMapSupported(void);
extern "C" RwBool PortShadowMapRasterSetup(RwRaster *raster);
extern "C" void PortShadowMapBeginCasters(RwReal *matrix);
extern "C" void PortShadowMapEndCasters(void);
extern "C" void PortShadowMapBeginReceivers(RwRaster *map, const RwReal *matrix,
                                            const RwReal *params,
                                            const RwReal *light);
extern "C" void PortShadowMapEndReceivers(void);

namespace {

const int32 MAP_SIZE = 4096;          // texels a side
const float MAP_HALF = 50.0f;         // the box's half width, metres
const float MAP_AHEAD = 0.5f;         // how far ahead of the camera its centre
                                      // is, of the half width
const float MAP_DEPTH = 300.0f;       // the box's depth each side of its centre
const float MAP_COVERED = 0.85f;      // where the shadows start to fade (of the
                                      // half width; the receiver's 0.85)
const float DARKNESS = 0.75f;         // the darkness at full shadow strength
const float NORMAL_OFFSET = 0.04f;    // the receivers' normal offset, metres
const float DEPTH_BIAS = 0.12f;       // the receivers' depth bias, metres
const float MOON_MIN_SIN = 0.342f;    // the moon kept at 20 degrees or more
const float CASTER_HEIGHT = 40.0f;    // the tallest caster's reach, for the
                                      // scan towards the light
const float CASTER_REACH_MAX = 80.0f; // and the most that adds to the scan
const uint8 CASTER_ALPHA_REF = 100;   // the cut-outs' alpha test in the pass
const float LIT_LEVEL_NIGHT = 0.3f;   // the lit level at night
const float LIT_LEVEL_INDOORS = 0.5f; // and indoors

RwCamera *pCamera;
RwRaster *pRaster;
bool bOn;
bool bReceiving;
CVector vecCentre, vecRight, vecUp, vecAt; // the box and the light's axes
float aMatrix[16];
float aParams[4];
float aLight[4];

bool CreateCamera() {
  pCamera = RwCameraCreate();
  if (!pCamera)
    return false;
  RwCameraSetFrame(pCamera, RwFrameCreate());
  pRaster = RwRasterCreate(MAP_SIZE, MAP_SIZE, 0, rwRASTERTYPECAMERATEXTURE);
  if (!RwCameraGetFrame(pCamera) || !pRaster ||
      !PortShadowMapRasterSetup(pRaster)) {
    CShadowMap::Shutdown();
    return false;
  }
  RwCameraSetRaster(pCamera, pRaster);
  RwCameraSetProjection(pCamera, rwPARALLEL);
  RwCameraSetNearClipPlane(pCamera, 1.0f);
  RwCameraSetFarClipPlane(pCamera, 2.0f * MAP_DEPTH);
  RwV2d window = {MAP_HALF, MAP_HALF};
  RwCameraSetViewWindow(pCamera, &window);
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
    toLight = CVector(0.5f, 0.3f, 1.0f);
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

// the light's axes and the box's centre, ahead of the camera, snapped to the
// map's texels across the light (along it, the depth needs no snapping)
void PlaceBox(const CVector &toLight) {
  vecAt = CVector(-toLight.x, -toLight.y, -toLight.z);
  vecRight = CrossProduct(CVector(0.0f, 1.0f, 0.0f), vecAt);
  vecRight.Normalise();
  vecUp = CrossProduct(vecAt, vecRight);
  vecUp.Normalise();

  CVector front = TheCamera.Cams[TheCamera.ActiveCam].Front;
  front.z = 0.0f;
  float flat = front.Magnitude();
  CVector centre = TheCamera.GetPosition();
  if (flat > 0.0001f)
    centre += front * (MAP_HALF * MAP_AHEAD / flat);

  const float texel = 2.0f * MAP_HALF / MAP_SIZE;
  float r = CMaths::Floor(DotProduct(centre, vecRight) / texel + 0.5f) * texel;
  float u = CMaths::Floor(DotProduct(centre, vecUp) / texel + 0.5f) * texel;
  float a = DotProduct(centre, vecAt);
  vecCentre = vecRight * r + vecUp * u + vecAt * a;

  RwFrame *frame = RwCameraGetFrame(pCamera);
  RwMatrix *m = RwFrameGetMatrix(frame);
  m->right = *(RwV3d *)&vecRight;
  m->up = *(RwV3d *)&vecUp;
  m->at = *(RwV3d *)&vecAt;
  CVector pos = vecCentre - vecAt * MAP_DEPTH;
  m->pos = *(RwV3d *)&pos;
  RwMatrixUpdate(m);
  RwFrameUpdateObjects(frame);
}

// whether a sphere's shadow can fall in the box: across the light, inside it
bool InBox(const CVector &centre, float radius) {
  CVector d = centre - vecCentre;
  return CMaths::Abs(DotProduct(d, vecRight)) < MAP_HALF + radius &&
         CMaths::Abs(DotProduct(d, vecUp)) < MAP_HALF + radius &&
         CMaths::Abs(DotProduct(d, vecAt)) < MAP_DEPTH;
}

// the models CEntity::PreRender gives a pole's projected shadow
// (StoreShadowForPole: the street lights and traffic lights), which they keep
bool IsPoleShadowModel(int32 model) {
  return model == MI_TRAFFICLIGHTS || model == MI_TRAFFICLIGHTS_MIAMI ||
         model == MI_TRAFFICLIGHTS_TWOVERTICAL ||
         model == MI_TRAFFICLIGHTS_VEGAS || model == miLamppost1 ||
         model == miLamppost2 || model == miLamppost3 ||
         model == miDoublestreetlight1;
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

// what in a sector's lists casts: the dynamic things, and the buildings and
// objects PC's stencil shadows were for (a collision shadow mesh). Each is
// drawn once (the scan code), in the current area, inside the box
void RenderCasterList(CPtrNode *pNode, bool bShadowMeshOnly) {
  for (; pNode; pNode = pNode->GetNextPtr()) {
    CEntity *pEntity = (CEntity *)pNode->GetPtr();
    if (pEntity->GetScanCode() == CWorld::GetCurrentScanCode())
      continue;
    if (!pEntity->GetRwObject() || !pEntity->GetIsVisible() ||
        !pEntity->IsInCurrentArea() || pEntity->m_nFlags.bIsProcObject ||
        IsPoleShadowModel(pEntity->m_nModelIndex))
      continue;
    if (bShadowMeshOnly) {
      CColModel *pColModel = &pEntity->GetColModel();
      if (!pColModel || !pColModel->GetCollisionData() ||
          !pColModel->GetCollisionData()->m_hasShadowTris ||
          CModelInfo::GetModelInfo(pEntity->m_nModelIndex)->GetModelType() !=
              MI_TYPE_ATOMIC)
        continue;
    }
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

// the sectors under the box, and towards the light as far as a tall caster's
// shadow reaches
void RenderCasters(const CVector &toLight) {
  float reach = CASTER_REACH_MAX;
  float flat = CMaths::Sqrt(toLight.x * toLight.x + toLight.y * toLight.y);
  if (toLight.z > 0.0001f && CASTER_HEIGHT * flat / toLight.z < reach)
    reach = CASTER_HEIGHT * flat / toLight.z;
  const float side = MAP_HALF * 1.42f; // the box's corners, at any turn
  float towardsX = flat > 0.0001f ? toLight.x / flat * reach : 0.0f;
  float towardsY = flat > 0.0001f ? toLight.y / flat * reach : 0.0f;
  float minX = vecCentre.x - side + CMaths::Min(towardsX, 0.0f);
  float maxX = vecCentre.x + side + CMaths::Max(towardsX, 0.0f);
  float minY = vecCentre.y - side + CMaths::Min(towardsY, 0.0f);
  float maxY = vecCentre.y + side + CMaths::Max(towardsY, 0.0f);
  int32 left = MAX((int32)SECTOR_FROM_COORD(minX), 0);
  int32 top = MAX((int32)SECTOR_FROM_COORD(minY), 0);
  int32 right = MIN((int32)SECTOR_FROM_COORD(maxX), NUM_SECTORS_X - 1);
  int32 bottom = MIN((int32)SECTOR_FROM_COORD(maxY), NUM_SECTORS_Y - 1);

  CWorld::AdvanceCurrentScanCode();
  for (int32 y = top; y <= bottom; y++) {
    for (int32 x = left; x <= right; x++) {
      CRepeatSector &repeat = CWorld::GetRepeatSector(x, y);
      RenderCasterList(repeat.GetOverlapVehiclePtrList().GetHeadPtr(), false);
      RenderCasterList(repeat.GetOverlapPedPtrList().GetHeadPtr(), false);
      RenderCasterList(repeat.GetOverlapObjectPtrList().GetHeadPtr(), false);
      RenderCasterList(
          CWorld::GetSector(x, y).GetOverlapBuildingPtrList().GetHeadPtr(),
          true);
    }
  }
}

} // namespace

bool IsShadowMapSupported() { return PortShadowMapSupported() != FALSE; }

void CShadowMap::Update() {
  bOn = false;
  if (GetShadowQuality() != SHADOW_QUALITY_HIGH || !IsShadowMapSupported())
    return;
  CVector toLight;
  float litLevel;
  float darkness = FindLight(toLight, litLevel);
  if (darkness <= 0.001f)
    return;
  if (!pCamera && !CreateCamera())
    return;
  PlaceBox(toLight);

  RwRGBA white = {255, 255, 255, 255};
  RwCameraClear(pCamera, &white, rwCAMERACLEARIMAGE | rwCAMERACLEARZ);
  if (!RwCameraBeginUpdate(pCamera))
    return;

  void *fog, *cull, *alphaFunction, *alphaRef;
  RwRenderStateGet(rwRENDERSTATEFOGENABLE, &fog);
  RwRenderStateGet(rwRENDERSTATECULLMODE, &cull);
  RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &alphaFunction);
  RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &alphaRef);
  RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
  RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLNONE);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION,
                   (void *)rwALPHATESTFUNCTIONGREATEREQUAL);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF,
                   (void *)(uintptr_t)CASTER_ALPHA_REF);

  PortShadowMapBeginCasters(aMatrix);
  RenderCasters(toLight);
  PortShadowMapEndCasters();

  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, alphaRef);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, alphaFunction);
  RwRenderStateSet(rwRENDERSTATECULLMODE, cull);
  RwRenderStateSet(rwRENDERSTATEFOGENABLE, fog);
  RwCameraEndUpdate(pCamera);

  aParams[0] = darkness;
  aParams[1] = NORMAL_OFFSET;
  aParams[2] = (float)MAP_SIZE;
  aParams[3] = DEPTH_BIAS / (2.0f * MAP_DEPTH);
  aLight[0] = toLight.x;
  aLight[1] = toLight.y;
  aLight[2] = toLight.z;
  aLight[3] = litLevel;
  bOn = true;
}

void CShadowMap::BeginReceivers() {
  if (!bOn || bReceiving)
    return;
  PortShadowMapBeginReceivers(pRaster, aMatrix, aParams, aLight);
  bReceiving = true;
}

void CShadowMap::EndReceivers() {
  if (!bReceiving)
    return;
  PortShadowMapEndReceivers();
  bReceiving = false;
}

bool CShadowMap::IsOn() { return bOn; }

bool CShadowMap::Covers(const CVector &point) {
  if (!bOn)
    return false;
  CVector d = point - vecCentre;
  const float covered = MAP_HALF * MAP_COVERED;
  return CMaths::Abs(DotProduct(d, vecRight)) < covered &&
         CMaths::Abs(DotProduct(d, vecUp)) < covered;
}

void CShadowMap::Shutdown() {
  bOn = false;
  EndReceivers();
  if (pCamera) {
    RwFrame *frame = RwCameraGetFrame(pCamera);
    RwCameraSetRaster(pCamera, nullptr);
    if (frame) {
      RwCameraSetFrame(pCamera, nullptr);
      RwFrameDestroy(frame);
    }
    RwCameraDestroy(pCamera);
    pCamera = nullptr;
  }
  if (pRaster) {
    RwRasterDestroy(pRaster);
    pRaster = nullptr;
  }
}
