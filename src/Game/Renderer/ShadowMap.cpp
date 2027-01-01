// Not PC's (#6025): Shadow Quality High's shadow map (ShadowMap.h). The map
// is drawn by RWMBR's renderers (port/linux/renderer: the caster and receiver
// shaders, SHADERFLAG_SHADOWCASTER and SHADERFLAG_SHADOWMAP, RQShader.h)
// through the PortShadowMap calls (bawines2.cpp); D3D9's driver answers
// PortShadowMapSupported with FALSE, and High draws Medium's shadows there.
// Real names unknown: new
#include "ShadowMap.h"
#include "../Control/tag.h"
#include "../Core/Camera.h"
#include "../Core/Entity.h"
#include "../Core/Game.h"
#include "../Core/Renderer.h"
#include "../Core/TimeCycle.h"
#include "../Core/World.h"
#include "../Core/player.h"
#include "../Maths/Maths.h"
#include "../ModelInfo/AtomicModelInfo.h"
#include "../ModelInfo/ModelInfo.h"
#include "../ModelInfo/TimeModelInfo.h"
#include "../Objects/Object.h"
#include "../Peds/Ped.h"
#include "../Peds/PlayerPed.h"
#include "../RwStuff/RenderState.h"
#include "../RwStuff/setup.h"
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

// smap7 (#6025, the user's test of the far rings and of a cascaded
// prototype): the map is cascaded. Four cascades fitted to slices of the view,
// each slice's bounding sphere (so a cascade keeps its size as the camera
// turns), snapped to its texels: cascade 0 is "the box", whose coordinates
// (ShadowMatrix) the receivers start from, cascades 1-3 come from the box's
// through their own matrices. In one atlas (LevelLayout):
// - Very High: every cascade 4096x4096, the splits a log/linear mix out to
//   where the fog ends, all drawn every frame, and the near cascade, a 32 m
//   box ahead of the camera (0.78 cm a texel). About 770 MB.
// - High (the user: cheaper, softer far out, as GTA IV and V): no near
//   cascade, the box and cascade 1 4096x4096 and cascades 2 and 3
//   2048x2048, the slices
//   ending at HIGH_SLICE_FAR and the last one from there to the fog,
//   the far ones read with a wider kernel (blurred rather than stepped) and
//   drawn in turns (cascade 1 and 2 every second frame, 3 every fourth).
//   About 320 MB.
const int32 MAP_SIZE = 4096;       // the box's texels a side
const float MAP_DEPTH = 1000.0f;   // the box's depth each side of its centre
                                   // (RQES2ShaderBuilder.cpp's
                                   // SHADOW_DEPTH_RANGE is twice it): far
                                   // enough towards the light for the tallest
                                   // casters' tops at the scan's reach (the LS
                                   // tower, 330 m up, under an evening sun);
                                   // 300 m cut them off (#6025's review)
const float MAP_COVERED = 0.85f;   // where a cascade's shadows hand over to the
                                   // next one (of its half width; the
                                   // receiver's 0.85)
const float DARKNESS = 0.75f;      // the darkness at full shadow strength
const float MOON_MIN_SIN = 0.342f; // the moon kept at 20 degrees or more
const float MOON_FADE_FROM = 0.38f; // the moon's shadows fade in as the sun
const float MOON_FADE_TO = 0.5f;    // sinks this far (FindLight)
// the scan's heights: the tallest casters' tops (Mount Chiliad's, 530 m up;
// downtown Los Santos' towers reach 330 m) and the lowest receivers (the sea
// bed's shallows and the canals), the box's column across the light between
// them, as far as these reaches
const float CASTER_TOP_Z = 550.0f;
const float RECEIVER_BOTTOM_Z = -10.0f;
const float CASTER_REACH_MAX = 700.0f;    // towards the light, metres
const float RECEIVER_REACH_MAX = 200.0f;  // away from it
const float FLAT_SHEET_THICKNESS = 0.02f; // a flat overlay's, metres (#6235)
const uint8 CASTER_ALPHA_REF = 128;   // the cut-outs' alpha test in the pass:
                                      // half (a DXT1 cut-out's edge; texels
                                      // fainter than half, glass and the soft
                                      // fringes, cast nothing)
const float LIT_LEVEL_NIGHT = 0.3f;   // the lit level at night
const float LIT_LEVEL_INDOORS = 0.5f; // and indoors
// the near cascade (#6025's review: a palm leaf's slim parts were lost from
// its shadow near CJ), over a box ahead of the camera (CJ is in it), with
// smaller biases. The receivers soften its edges and the box's with the
// casters' height (RQES2ShaderBuilder.cpp's BuildShadowSoftPixel)
const float NEAR_HALF = 16.0f;     // the near box's half width, metres
const float NEAR_AHEAD = 0.5f;     // how far ahead of the camera its centre is,
                                   // of its half width
const float NORMAL_OFFSET = 0.02f; // the receivers' normal offset, metres
const float NEAR_DEPTH_BIAS = 0.03f; // the near cascade's depth bias
const float FAR_DEPTH_BIAS = 0.08f;  // and the box's
// High's slices' ends, metres (each at most its share of the fog's reach):
// the box as far as the old High's single map (3 cm a texel to 64 m), then
// two softer cascades to about 350 m, then the softest to the fog
const float HIGH_SLICE_FAR[CShadowMap::NUM_FAR_CASCADES] = {64.0f, 160.0f,
                                                            352.0f};
const float CSM_LAMBDA = 0.75f;  // the splits' log/linear mix
const float CSM_NEAR_Z = 1.0f;   // the view's near end for the splits, metres
const float FAR_DEPTH = 2000.0f; // a far cascade's depth each side of its
                                 // centre along the light (a 1.8 km sphere's
                                 // edge under a low sun is further than
                                 // MAP_DEPTH)
// a far cascade's depth bias, in its texels, and slope bias, in its texels per
// texel of a tap's distance from the point: a LOD's ground and the detailed
// ground near it are a little apart
const float FAR_TEXEL_DEPTH_BIAS = 3.0f;
const float FAR_TEXEL_SLOPE_BIAS = 1.5f;
const float REACH_STEP = 64.0f; // the reach rounded up to it
// each level's atlas: the box's square at the bottom left (the receivers'
// SHADOW_MAP_SIZE), the far cascades' and the near cascade's next to and
// above it (their places go to the receivers in ShadowTile0-2 and
// ShadowNearTile), and the far cascades' least kernel spacing, in their
// texels (in the receivers' ShadowTile0-2.w; Very High's three-quarters of a
// texel, High's wider, its last cascade the softest)
// Very High: three squares over two (the sixth unused)
const CShadowMap::LevelLayout VERY_HIGH_LAYOUT = {
    3 * MAP_SIZE,
    2 * MAP_SIZE,
    {MAP_SIZE, MAP_SIZE, MAP_SIZE},
    {MAP_SIZE, 2 * MAP_SIZE, 0},
    {0, 0, MAP_SIZE},
    {0.75f, 0.75f, 0.75f},
    true};
