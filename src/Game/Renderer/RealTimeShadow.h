// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include <rpworld.h>
#include <rwcore.h>

class CPed;
class CPhysical;
class CRealTimeShadow;
class CShadowCamera;
class CVector;
class CVehicle;

class CShadowCamera {
  RwCamera *m_pShadowCamera;
  RwTexture *m_pShadowTexture;

public:
  CShadowCamera();
  ~CShadowCamera();
  RwCamera *Create(RwInt32 res);
  void Destroy();
  void ReInitRasters();
  RwCamera *SetFrustum(RwReal objectRadius);
  RwCamera *SetLight(RpLight *light);
  RwCamera *SetCenter(RwV3d *center);
  RwCamera *Update(RpClump *pClump, CPed *pPed = nullptr);
  RwCamera *Update(RpAtomic *pAtomic);
  // #6013: the camera's axes set as given (the ridden bike's shadow looks
  // down the light's way, not along the horizon as SetLight leaves it), and
  // the rider and his bike drawn into it, the bike as dark as bikeFade (0 none,
  // 1 the rider's own darkness)
  RwCamera *SetAxes(const CVector &right, const CVector &up, const CVector &at);
  RwCamera *UpdateRiddenBike(RpClump *pPedClump, CPed *pPed,
                             RpClump *pBikeClump, float bikeFade);
  RwRaster *ShadowRasterRender(RwV2d *_vx);
  RwRaster *GetRwRenderRaster();
  RwTexture *GetRwRenderTexture();
  RwCamera *GetRwCamera() { return m_pShadowCamera; }
  operator RwCamera *();
  RwRaster *RasterResample(RwRaster *pSourceRaster);
  RwRaster *RasterBlur(RwRaster *pSourceRaster, int numPass);
  RwRaster *RasterGradient(RwRaster *pSourceRaster);
  RwRaster *MakeGradientRaster();
  RwRaster *DrawOutlineBorder(const RwRGBA &color);

  // RealTimeShadow.cpp's (SilentPatch's fix): a ped's weapon and jetpack drawn
  // into a shadow, untextured and unlit; the shadow map's casters too (#6025)
  static void RenderPedWeaponAndJetPackForShadow(CPed *pPed);

private:
  void InvertRaster();
  void ApplyAlphaMapToRaster();
  // SilentPatch's fix: one atomic of the weapon drawn (#6145: was a
  // file-scope callback)
  static RpAtomic *ShCamWeaponRenderCB(RpAtomic *pAtomic, void *pData);
};

class CRealTimeShadow {
public:
  CPhysical *m_pPhysical;
  bool8 m_usedThisFrame;
  int8 m_fadeVal;

private:
  CShadowCamera m_ShadowCamera;
  bool m_bAAResample;
  CShadowCamera
      m_ResampleCamera; // placeholder name: 0x14, from Update and Create
  unsigned int m_nNumBlurPass;
  bool m_bGradientDistDisappear;
  RwUInt32 m_rpObjectType;
  RpLight *m_pDirectionalLight;
  RwSphere m_ClumpBoundingSphere;
  RwSphere m_ClumpWorldBoundingSphere;
  // CRealTimeShadowManager::Update hands out the cameras (not in the DWARF:
  // friends never are)
  friend class CRealTimeShadowManager;
  // CShadows::RenderStoredShadows reads the world bounding sphere's radius
  // directly
  friend class CShadows;