// High: the box, cascade 1 (4096x4096 too: at 2048 its 15 cm texels with
// a 1.5-texel kernel washed the poles', fences' and small houses' shadows
// out past the box, and they appeared as the camera came close, the user's
// test), then a column of cascades 2 and 3
const CShadowMap::LevelLayout HIGH_LAYOUT = {
    2 * MAP_SIZE + MAP_SIZE / 2,
    MAP_SIZE,
    {MAP_SIZE, MAP_SIZE / 2, MAP_SIZE / 2},
    {MAP_SIZE, 2 * MAP_SIZE, 2 * MAP_SIZE},
    {0, 0, MAP_SIZE / 2},
    {0.75f, 1.0f, 2.0f},
    false};
const int32 NEAR_X = MAP_SIZE;
const int32 NEAR_Y = MAP_SIZE;

int32 CShadowMap::ms_nCastersDrawn;
int32 CShadowMap::ms_nCastersLastFrame;
RwCamera *CShadowMap::ms_pCamera;
RwCamera *CShadowMap::ms_pNearCamera;
RwRaster *CShadowMap::ms_pRaster;
bool CShadowMap::ms_bVeryHigh;
const CShadowMap::LevelLayout *CShadowMap::ms_pLayout = &HIGH_LAYOUT;
uint32 CShadowMap::ms_nFrame;
bool CShadowMap::ms_bOn;
bool CShadowMap::ms_bReceiving;
CVector CShadowMap::ms_vecCentre;
CVector CShadowMap::ms_vecRight;
CVector CShadowMap::ms_vecUp;
CVector CShadowMap::ms_vecAt;
CVector CShadowMap::ms_vecNearCentre;
CVector CShadowMap::ms_vecBoxCentre;
float CShadowMap::ms_fBoxHalf;
float CShadowMap::ms_fMainHalf;
float CShadowMap::ms_aMatrix[16];
float CShadowMap::ms_aNearMatrix[16];
float CShadowMap::ms_aParams[4];
float CShadowMap::ms_aLight[4];
float CShadowMap::ms_aCascade[4];
float CShadowMap::ms_fBoxDepth;
bool CShadowMap::ms_bFarthest;
CEntity *CShadowMap::ms_apCoveredLods[MAX_COVERED_LODS];
int32 CShadowMap::ms_nCoveredLods;
CShadowMap::FarCascade CShadowMap::ms_aFarCascades[NUM_FAR_CASCADES];
float CShadowMap::ms_aRings[RINGS_SIZE];
float CShadowMap::ms_aSliceFar[NUM_FAR_CASCADES + 1];
CVector CShadowMap::ms_aSliceCentre[NUM_FAR_CASCADES + 1];
float CShadowMap::ms_aSliceRadius[NUM_FAR_CASCADES + 1];
CShadowMap::StaticCaster CShadowMap::ms_aStaticCasters[MAX_STATIC_CASTERS];
int32 CShadowMap::ms_nStaticCasters;
float CShadowMap::ms_aInstanceMatrices[MAX_INSTANCES][16];
// the render lists' entities this frame (CRenderer::ConstructRenderList runs
// before Update), sorted, for IsDrawnNow
CEntity *CShadowMap::ms_apDrawn[MAX_VISIBLE_ENTITY_PTRS + MAX_VISIBLE_LOD_PTRS +
                                MAX_VISIBLE_SUPERLOD_PTRS];
int32 CShadowMap::ms_nDrawn;
int16 CShadowMap::ms_anPairedTimeModels[MAX_PAIRED_TIME_MODELS];
int32 CShadowMap::ms_nPairedTimeModels = -1;

RwCamera *CShadowMap::CreateMapCamera(float half, float depth) {
  RwCamera *camera = RwCameraCreate();
  if (!camera)
    return nullptr;
  RwCameraSetFrame(camera, RwFrameCreate());
  RwCameraSetRaster(camera, ms_pRaster);
  RwCameraSetProjection(camera, rwPARALLEL);
  RwCameraSetNearClipPlane(camera, 1.0f);
  RwCameraSetFarClipPlane(camera, 2.0f * depth);
  RwV2d window = {half, half};
  RwCameraSetViewWindow(camera, &window);
  return camera;
}

void CShadowMap::DestroyMapCamera(RwCamera *&camera) {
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

// the atlas and its cameras, for a level (LevelLayout)
bool CShadowMap::CreateCamera(bool veryHigh) {
  ms_bVeryHigh = veryHigh;
  ms_pLayout = veryHigh ? &VERY_HIGH_LAYOUT : &HIGH_LAYOUT;
  ms_pRaster = RwRasterCreate(ms_pLayout->atlasWidth, ms_pLayout->atlasHeight,
                              0, rwRASTERTYPECAMERATEXTURE);
  if (!ms_pRaster || !PortShadowMapRasterSetup(ms_pRaster)) {
    Shutdown();
    return false;
  }
  ms_pCamera = CreateMapCamera(NEAR_HALF, MAP_DEPTH);
  if (ms_pLayout->near)
    ms_pNearCamera = CreateMapCamera(NEAR_HALF, MAP_DEPTH);
  bool made = ms_pCamera && RwCameraGetFrame(ms_pCamera) &&
              (!ms_pLayout->near ||
               (ms_pNearCamera && RwCameraGetFrame(ms_pNearCamera)));
  for (int32 k = 0; k < NUM_FAR_CASCADES; k++) {
    FarCascade &cascade = ms_aFarCascades[k];
    cascade.pCamera = CreateMapCamera(NEAR_HALF, FAR_DEPTH);
    cascade.bValid = false;
    made = made && cascade.pCamera && RwCameraGetFrame(cascade.pCamera);
  }
  if (!made) {
    Shutdown();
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
float CShadowMap::SmoothStep(float from, float to, float x) {
  float t = (x - from) / (to - from);
  t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
  return t * t * (3.0f - 2.0f * t);
}

float CShadowMap::FindLight(CVector &toLight, float &litLevel) {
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
    // from 0.02 to 0.12 of the sine of the sun's height
    fade = SmoothStep(0.02f, 0.12f, toSun.z);
  } else {
    toLight = CVector(-toSun.x, -toSun.y, -toSun.z);
    // the moon's shadows only once it's night: the sun vector sets at about
    // 18:45 while the time cycle's sky is a sunset until about 20:00, and the
    // moon's low light, from the other side, drew long shadows the wrong way
    // and the hills' own facets in dark triangles (the user's test by the LS
    // freeway at 19:22 and 19:41). In from 20:00 (the sun 0.38 below) to
    // 20:30, out again before 02:30
    fade = SmoothStep(MOON_FADE_FROM, MOON_FADE_TO, toLight.z);
    if (toLight.z < MOON_MIN_SIN) {
      float flat = CMaths::Sqrt(toLight.x * toLight.x + toLight.y * toLight.y);
      float scale = CMaths::Sqrt(1.0f - MOON_MIN_SIN * MOON_MIN_SIN) /
                    (flat > 0.0001f ? flat : 1.0f);
      toLight = CVector(toLight.x * scale, toLight.y * scale, MOON_MIN_SIN);
    }
  }
  return darkness * fade;
}

// a box's centre, so far ahead of the camera, snapped to its map's texels
// (size a side) across the light (along it, the depth needs no snapping), and
// its camera placed there, depth back along the light. The near box's centre
// is as deep along the light as the far one's (depthAlong), so the two maps'
// depths are the same
CVector CShadowMap::PlaceMapCamera(RwCamera *camera, float half, float ahead,
                                   int32 size, float depth,
                                   const float *depthAlong) {
  CVector front = TheCamera.Cams[TheCamera.ActiveCam].Front;
  front.z = 0.0f;
  float flat = front.Magnitude();
  CVector centre = TheCamera.GetPosition();
  if (flat > 0.0001f)
    centre += front * (half * ahead / flat);

  const float texel = 2.0f * half / size;
  float r =
      CMaths::Floor(DotProduct(centre, ms_vecRight) / texel + 0.5f) * texel;
  float u = CMaths::Floor(DotProduct(centre, ms_vecUp) / texel + 0.5f) * texel;
  float a = depthAlong ? *depthAlong : DotProduct(centre, ms_vecAt);
  CVector snapped = ms_vecRight * r + ms_vecUp * u + ms_vecAt * a;

  RwFrame *frame = RwCameraGetFrame(camera);
  RwMatrix *m = RwFrameGetMatrix(frame);
  m->right = ms_vecRight;
  m->up = ms_vecUp;
  m->at = ms_vecAt;
  CVector pos = snapped - ms_vecAt * depth;
  m->pos = pos;
  RwMatrixUpdate(m);
  RwFrameUpdateObjects(frame);
  return snapped;
}

// a camera on a cascade's sphere: its centre snapped to the cascade's texels
// across the light (so its edges don't crawl as the camera moves), depth back
// along it. Along the light the centre is moved to the camera's height (kept
// between the lowest receivers and the tallest casters): only its place
// across the light decides what the cascade covers, and the casters' scan
// (RenderCasters) and its depth window are worked out from there. The user's
// test, flying a jetpack over Ganton looking down: a far cascade's sphere
// centre on the view's axis lay hundreds of metres below ground, the scan's
// strip of sectors and the depth window missed the casters by the ground, and
// the far shadows came and went with the camera's pitch
CVector CShadowMap::PlaceSphereCamera(RwCamera *camera, const CVector &centre,
                                      float half, int32 size, float depth) {
  const float texel = 2.0f * half / size;
  float r =
      CMaths::Floor(DotProduct(centre, ms_vecRight) / texel + 0.5f) * texel;
  float u = CMaths::Floor(DotProduct(centre, ms_vecUp) / texel + 0.5f) * texel;
  const float height = CMaths::Min(
      CMaths::Max(TheCamera.GetPosition().z, RECEIVER_BOTTOM_Z), CASTER_TOP_Z);
  // ms_vecAt.z is -toLight.z, at most -0.02 (FindLight's fade)
  float a = DotProduct(centre, ms_vecAt) + (height - centre.z) / ms_vecAt.z;
  CVector snapped = ms_vecRight * r + ms_vecUp * u + ms_vecAt * a;
  RwV2d window = {half, half};
  RwCameraSetViewWindow(camera, &window);
  RwFrame *frame = RwCameraGetFrame(camera);
  RwMatrix *m = RwFrameGetMatrix(frame);
  m->right = ms_vecRight;
  m->up = ms_vecUp;
  m->at = ms_vecAt;
  CVector pos = snapped - ms_vecAt * depth;
  m->pos = pos;
  RwMatrixUpdate(m);
  RwFrameUpdateObjects(frame);
  return snapped;
}

// how far the cascades reach (the user: "shadows should reach as far as the
// fog does so they don't pop in"): the time cycle's far clip, where its fog
// is whole (PS2 Visuals' time cycle's too), rounded up to REACH_STEP so the
// cascades keep their size as the fog drifts; the fog hides their end
float CShadowMap::FogReach() {
  const float farClip = CMaths::Max(200.0f, CTimeCycle::GetFarClip());
  return -CMaths::Floor(-farClip / REACH_STEP) * REACH_STEP;
}

// the four slices of the view (0 the box's) and their bounding spheres: Very
// High's splits a log/linear mix (CSM_LAMBDA) out to FogReach, High's at
// HIGH_SLICE_FAR and then the fog's reach, each
// sphere's centre on the view's axis and its radius rounded up (to a 32nd of
// itself in whole metres) so it doesn't creep. The view's window gives its
// width and height
void CShadowMap::FitSlices() {
  const float reach = FogReach();
  const RwV2d *window = RwCameraGetViewWindow(Scene.camera);
  const float k2 = window->x * window->x + window->y * window->y;
  CVector front = TheCamera.Cams[TheCamera.ActiveCam].Front;
  front.Normalise();
  float from = 0.0f;
  for (int32 i = 0; i <= NUM_FAR_CASCADES; i++) {
    const float f = (i + 1) / (float)(NUM_FAR_CASCADES + 1);
    float to = reach;
    if (ms_bVeryHigh) {
      const float logSplit = CSM_NEAR_Z * CMaths::Pow(reach / CSM_NEAR_Z, f);
      const float linSplit = CSM_NEAR_Z + (reach - CSM_NEAR_Z) * f;
      to = CSM_LAMBDA * logSplit + (1.0f - CSM_LAMBDA) * linSplit;
    } else if (i < NUM_FAR_CASCADES)
      to = CMaths::Min(HIGH_SLICE_FAR[i], reach * f);
    float c = CMaths::Min(to, 0.5f * (from + to) * (1.0f + k2));
    float radius = CMaths::Sqrt((to - c) * (to - c) + to * to * k2);
    radius = CMaths::Max(
        radius, CMaths::Sqrt((c - from) * (c - from) + from * from * k2));
    const float step = CMaths::Max(1.0f, CMaths::Floor(radius / 32.0f));
    radius = -CMaths::Floor(-radius / step) * step;
    ms_aSliceFar[i] = to;
    ms_aSliceRadius[i] = radius;
    ms_aSliceCentre[i] = TheCamera.GetPosition() + front * c;
    from = to;
  }
}

// the light's axes, the box's (cascade 0's) sphere and the near box
void CShadowMap::PlaceBox(const CVector &toLight) {
  ms_vecAt = CVector(-toLight.x, -toLight.y, -toLight.z);
  ms_vecRight = CrossProduct(CVector(0.0f, 1.0f, 0.0f), ms_vecAt);
  ms_vecRight.Normalise();
  ms_vecUp = CrossProduct(ms_vecAt, ms_vecRight);
  ms_vecUp.Normalise();

  FitSlices();
  ms_fMainHalf = ms_aSliceRadius[0];
  ms_vecCentre = PlaceSphereCamera(ms_pCamera, ms_aSliceCentre[0], ms_fMainHalf,
                                   MAP_SIZE, MAP_DEPTH);
  if (ms_pNearCamera) {
    const float along = DotProduct(ms_vecCentre, ms_vecAt);
    ms_vecNearCentre = PlaceMapCamera(ms_pNearCamera, NEAR_HALF, NEAR_AHEAD,
                                      MAP_SIZE, MAP_DEPTH, &along);
  }
}

// whether a sphere's shadow can fall in the box being drawn: across the
// light, inside it
bool CShadowMap::InBox(const CVector &centre, float radius) {
  CVector d = centre - ms_vecBoxCentre;
  return CMaths::Abs(DotProduct(d, ms_vecRight)) < ms_fBoxHalf + radius &&
         CMaths::Abs(DotProduct(d, ms_vecUp)) < ms_fBoxHalf + radius &&
         CMaths::Abs(DotProduct(d, ms_vecAt)) < ms_fBoxDepth;
}

RpAtomic *CShadowMap::RenderCasterAtomicCB(RpAtomic *atomic, void *) {
  if (RpAtomicGetFlags(atomic) & rpATOMICRENDER)
    AtomicDefaultRenderCallBack(atomic);
  return atomic;
}

// an entity's atomics as they're drawn now, past the visibility plugins'
// callbacks (which would sort the translucent ones into the scene's lists)
void CShadowMap::RenderCasterObject(CEntity *pEntity) {
  RwObject *object = pEntity->GetRwObject();
  if (!object)
    return;
  CountCasters(1); // #6075
  if (RwObjectGetType(object) == rpATOMIC)
    RenderCasterAtomicCB(reinterpret_cast<RpAtomic *>(object), nullptr);
  else if (RwObjectGetType(object) == rpCLUMP)
    RpClumpForAllAtomics(reinterpret_cast<RpClump *>(object),
                         RenderCasterAtomicCB, nullptr);
}

void CShadowMap::RenderCasterPed(CPed *pPed) {
  if (!pPed || !pPed->GetRwObject() || !pPed->GetIsVisible())
    return;
  if (pPed->GetScanCode() == CWorld::GetCurrentScanCode())
    return;
  pPed->SetScanCode(CWorld::GetCurrentScanCode());
  RenderCasterObject(pPed);
  CShadowCamera::RenderPedWeaponAndJetPackForShadow(pPed);
}

int CShadowMap::CompareStaticCasters(const void *a, const void *b) {
  const uintptr_t ga =
      (uintptr_t)static_cast<const StaticCaster *>(a)->pGeometry;
  const uintptr_t gb =
      (uintptr_t)static_cast<const StaticCaster *>(b)->pGeometry;
  return ga < gb ? -1 : (ga > gb ? 1 : 0);
}

int CShadowMap::CompareEntityPointers(const void *a, const void *b) {
  const uintptr_t pa = (uintptr_t)*(CEntity *const *)a;
  const uintptr_t pb = (uintptr_t)*(CEntity *const *)b;
  return pa < pb ? -1 : (pa > pb ? 1 : 0);
}

void CShadowMap::RenderStaticCasters() {
  // the LODs with a loaded child left out (ms_apCoveredLods' comment)
  if (ms_nCoveredLods > 0) {
    qsort(ms_apCoveredLods, ms_nCoveredLods, sizeof(CEntity *),
          CompareEntityPointers);
    int32 kept = 0;
    for (int32 c = 0; c < ms_nStaticCasters; c++) {
      CEntity *pLod = ms_aStaticCasters[c].pLodEntity;
      if (pLod && bsearch(&pLod, ms_apCoveredLods, ms_nCoveredLods,
                          sizeof(CEntity *), CompareEntityPointers))
        continue;
      ms_aStaticCasters[kept++] = ms_aStaticCasters[c];
    }
    ms_nStaticCasters = kept;
  }
  CountCasters(ms_nStaticCasters); // #6075
  qsort(ms_aStaticCasters, ms_nStaticCasters, sizeof(StaticCaster),
        CompareStaticCasters);
  const bool instancing = PortInstancingSupported() != FALSE;
  for (int32 first = 0; first < ms_nStaticCasters;) {
    int32 end = first + 1;
    while (end < ms_nStaticCasters && end - first < MAX_INSTANCES &&
           ms_aStaticCasters[end].pGeometry ==
               ms_aStaticCasters[first].pGeometry)
      end++;
    if (instancing && end - first >= 2) {
      // the object matrix as RWMBR's atomic node loads it (Renderer.cpp's
      // GroupInstances)
      for (int32 c = first; c < end; c++) {
        float *pMatrix = ms_aInstanceMatrices[c - first];
        memcpy(pMatrix,
               RwFrameGetLTM(RpAtomicGetFrame(ms_aStaticCasters[c].pAtomic)),
               15 * sizeof(float));
        pMatrix[3] = pMatrix[7] = pMatrix[11] = 0.0f;
        pMatrix[15] = 1.0f;
      }
      PortInstancesSet(ms_aInstanceMatrices[0], end - first);
      AtomicDefaultRenderCallBack(ms_aStaticCasters[first].pAtomic);
      PortInstancesClear();
    } else {
      for (int32 c = first; c < end; c++)
        AtomicDefaultRenderCallBack(ms_aStaticCasters[c].pAtomic);
    }
    first = end;
  }
  ms_nStaticCasters = 0;
}

void CShadowMap::GatherDrawn() {
  ms_nDrawn = 0;
  for (int32 i = 0; i < CRenderer::GetNoOfVisibleEntities(); i++)
    ms_apDrawn[ms_nDrawn++] = CRenderer::GetVisibleEntity(i);
  for (int32 i = 0; i < CRenderer::GetNoOfVisibleLods(); i++)
    ms_apDrawn[ms_nDrawn++] = CRenderer::GetVisibleLod(i);
  for (int32 i = 0; i < CRenderer::GetNoOfVisibleSuperLods(); i++)
    ms_apDrawn[ms_nDrawn++] = CRenderer::GetVisibleSuperLod(i);
  qsort(ms_apDrawn, ms_nDrawn, sizeof(CEntity *), CompareEntityPointers);
}

bool CShadowMap::IsDrawnNow(CEntity *pEntity) {
  return bsearch(&pEntity, ms_apDrawn, ms_nDrawn, sizeof(CEntity *),
                 CompareEntityPointers) != nullptr;
}

// the second halves of the day and night swaps: CFileLoader::LoadTimeObject
// gives the first of a pair loaded (its name's "_dy" or "_nt" swapped,
// CTimeInfo::FindOtherTimeModel) the second's index, and leaves the second's
// at -1. Found once, when the map is first drawn (every model is loaded then)
void CShadowMap::FindPairedTimeModels() {
  ms_nPairedTimeModels = 0;
  for (int32 i = 0; i < NUM_MODEL_INFOS; i++) {
    CBaseModelInfo *pModelInfo = CModelInfo::GetModelInfo(i);
    CTimeInfo *pTimeInfo = pModelInfo ? pModelInfo->GetTimeInfo() : nullptr;
    if (pTimeInfo && pTimeInfo->GetOtherTimeModel() != -1 &&
        ms_nPairedTimeModels < MAX_PAIRED_TIME_MODELS)
      ms_anPairedTimeModels[ms_nPairedTimeModels++] =
          static_cast<int16>(pTimeInfo->GetOtherTimeModel());
  }
  qsort(ms_anPairedTimeModels, ms_nPairedTimeModels, sizeof(int16),
        CompareModelIndices);
}

int CShadowMap::CompareModelIndices(const void *a, const void *b) {
  return *static_cast<const int16 *>(a) - *static_cast<const int16 *>(b);
}

bool CShadowMap::IsPairedTimeModel(int32 modelIndex) {
  if (ms_nPairedTimeModels < 0)
    FindPairedTimeModels();
  const int16 key = static_cast<int16>(modelIndex);
  return bsearch(&key, ms_anPairedTimeModels, ms_nPairedTimeModels,
                 sizeof(int16), CompareModelIndices) != nullptr;
}

// #6235: a model drawn without writing the depth (the IDE's 0x40) that is one
// flat sheet of see-through material: an overlay on another model's surface
// (grnd_alpha6, a second copy of Ganton gym's "GYM" mural on its wall; the
// San Fierro Medical Center's lettering, hosbibal3b_sfw; nine patches of dirt
// and paint on the ground). Its shadow could only fall on that surface, a copy
// offset by the sun. The signs and lettering inside a model's own mesh are the
// renderer's to leave out (openglpipe.cpp's _rxOpenGLMarkFlatOverlays). 11
// models of the stock map; the wires, fences and buntings drawn without the
// depth aren't flat and keep casting
bool CShadowMap::IsFlatOverlayModel(CEntity *pEntity) {
  RwObject *object = pEntity->GetRwObject();
  if (RwObjectGetType(object) != rpATOMIC)
    return false;
  const RpGeometry *pGeometry =
      RpAtomicGetGeometry(reinterpret_cast<RpAtomic *>(object));
  if (pGeometry->numMorphTargets < 1 || !pGeometry->morphTarget[0].verts ||
      !pGeometry->triangles || pGeometry->numTriangles < 1)
    return false;
  for (int32 i = 0; i < pGeometry->matList.numMaterials; i++)
    if (!CAtomicModelInfo::IsMaterialTranslucent(
            pGeometry->matList.materials[i]))
      return false;
  const RwV3d *pVerts = pGeometry->morphTarget[0].verts;
  const RpTriangle &first = pGeometry->triangles[0];
  CVector a(pVerts[first.vertIndex[0]].x, pVerts[first.vertIndex[0]].y,
            pVerts[first.vertIndex[0]].z);
  CVector b(pVerts[first.vertIndex[1]].x, pVerts[first.vertIndex[1]].y,
            pVerts[first.vertIndex[1]].z);
  CVector c(pVerts[first.vertIndex[2]].x, pVerts[first.vertIndex[2]].y,
            pVerts[first.vertIndex[2]].z);
  CVector normal = CrossProduct(b - a, c - a);
  if (normal.Magnitude() < 0.000001f)
    return false;
  normal.Normalise();
  for (int32 i = 0; i < pGeometry->numVertices; i++) {
    const CVector vertex(pVerts[i].x, pVerts[i].y, pVerts[i].z);
    if (CMaths::Abs(DotProduct(vertex - a, normal)) > FLAT_SHEET_THICKNESS)
      return false;
  }
  return true;
}

// whether a building's, a dummy's or an object's model casts into the map.
// PC's own casters: its real-time shadows are the peds' and the cutscene
// objects' (RealTimeShadow.cpp), and its stencil shadows the vehicles' and the
// buildings' and objects' with a shadow mesh in their collision, of a plain
// atomic model (MI_TYPE_ATOMIC: never a timed one), not a procedural object
// (StencilShadows.cpp's CStencilShadows__ListEntities). The map takes every
// model, so it keeps the timed buildings, and leaves out what PC's never had
// to: no IDE flag says a model doesn't cast. The entity flag bDontCastShadowsOn
// (the IDE's 0x80, and every big building's) is a receiver's: CShadows doesn't
// project its decals onto them (Shadows.cpp's CastShadowSectorList), and 5,080
// models carry it, trees, plants, fences and street lamps among them, so it
// isn't one here. Left out are (#6025's review: the user found lit windows and
// tags casting):
//  - the additive models (the IDE's 0x8, MI_DRAW_ADDITIVE): light that's added
//    to the scene, never in its way: the night windows (lanitewin*, nitelites*,
//    LTS*), the neon, the station's lights, the jellyfish;
//  - a timed model that's on only at night (its time on after its time off,
//    20 to 6) and isn't half of a day and night swap (no other time model, and
//    none names it): the overlays of light drawn over a building that's there
//    all day (CE_nitewindows*, nightlights0*_SFSE, the Vegas neon and signs'
//    lights, the floodbeams). The swaps (vgEpyrmd_nt, casinoblock5_nt) still
//    cast; the night's roller shutters (shutters0*_LAwN, laeGlenPark05Nt) are
//    left out with the overlays, flat on their shop fronts;
//  - the spray tags (the IDE's 0x100000, CTagManager::IsTag): paint on a
//    wall, a few cm off it, not a thing in the light's way;
//  - a flat overlay drawn without the depth (IsFlatOverlayModel, #6235)
// Every other model casts as it did, the trees' and fences' cut-outs among them
bool CShadowMap::IsCasterModel(CEntity *pEntity) {
  CBaseModelInfo *pModelInfo =
      CModelInfo::GetModelInfo(pEntity->GetModelIndex());
  if (pModelInfo->GetDrawAdditive())
    return false;
  CTimeInfo *pTimeInfo = pModelInfo->GetTimeInfo();
  if (pTimeInfo && pTimeInfo->GetTimeOn() > pTimeInfo->GetTimeOff() &&
      pTimeInfo->GetOtherTimeModel() == -1 &&
      !IsPairedTimeModel(pEntity->GetModelIndex()))
    return false;
  if (pModelInfo->GetDontWriteZBuffer() && IsFlatOverlayModel(pEntity))
    return false;
  return !CTagManager::IsTag(pEntity);
}

// what in a sector's lists casts: what the scene draws (ms_apCoveredLods'
// comment): a LOD (an entity that stands in for others far away:
// GetNumLodChildren) only where none of its children is loaded
// (#6025's review: the user found a world where only some things cast looks
// wrong). Each is drawn once (the scan code), in the current area, inside the
// box, of a model that casts (IsCasterModel); the dynamic things at once, the
// world's single atomics gathered for RenderStaticCasters
void CShadowMap::RenderCasterList(CPtrNode *pNode) {
  for (; pNode; pNode = pNode->GetNextPtr()) {
    CEntity *pEntity = pNode->GetEntity();
    if (pEntity->GetScanCode() == CWorld::GetCurrentScanCode())
      continue;
    if (!pEntity->GetRwObject() || !pEntity->GetIsVisible() ||
        !pEntity->IsInCurrentArea())
      continue;
    CEntity *pLodEntity = nullptr;
    if (pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy() ||
        pEntity->GetIsTypeObject()) {
      if (!IsCasterModel(pEntity))
        continue;
      const bool lod = pEntity->GetNumLodChildren() > 0;
      if (lod || pEntity->m_nFlags.bIsBIGBuilding) {
        // a LOD or a big building: where the scene draws it this frame it
        // casts, where it would be on screen but isn't drawn it doesn't (a
        // terrain LOD's ground over the detailed ground drawn there shadowed
        // it in triangles, the user's test of the cascades by the freeway),
        // off screen a LOD casts where none of its children is loaded
        if (!IsDrawnNow(pEntity)) {
          CVector centre;
          pEntity->GetBoundCentre(centre);
          if (TheCamera.IsSphereVisible(centre, pEntity->GetBoundRadius()))
            continue;
          if (lod)
            pLodEntity = pEntity; // decided at the end
        }
      } else if (pEntity->GetLod() && ms_nCoveredLods < MAX_COVERED_LODS)
        ms_apCoveredLods[ms_nCoveredLods++] = pEntity->GetLod();
    }
    if (pEntity->GetIsTypeObject()) {
      CObject *pObject = AsObject(pEntity);
      if (pObject->m_nObjectFlags.bHasExploded ||
          pObject->m_nObjectFlags.bHasBeenShattered)
        continue;
    }
    CVector centre;
    pEntity->GetBoundCentre(centre);
    if (!InBox(centre, pEntity->GetBoundRadius()))
      continue;
    if (pEntity->GetIsTypePed()) {
      RenderCasterPed(AsPed(pEntity));
      continue;
    }
    pEntity->SetScanCode(CWorld::GetCurrentScanCode());
    RwObject *object = pEntity->GetRwObject();
    if (!pEntity->GetIsTypeVehicle() && RwObjectGetType(object) == rpATOMIC) {
      RpAtomic *pAtomic = reinterpret_cast<RpAtomic *>(object);
      if (!(RpAtomicGetFlags(pAtomic) & rpATOMICRENDER))
        continue;
      if (ms_nStaticCasters == MAX_STATIC_CASTERS)
        RenderStaticCasters();
      ms_aStaticCasters[ms_nStaticCasters].pGeometry =
          RpAtomicGetGeometry(pAtomic);
      ms_aStaticCasters[ms_nStaticCasters].pAtomic = pAtomic;
      ms_aStaticCasters[ms_nStaticCasters].pLodEntity = pLodEntity;
      ms_nStaticCasters++;
      continue;
    }
    RenderCasterObject(pEntity);
    if (pEntity->GetIsTypeVehicle()) {
      CVehicle *pVehicle = AsVehicle(pEntity);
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
void CShadowMap::RenderCasters(const CVector &toLight) {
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
    up = CMaths::Min(CMaths::Max(CASTER_TOP_Z - ms_vecBoxCentre.z, 0.0f) * lean,
                     CASTER_REACH_MAX);
    down = CMaths::Min(
        CMaths::Max(ms_vecBoxCentre.z - RECEIVER_BOTTOM_Z, 0.0f) * lean,
        RECEIVER_REACH_MAX);
  }
  const float side = ms_fBoxHalf * 1.42f; // the box's corners, at any turn
  const float fromX = ms_vecBoxCentre.x - dirX * down;
  const float fromY = ms_vecBoxCentre.y - dirY * down;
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
  // the big buildings (the LODs, and the buildings drawn so far they're kept
  // with them) are in the LOD sectors' lists (200 m a side), not the sectors'
  {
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
      if (ms_bFarthest) {
        // the farthest cascade's: the buildings alone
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
  ms_nCoveredLods = 0;
}

// indoors only the player casts, with his weapon and jetpack, and the vehicle
// he's in (#6025's review in Madd Dogg's mansion: the furniture's, the walls'
// and the other peds' shadows clashed with the interiors' baked shading and
// looked wrong). Was: everything below a cut 1.3 m over the player's centre
// (the map's near plane), so the ceiling and the floors above cast nothing
bool CShadowMap::IsPlayerCaster(CEntity *pEntity) {
  CPlayerPed *pPlayer = FindPlayerPed();
  return pPlayer && (pEntity == pPlayer || (pPlayer->m_nPedFlags.bInVehicle &&
                                            pEntity == pPlayer->m_pMyVehicle));
}

void CShadowMap::RenderInteriorCasters() {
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

// a cascade's caster pass: its camera on the atlas, its square of it (from the
// atlas's bottom left) cleared and the casters drawn, with its matrix kept.
// farIndex: a far cascade (1-3, else 0). Every cascade takes what the scene
// draws, at any size (so a thing that's drawn never shows without its
// shadow), cascade 3 the buildings and the LODs alone
bool CShadowMap::RenderMap(RwCamera *camera, const CVector &centre, float half,
                           float depth, int32 x, int32 y, int32 size,
                           int32 farIndex, float *matrix,
                           const CVector &toLight) {
  if (!RwCameraBeginUpdate(camera))
    return false;
  ms_vecBoxCentre = centre;
  ms_fBoxHalf = half;
  ms_fBoxDepth = depth;
  ms_bFarthest = farIndex == NUM_FAR_CASCADES;
  ms_nCoveredLods = 0;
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
void CShadowMap::MultiplyMatrices(const float *a, const float *b, float *out) {
  for (int32 c = 0; c < 4; c++)
    for (int32 r = 0; r < 4; r++) {
      float sum = 0.0f;
      for (int32 k = 0; k < 4; k++)
        sum += a[k * 4 + r] * b[c * 4 + k];
      out[c * 4 + r] = sum;
    }
}

// an affine matrix's inverse (the maps' are: orthographic, w 1)
void CShadowMap::InvertAffine(const float *m, float *out) {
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

// a far cascade's matrix for the receivers: the map's coordinates (0 to 1, the
// clip space's halved and moved) back to the world, then to the ring's clip
// space as it was drawn, and to its coordinates
void CShadowMap::FarReceiverMatrix(const float *farClip, float *out) {
  static const float toClip[16] = {2.0f,  0.0f,  0.0f,  0.0f, 0.0f, 2.0f,
                                   0.0f,  0.0f,  0.0f,  0.0f, 2.0f, 0.0f,
                                   -1.0f, -1.0f, -1.0f, 1.0f};
  static const float fromClip[16] = {0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f,
                                     0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f,
                                     0.5f, 0.5f, 0.5f, 1.0f};
  float inverse[16], a[16], b[16];
  InvertAffine(ms_aMatrix, inverse);
  MultiplyMatrices(inverse, toClip, a);
  MultiplyMatrices(farClip, a, b);
  MultiplyMatrices(fromClip, b, out);
}

// the far cascades' passes: at Very High every frame (the prototype's test:
// drawn every second or fourth frame, their edges stepped as the sun and the
// camera moved); at High in turns, cascades 1 and 2 on alternate frames and 3
// every fourth, which its wider kernel hides, each sooner when its sphere
// moved 3% of its radius (the camera turning or flying: a tenth left a strip
// of the view out of a cascade drawn a few frames before) or changed size. A
// cascade keeps the matrix it was drawn with, so the receivers find it where
// it was. Indoors they're off
bool CShadowMap::RenderFarCascades(const CVector &toLight) {
  ms_nFrame++;
  for (int32 k = 0; k < NUM_FAR_CASCADES; k++) {
    FarCascade &cascade = ms_aFarCascades[k];
    if (CGame::currArea != 0) {
      cascade.bValid = false;
      continue;
    }
    const float half = ms_aSliceRadius[k + 1];
    const CVector &want = ms_aSliceCentre[k + 1];
    const bool turn =
        k == 2 ? (ms_nFrame & 3) == 0 : (ms_nFrame & 1) == (uint32)k;
    const bool due = ms_bVeryHigh || turn || !cascade.bValid ||
                     half != cascade.fHalf ||
                     (want - cascade.vecWanted).Magnitude() > 0.03f * half;
    if (!due)
      continue;
    cascade.bValid = false;
    const int32 size = ms_pLayout->farSize[k];
    const CVector centre =
        PlaceSphereCamera(cascade.pCamera, want, half, size, FAR_DEPTH);
    if (!RenderMap(cascade.pCamera, centre, half, FAR_DEPTH,
                   ms_pLayout->farX[k], ms_pLayout->farY[k], size, k + 1,
                   cascade.aMatrix, toLight))
      return false;
    cascade.vecWanted = want;
    cascade.bValid = true;
    cascade.fHalf = half;
    cascade.vecCentre = centre;
  }
  return true;
}

// the receivers' far cascade matrices, biases and squares (ms_aRings)
void CShadowMap::SetFarReceivers() {
  memset(ms_aRings, 0, sizeof(ms_aRings));
  for (int32 k = 0; k < NUM_FAR_CASCADES; k++) {
    const FarCascade &cascade = ms_aFarCascades[k];
    float *tile = ms_aRings + 56 + 4 * k;
    tile[0] = (float)ms_pLayout->farX[k];
    tile[1] = (float)ms_pLayout->farY[k];
    tile[2] = (float)ms_pLayout->farSize[k];
    tile[3] = ms_pLayout->farSpacing[k];
    if (!cascade.bValid)
      continue; // a matrix of zeroes: the cascade's edge everywhere
    FarReceiverMatrix(cascade.aMatrix, ms_aRings + 16 * k);
    const float texel = 2.0f * cascade.fHalf / ms_pLayout->farSize[k];
    ms_aRings[48 + 2 * k] = FAR_TEXEL_DEPTH_BIAS * texel / (2.0f * FAR_DEPTH);
    ms_aRings[49 + 2 * k] = FAR_TEXEL_SLOPE_BIAS * texel / (2.0f * FAR_DEPTH);
  }
  ms_aRings[54] = 2.0f * MAP_DEPTH / (2.0f * ms_fMainHalf);
  ms_aRings[55] = 1.0f / (float)ms_pLayout->atlasHeight;
  ms_aRings[68] = (float)NEAR_X;
  ms_aRings[69] = (float)NEAR_Y;
  ms_aRings[70] = (float)MAP_SIZE;
}

bool IsShadowMapSupported() { return PortShadowMapSupported() != FALSE; }

void CShadowMap::Update() {
  ms_nCastersLastFrame = ms_nCastersDrawn; // #6075
  ms_nCastersDrawn = 0;
  ms_bOn = false;
  if (!IsShadowMapChosen() || !IsShadowMapSupported())
    return;
  CVector toLight;
  float litLevel;
  float darkness = FindLight(toLight, litLevel);
  if (darkness <= 0.001f)
    return;
  const bool veryHigh =
      CGraphicsQualityMgr::GetShadowQuality() == SHADOW_QUALITY_VERY_HIGH;
  if (ms_pCamera && ms_bVeryHigh != veryHigh)
    Shutdown();
  if (!ms_pCamera && !CreateCamera(veryHigh))
    return;
  PlaceBox(toLight);
  GatherDrawn();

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
  RwRenderStateSetValue(rwRENDERSTATETEXTUREADDRESS, rwTEXTUREADDRESSWRAP);
  RwRenderStateSetValue(rwRENDERSTATEFOGENABLE, FALSE);
  RwRenderStateSetValue(rwRENDERSTATEZTESTENABLE, TRUE);
  RwRenderStateSetValue(rwRENDERSTATEZWRITEENABLE, TRUE);
  RwRenderStateSetValue(rwRENDERSTATECULLMODE, rwCULLMODECULLNONE);
  RwRenderStateSetValue(rwRENDERSTATEALPHATESTFUNCTION,
                        rwALPHATESTFUNCTIONGREATEREQUAL);
  RwRenderStateSetValue(rwRENDERSTATEALPHATESTFUNCTIONREF, CASTER_ALPHA_REF);

  // each square cleared as it's drawn
  bool drawn = RenderMap(ms_pCamera, ms_vecCentre, ms_fMainHalf, MAP_DEPTH, 0,
                         0, MAP_SIZE, 0, ms_aMatrix, toLight);
  if (drawn && ms_pNearCamera)
    drawn = RenderMap(ms_pNearCamera, ms_vecNearCentre, NEAR_HALF, MAP_DEPTH,
                      NEAR_X, NEAR_Y, MAP_SIZE, 0, ms_aNearMatrix, toLight);
  if (drawn)
    drawn = RenderFarCascades(toLight);

  RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, address);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, alphaRef);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, alphaFunction);
  RwRenderStateSet(rwRENDERSTATECULLMODE, cull);
  RwRenderStateSet(rwRENDERSTATEFOGENABLE, fog);
  if (!drawn)
    return;

  ms_aParams[0] = darkness;
  ms_aParams[1] = NORMAL_OFFSET;
  ms_aParams[2] = (float)ms_pLayout->atlasWidth;
  ms_aParams[3] = FAR_DEPTH_BIAS / (2.0f * MAP_DEPTH);
  ms_aLight[0] = toLight.x;
  ms_aLight[1] = toLight.y;
  ms_aLight[2] = toLight.z;
  ms_aLight[3] = litLevel;
  ms_aCascade[0] = ms_aCascade[1] = ms_aCascade[2] = ms_aCascade[3] = 0.0f;
  if (ms_pNearCamera) {
    // the near map's coordinates from the far one's: the boxes share the
    // light's axes and depth, so near = (far - corner) * scale. The corner
    // from where both matrices put one point (the near box's centre), which
    // keeps each camera's half-texel shift
    const float scale = ms_fMainHalf / NEAR_HALF;
    const CVector &p = ms_vecNearCentre;
    float farU = 0.5f + 0.5f * (ms_aMatrix[0] * p.x + ms_aMatrix[4] * p.y +
                                ms_aMatrix[8] * p.z + ms_aMatrix[12]);
    float farV = 0.5f + 0.5f * (ms_aMatrix[1] * p.x + ms_aMatrix[5] * p.y +
                                ms_aMatrix[9] * p.z + ms_aMatrix[13]);
    float nearU =
        0.5f + 0.5f * (ms_aNearMatrix[0] * p.x + ms_aNearMatrix[4] * p.y +
                       ms_aNearMatrix[8] * p.z + ms_aNearMatrix[12]);
    float nearV =
        0.5f + 0.5f * (ms_aNearMatrix[1] * p.x + ms_aNearMatrix[5] * p.y +
                       ms_aNearMatrix[9] * p.z + ms_aNearMatrix[13]);
    ms_aCascade[0] = scale;
    ms_aCascade[1] = farU - nearU / scale;
    ms_aCascade[2] = farV - nearV / scale;
    ms_aCascade[3] = NEAR_DEPTH_BIAS / (2.0f * MAP_DEPTH);
  }
  SetFarReceivers();
  ms_bOn = true;
}

void CShadowMap::BeginReceivers() {
  if (!ms_bOn || ms_bReceiving)
    return;
  PortShadowMapBeginReceivers(ms_pRaster, ms_aMatrix, ms_aParams, ms_aLight,
                              ms_aCascade, ms_aRings);
  ms_bReceiving = true;
}

void CShadowMap::EndReceivers() {
  if (!ms_bReceiving)
    return;
  PortShadowMapEndReceivers();
  ms_bReceiving = false;
}

bool CShadowMap::IsOn() { return ms_bOn; }

bool CShadowMap::Covers(const CVector &point, CEntity *pEntity) {
  if (!ms_bOn)
    return false;
  if (CGame::currArea != 0 && !IsPlayerCaster(pEntity))
    return false;
  // inside the box or the far cascades that hold every caster (1 and 2), short
  // of where they hand over
  for (int32 k = 0; k < NUM_FAR_CASCADES; k++) {
    const CVector &centre =
        k == 0 ? ms_vecCentre : ms_aFarCascades[k - 1].vecCentre;
    const float half = k == 0 ? ms_fMainHalf : ms_aFarCascades[k - 1].fHalf;
    if (k > 0 && !ms_aFarCascades[k - 1].bValid)
      continue;
    CVector d = point - centre;
    const float covered = half * MAP_COVERED;
    if (CMaths::Abs(DotProduct(d, ms_vecRight)) < covered &&
        CMaths::Abs(DotProduct(d, ms_vecUp)) < covered)
      return true;
  }
  return false;
}

void CShadowMap::Shutdown() {
  ms_bOn = false;
  EndReceivers();
  DestroyMapCamera(ms_pNearCamera);
  for (int32 k = 0; k < NUM_FAR_CASCADES; k++) {
    DestroyMapCamera(ms_aFarCascades[k].pCamera);
    ms_aFarCascades[k].bValid = false;
  }
  DestroyMapCamera(ms_pCamera);
  if (ms_pRaster) {
    RwRasterDestroy(ms_pRaster);
    ms_pRaster = nullptr;
  }
}