  // #6013: the bike the player rides, drawn into his shadow (the player's
  // shadow only, m_pRealTimeShadows[0]), and how far it has faded in (0 to 1:
  // the bike's stencil shadow is drawn at 1 minus it). While it's above 0 the
  // shadow is drawn by the cameras below, with the sphere round the rider and
  // the bike, of RIDDEN_BIKE_SHADOW_SCALE times the rider's radius
  CVehicle *m_pRiddenBike;
  float m_fRiddenBikeFade;
  // how far PC's projection of the rider alone puts his shadow out from
  // where a true projection does (its constant term, the light's way, in m)
  float m_fRiddenBikeRiderOffset;
  RwSphere m_RiddenBikeWorldSphere;
  CShadowCamera m_RiddenBikeCamera;
  CShadowCamera m_RiddenBikeResampleCamera;

public:
  CRealTimeShadow();
  ~CRealTimeShadow();
  bool CreateRiddenBikeCameras();
  void SetRiddenBike(CVehicle *pBike);
  bool UpdateRiddenBikeSphere();
  bool IsRiddenBikeShadow() const {
    return m_pRiddenBike != nullptr && m_fRiddenBikeFade > 0.0f;
  }
  float GetRiddenBikeFade() const { return m_fRiddenBikeFade; }
  float GetRiddenBikeRiderOffset() const { return m_fRiddenBikeRiderOffset; }
  bool Create(bool bResampleRaster, int NumBlurPass,
              bool bGradientDistDisappear);
  bool SetShadowedObject(CPhysical *pPhysical);
  void Destroy();
  RwTexture *Update();
  RwTexture *GetShadowRwTexture();
  void Render(int32 shadowNum, float ShadowStrength);
  RwFrame *SetLightProperties(float Azimuth, float Elevation,
                              bool bUpdateCamera);
  void DrawBorderAroundTexture(const RwRGBA &borderColor);
  RwSphere *GetClumpBoundingSphere();
  RwSphere *GetClumpWorldBoundingSphere() {
    return IsRiddenBikeShadow() ? &m_RiddenBikeWorldSphere
                                : &m_ClumpWorldBoundingSphere;
  }
  CShadowCamera *GetShadowCamera();
};

// CRealTimeShadowManager's shadows. Real name unknown: Android has the literal.
// #6063: PC's 16 (the player's and 15 others'), 40 here: each has its cameras'
// rasters (128 x 128 and 64 x 64), made at Init, and is drawn and blurred each
// frame it's used, so the number stays fixed; a ped or vehicle past them gets
// no real-time shadow, as in PC
#define MAX_NUM_REALTIME_SHADOWS 40 // real name unknown
// CShadowCamera::Create's sizes, as powers of two: a shadow's camera (128 x
// 128) and the resample and image-processing cameras (64 x 64); and each
// shadow's blur passes. Real names unknown: Android has the literals
#define REALTIME_SHADOW_CAMERA_RES 7   // real name unknown
#define REALTIME_SHADOW_RESAMPLE_RES 6 // real name unknown
#define REALTIME_SHADOW_BLUR_PASSES 4  // real name unknown
// CRealTimeShadowManager::Update: a shadow fades in and out by this much a
// frame, up to the most. Real names unknown
#define REALTIME_SHADOW_FADE_STEP 3  // real name unknown
#define REALTIME_SHADOW_FADE_MAX 100 // real name unknown
// #6013: the ridden bike's shadow. Its sphere is this many times the rider's
// radius, and its cameras this many times the size (one power of two up), so
// a texel covers as much ground as in the rider's own shadow; it fades in and
// out over this many seconds of game time. Its camera looks down the light's
// way at the slope PC's projection of a ped gives (a point p m up lands
// 1.2728 p out: sqrt 2 * 0.9, CastShadowEntityXYZ's tilt and scale), so the
// rider's part matches his own shadow, and its ground is 0.9 as wide across
// the light as the picture at first, as PC's is, and as wide at the end
#define RIDDEN_BIKE_SHADOW_SCALE 2
#define RIDDEN_BIKE_SHADOW_FADE_TIME 0.4f
#define RIDDEN_BIKE_SHADOW_SLOPE 1.2728f
#define RIDDEN_BIKE_SHADOW_RIDER_WIDTH 0.9f

class CRealTimeShadowManager {
public:
  bool8 m_initialised;
  bool8 m_needReinit; // placeholder name: Update calls ReInit when it's set
  CRealTimeShadow *m_pRealTimeShadows[MAX_NUM_REALTIME_SHADOWS];
  CShadowCamera m_IPCameraMB;
  CShadowCamera m_IPCameraGradient;
  // #6013: the ridden bike's shadow's blur, of its resample camera's size
  CShadowCamera m_IPCameraMBRiddenBike;

private:
public:
  CRealTimeShadowManager();
  ~CRealTimeShadowManager();
  void Init();
  void Exit();
  void Update();
  void ReInit();
  void DoShadowThisFrame(CPhysical *pPhysical);
  CRealTimeShadow *GetRealTimeShadow(CPhysical *pPhysical);
  void ReturnRealTimeShadow(CRealTimeShadow *pRealTimeShadow);
  void UpdateRiddenBike();
};

// defined in RealTimeShadow.cpp
extern CRealTimeShadowManager g_realTimeShadowMan;
RwBool Im2DRenderQuad(float x1, float y1, float x2, float y2, float z,
                      float recipCamZ, float uvOffset);
