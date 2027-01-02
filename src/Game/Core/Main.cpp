#include "../Audio/AudioEngine.h"
#include "../Control/replay.h"
#include "../FrontEnd/Frontend.h"
#include "../FrontEnd/loadingscreen.h"
#include "../Maths/Maths.h"
#include "../Maths/Rect.h"
#include "../Peds/PlayerPed.h"
#include "../Pipes/PC_PlantsMgr.h"
#include "../Renderer/Draw.h"
#include "../Renderer/Sprite.h"
#include "../Renderer/color.h"
#include "../Renderer/pointlights.h"
#include "../Renderer/specialfx.h"
#include "../Renderer/sprite2d.h"
#include "../Renderer/weather.h"
#include "../RwStuff/RenderState.h"
#include "../RwStuff/TxdStore.h"
#include "../RwStuff/setup.h"
#include "../skeleton/skeleton.h"
#include "Camera.h"
#include "Game.h"
#include "GtasamfUi.h"
#include "Pad.h"
#include "PerfOverlay.h" // the performance overlay (#6075)
#include "Renderer.h"
#include "TimeCycle.h"
#include "Timer.h"
#include "World.h"
#include "player.h"
#include <rpworld.h>
#include <rwcore.h>
#include <stdio.h>
#include <string.h>

#include "../Collision/CollisionPlugin.h"
#include "../Control/darkel.h"
#include "../Control/garages.h"
#include "../Control/onsctime.h"
#include "../Control/pickups.h"
#include "../Control/script.h"
#include "../FrontEnd/hud.h"
#include "../Peds/PopCycle.h"
#include "../Pipes/CarFXRenderer.h"
#include "../Pipes/CustomBuildingRenderer.h"
#include "../Renderer/2DEffect.h"
#include "../Renderer/Coronas.h"
#include "../Renderer/PostEffects.h"
#include "../Renderer/RealTimeShadow.h"
#include "../Renderer/ShadowMap.h"
#include "../Renderer/Shadows.h"
#include "../Renderer/birds.h"
#include "../Renderer/clouds.h"
#include "../Renderer/fluff.h"
#include "../Renderer/font.h"
#include "../Renderer/glass.h"
#include "../Renderer/skidmarks.h"
#include "../Text/messages.h"
#include "../Vehicles/Heli.h"
#include "Debug.h"
#include "ropes.h"
// credits.h after script.h: CHeli's and CTheScripts' search-light counts
// (53d590/a0), then CCredits::Render (53d5b0)
#include "../Renderer/credits.h"

#include "../Control/record.h"
#include "../Effects/fx.h"
#include "../Objects/BreakObject.h"
#include "../Renderer/watercannon.h"
#include "../RwStuff/PipelinePlugin.h"
#include "../RwStuff/VisibilityPlugins.h"
#include "../RwStuff/handy.h"
#include "../RwStuff/lights.h"
#include "../Vehicles/WaterLevel.h"
#include "../Weapons/WeaponEffects.h"
#include "user.h"
#include <rpanisot.h>
#include <rphanim.h>
#include <rpmatfx.h>
#include <rpskin.h>
#include <rpuvanim.h>
#include <rtanim.h>
#include <rtbmp.h>

class CWeapon_ {
public:
};
class CWorldPeds {
public:
};

// Direct3D 9's d3d9.h (the Windows SDK's) for Terminate3D's device, its gamma
// ramp and D3DSGR_CALIBRATE; the original's file has none of its IIDs (no
// <initguid.h>)
#include <d3d9.h>

// savedGamma, the gamma ramp that was in use before the game changed it, and
// bGammaSaved, whether it has
#include "../win/osw.h"

#include "../Animation/RpAnimBlend.h"
#include "../Renderer/StencilShadows.h"
#include "../RwStuff/NodeNamePlugin.h"
#include "../RwStuff/RwCam.h"
#include "../win/event.h"
#include "../win/protCheck.h"
#include "Init_overlay.h"

// Main.cpp's own values. Real names unknown: Android has the literals (PC's
// Idle and scope borders aren't Android's). RenderScene's black borders around
// the sniper's and the rocket launcher's first-person scopes, in 640x448 units
// from the screen's centre: the clear area's half width, the sniper's half
// height, and the rocket's top and bottom
#define SCOPE_CLEAR_HALF_WIDTH 210.0f         // real name unknown
#define SNIPER_SCOPE_CLEAR_HALF_HEIGHT 210.0f // real name unknown
#define ROCKET_SCOPE_CLEAR_TOP 180.0f         // real name unknown
#define ROCKET_SCOPE_CLEAR_BOTTOM 170.0f      // real name unknown
// DoFade: the fade in after a load's wait, and the fade rectangle's overlap
// past each screen edge
#define LOAD_FADE_IN_TIME 3.0f // real name unknown
#define FADE_RECT_MARGIN 5     // real name unknown
// Idle: the least time (ms) between two frames
#define MIN_FRAME_TIME 14 // real name unknown
// The numbers left bare here (#4452) are Android's literals too: PI / 360.0f
// takes half the field of view in radians, 1.0f / 16777216.0f is the 24-bit z
// buffer's unit, the 255s are full alpha and white fog, the horizon band
// is 4.0f wide, the shadows' 0.25f, the motion blur's 150, version 78 and the
// buffers' sizes

// Android's order (Main.cpp:112-125); under the precompiled header cl writes
// them last defined first, which is where the original has them (b72c28-b72c88)
RwBool SkipAllMPEGs;
extern "C" bool8 g_bUsingAnimViewer;
bool8 g_bUsingAnimViewer;
float gHorZ;
CRGBA gColourTop;
CRGBA gColourBottom;
uint16 version_number;
char version_name[64];
#include "../SaveLoad/GenericGameStorage.h"
#include "UserSettings.h"
#include <stdlib.h>

bool DoRWStuffStartOfFrame_Horizon(Int16 TopRed, Int16 TopGreen, Int16 TopBlue,
                                   Int16 BottomRed, Int16 BottomGreen,
                                   Int16 BottomBlue, Int16 alpha);

void IdleThread(void *pData) {
  while (true)
    ;
}

RwBool RwGrabScreen(RwCamera *camera, RwChar *filename) {
  char temp[255];
  RwImage *pImage = RsGrabScreen(camera);
  RwBool rt = TRUE;

  if (pImage) {
    strcpy(temp, filename);

    if (!RtBMPImageWrite(pImage, temp))
      rt = FALSE;

    RwImageDestroy(pImage);

    return rt;
  }
  return FALSE;
}

// Android returns ms_bTakePhoto as it is; the original normalises it (test al,
// al / setne al), as this form does
bool TakeJPegPhoto(RwCamera *pCamera) {
  if (CWeapon::ms_bTakePhoto)
    return true;
  return false;
}

bool DoRWStuffStartOfFrame(Int16 TopRed, Int16 TopGreen, Int16 TopBlue,
                           Int16 BottomRed, Int16 BottomGreen, Int16 BottomBlue,
                           Int16 alpha) {
  CDraw::CalculateAspectRatio();
  CRGBA ColourTop;
  CRGBA ColourBottom;

  CFont::SetAlphaFade(255.0f);

  ColourTop.red = TopRed;
  ColourTop.green = TopGreen;
  ColourTop.blue = TopBlue;
  ColourTop.alpha = alpha;
  ColourBottom.red = BottomRed;
  ColourBottom.green = BottomGreen;
  ColourBottom.blue = BottomBlue;
  ColourBottom.alpha = alpha;

  float ViewWindow = CMaths::Tan(CDraw::GetFOV() * (PI / 360.0f));

  CameraSize(Scene.camera, nullptr, ViewWindow, CDraw::GetAspectRatio());

  CVisibilityPlugins::SetRenderWareCamera(Scene.camera);

  RwCameraClear(Scene.camera, static_cast<RwRGBA *>(&ColourTop),
                rwCAMERACLEARZ);

  if (!RsCameraBeginUpdate(Scene.camera))
    return false;

  CSprite2d::InitPerFrame();

  if (alpha != 0) {
    CSprite2d::DrawRect(
        CRect(0.0f, 0.0f, RsGlobal.screenWidth, RsGlobal.screenHeight),
        ColourBottom, ColourBottom, ColourTop, ColourTop);
  }

  return true;
}

bool DoRWStuffStartOfFrame_Horizon(Int16 TopRed, Int16 TopGreen, Int16 TopBlue,
                                   Int16 BottomRed, Int16 BottomGreen,
                                   Int16 BottomBlue, Int16 alpha) {
  float ViewWindow = CMaths::Tan(CDraw::GetFOV() * (PI / 360.0f));

  CDraw::CalculateAspectRatio();

  CameraSize(Scene.camera, nullptr, ViewWindow, CDraw::GetAspectRatio());

  CVisibilityPlugins::SetRenderWareCamera(Scene.camera);

  // RV: libGTASA declares CRGBA clearColor (DWARF line 1188, the sky-top colour
  // mobile clears with); declared, it calls PC's out-of-line CRGBA::CRGBA(r, g,
  // b, a) (7170c0), and PC's function makes no such call (it clears with
  // gColourTop), so PC's source didn't have it
  RwCameraClear(Scene.camera, static_cast<RwRGBA *>(&gColourTop),
                rwCAMERACLEARZ | rwCAMERACLEARSTENCIL);

  if (!RsCameraBeginUpdate(Scene.camera))
    return false;

  DefinedState();
  TheCamera.UpdateViewMatrix();

  CClouds::RenderSkyPolys();

  return true;
}

void DoRWStuffEndOfFrame() {
  CDebug::DebugDisplayTextBuffer();

  FlushObrsPrintfs();

  RwCameraEndUpdate(Scene.camera);

  // not PC's (#6075): the main thread's work for the frame ends at the swap
  CPerfOverlay::EndMainWork();

  RsCameraShowRaster(Scene.camera);
}

RwBool PluginAttach() {
  if (!RpWorldPluginAttach())
    return FALSE;

  if (!RpSkinPluginAttach())
    return FALSE;

  if (!RtAnimInitialize())
    return FALSE;

  if (!RpHAnimPluginAttach())
    return FALSE;

  if (!NodeNamePluginAttach())
    return FALSE;

  if (!CVisibilityPlugins::PluginAttach())
    return FALSE;

  if (!RpAnimBlendPluginAttach())
    return FALSE;

  if (!CTxdStore::PluginAttach())
    return FALSE;

  if (!RpMatFXPluginAttach())
    return FALSE;

  if (!RpUVAnimPluginAttach())
    return FALSE;

  if (!CCustomBuildingRenderer::PluginAttach())
    return FALSE;

  if (!CCarFXRenderer::RegisterPlugins())
    return FALSE;

  RpAnisotPluginAttach();

  if (!BreakablePluginAttach())
    return FALSE;

  if (!CCollisionPlugin::PluginAttach())
    return FALSE;

  if (!C2dEffect::PluginAttach())
    return FALSE;

  if (!PipelinePluginAttach())
    return FALSE;

  return TRUE;
}

void Terminate3D(void *param) {
  CGame::ShutdownRenderWare();

  if (bGammaSaved) {
    IDirect3DDevice9 *pDevice =
        static_cast<IDirect3DDevice9 *>(RwD3D9GetCurrentD3DDevice());
    if (pDevice)
      pDevice->SetGammaRamp(0, D3DSGR_CALIBRATE, &savedGamma);
    bGammaSaved = false;
  }

  RsRwTerminate();
}

RwCamera *NewTileRendererCB(RwCamera *camera, RwInt32 x, RwInt32 y,
                            void *data) {
  RwCamera *SaveCamera = Scene.camera;
  Scene.camera = camera;
  CDraw::CalculateAspectRatio();

  RpWorldAddCamera(Scene.world, Scene.camera);

  CVisibilityPlugins::SetRenderWareCamera(Scene.camera);

  RwCameraClear(Scene.camera, static_cast<RwRGBA *>(&gColourTop),
                rwCAMERACLEARZ | rwCAMERACLEARSTENCIL);

  RsCameraBeginUpdate(Scene.camera);

  gHorZ = CSprite::CalcHorizonCoors();

  if (gHorZ < 0.0f) {
    gColourTop.red = CTimeCycle::GetFogRed();
    gColourTop.green = CTimeCycle::GetFogGreen();
    gColourTop.blue = CTimeCycle::GetFogBlue();
    gColourTop.alpha = 255;
    gColourBottom.red = CTimeCycle::GetFogRed();
    gColourBottom.green = CTimeCycle::GetFogGreen();
    gColourBottom.blue = CTimeCycle::GetFogBlue();
    gColourBottom.alpha = 255;

    CSprite2d::DrawRect(
        CRect(0.0f, 0.0f, RsGlobal.screenWidth, RsGlobal.screenHeight),
        gColourBottom, gColourBottom, gColourTop, gColourTop);
  } else if (gHorZ > RsGlobal.screenHeight) {
    gColourTop.red = CTimeCycle::GetSkyTopRed();
    gColourTop.green = CTimeCycle::GetSkyTopGreen();
    gColourTop.blue = CTimeCycle::GetSkyTopBlue();
    gColourTop.alpha = 255;
    gColourBottom.red = CTimeCycle::GetSkyBottomRed();
    gColourBottom.green = CTimeCycle::GetSkyBottomGreen();
    gColourBottom.blue = CTimeCycle::GetSkyBottomBlue();
    gColourBottom.alpha = 255;

    CSprite2d::DrawRect(CRect(0.0f, 0.0f, RsGlobal.screenWidth, gHorZ),
                        gColourBottom, gColourBottom, gColourTop, gColourTop);
  } else {
    if (y == 1) {
      gColourTop.red = CTimeCycle::GetSkyTopRed();
      gColourTop.green = CTimeCycle::GetSkyTopGreen();
      gColourTop.blue = CTimeCycle::GetSkyTopBlue();
      gColourTop.alpha = 255;
      gColourBottom.red = CTimeCycle::GetSkyBottomRed();
      gColourBottom.green = CTimeCycle::GetSkyBottomGreen();
      gColourBottom.blue = CTimeCycle::GetSkyBottomBlue();
      gColourBottom.alpha = 255;

      CSprite2d::DrawRect(
          CRect(0.0f, -RsGlobal.screenHeight, RsGlobal.screenWidth,
                gHorZ + 4.0f < RsGlobal.screenWidth ? gHorZ + 4.0f
                                                    : RsGlobal.screenWidth),
          gColourBottom, gColourBottom, gColourTop, gColourTop);
    } else {
      gColourTop.red = CTimeCycle::GetSkyTopRed();
      gColourTop.green = CTimeCycle::GetSkyTopGreen();
      gColourTop.blue = CTimeCycle::GetSkyTopBlue();
      gColourTop.alpha = 255;
      gColourBottom.red = CTimeCycle::GetSkyBottomRed();
      gColourBottom.green = CTimeCycle::GetSkyBottomGreen();
      gColourBottom.blue = CTimeCycle::GetSkyBottomBlue();
      gColourBottom.alpha = 255;

      CSprite2d::DrawRect(CRect(0.0f, 0.0f, RsGlobal.screenWidth,
                                gHorZ + 4.0f < RsGlobal.screenWidth
                                    ? gHorZ + 4.0f
                                    : RsGlobal.screenWidth),
                          gColourBottom, gColourBottom, gColourTop, gColourTop);
    }

    gColourTop.red = CTimeCycle::GetFogRed();
    gColourTop.green = CTimeCycle::GetFogGreen();
    gColourTop.blue = CTimeCycle::GetFogBlue();
    gColourBottom.red = CTimeCycle::GetFogRed();
    gColourBottom.green = CTimeCycle::GetFogGreen();
    gColourBottom.blue = CTimeCycle::GetFogBlue();
  }

  DefinedState();

  RwCameraSetFarClipPlane(Scene.camera, CTimeCycle::GetFarClip());
  Scene.camera->fogPlane = CTimeCycle::GetFogStart();

  CMovingThings::Render_BeforeClouds();

  CClouds::Render();

  CRenderer::RenderRoads();

  CCoronas::RenderReflections();

  DefinedState();

  RwCameraSetFarClipPlane(Scene.camera, CTimeCycle::GetFarClip());
  Scene.camera->fogPlane = CTimeCycle::GetFogStart();

  RwRenderStateSetValue(rwRENDERSTATEFOGENABLE, TRUE);
  RwRenderStateSetValue(rwRENDERSTATEFOGTYPE, rwFOGTYPELINEAR);
  RwRenderStateSetValue(rwRENDERSTATEFOGCOLOR,
                        RWRGBALONG(CTimeCycle::GetFogRed(),
                                   CTimeCycle::GetFogGreen(),
                                   CTimeCycle::GetFogBlue(), 255));

  CRenderer::RenderEverythingBarRoads();
  CRenderer::RenderAlphaEdges(); // #5749: no sorted list follows here

  DefinedState();

  CWaterLevel::RenderWater();

  // the function's statics in libGTASA's DWARF: gDegreeShadowZBufferFix (1993;
  // was gBufferFixAmount, which is RenderScene's) and smallestZUnit (1994),
  // unused by mobile's code; PC reads them at 8cd4d8 and 8cd4d4
  static float gDegreeShadowZBufferFix = 2.0f;
  static float smallestZUnit = 1.0f / 16777216.0f;
  {
    float shadowZ = smallestZUnit * gDegreeShadowZBufferFix;
    float clipNearOld = RwCameraGetNearClipPlane(Scene.camera);
    float clipFarOld = RwCameraGetFarClipPlane(Scene.camera);
    float z = TheCamera.Cams[TheCamera.ActiveCam].Front.z;
    z = z > 0.0f ? 0.0f : -z;
    float n = (shadowZ + (shadowZ * 0.25f - shadowZ) * z) *
              (clipFarOld - clipNearOld);

    RwCameraSetNearClipPlane(Scene.camera, clipNearOld + n);
    RwCameraSetFarClipPlane(Scene.camera, clipFarOld + n);

    CShadows::UpdateStaticShadows();
    if (!CMirrors::bRenderingReflection)
      CShadows::RenderStaticShadows();
    if (!CMirrors::bRenderingReflection)
      CShadows::RenderStoredShadows();

    RwCameraSetNearClipPlane(Scene.camera, clipNearOld);
    RwCameraSetFarClipPlane(Scene.camera, clipFarOld);
  }

  CBirds::Render();
  CGlass::Render();
  CWaterCannons::Render();
  CSpecialFX::Render();
  CRopes::Render();
  CVehicleRecording::Render();

  if (CHeli::GetNumberOfHeliSearchLights() ||
      CTheScripts::GetNumberOfSearchLights()) {
    CHeli::Pre_SearchLightCone();
    CHeli::RenderAllHeliSearchLights();
    CTheScripts::RenderAllSearchLights();
    CHeli::Post_SearchLightCone();
  }

  CSkidmarks::Render();

  CWeaponEffects::Render();
  CPointLights::RenderFogEffect();
  CMovingThings::Render();

  g_fx.Render(TheCamera.m_pRwCamera, false);

  RwCameraEndUpdate(Scene.camera);

  RpWorldRemoveCamera(Scene.world, Scene.camera);

  Scene.camera = SaveCamera;

  return camera;
}

const char *GetLevelSplashScreen(int32 level) {
  static const char *splashScreens[4] = {nullptr, "splash1", "splash2",
                                         "splash3"};

  return splashScreens[level];
}

void LoadingScreen(const char *pMsg, const char *pMsg2,
                   const char *pSplashName) {
  if (pMsg)
    CLoadingScreen::SetLoadingBarMsg(pMsg, pMsg2);

  CLoadingScreen::NewChunkLoaded();
}

void TheGame() {
  printf("Into TheGame!!!\n");

  CTimer::Initialise();

  CGame::Initialise("DATA\\GTA.DAT");

  LoadingScreen("Starting Game", nullptr, nullptr);
}

// Render Scale (#5816): the renderers' (the ports' bawines2.cpp, the D3D9
// driver's d3d9device.c), around Idle's 3D scene
extern "C" void PortRenderScaleBeginScene(void);
extern "C" void PortRenderScaleEndScene(void);
// #6241: ReShade (embedded)'s points in the frame (docs/reshade.md): the
// renderers' (the ports' bawines2.cpp; nothing on D3D9's d3d9device.c yet)
#define PORT_EFFECTS_DEPTH 0 // the scene's depth whole, before the post effects
#define PORT_EFFECTS_RUN 1   // the scene's end, before the HUD
extern "C" void PortRenderEffects(int point);
#include "Screenshot.h" // F12's screenshots (#5829): not PC's

// New (#5781): with sa.ini's [Display] DrawBeyondFarClip (on by default) the
// scene's camera reaches just past the farthest thing drawn, when that's beyond
// the time cycle's far clip, and the fog stays linear from the fog start to the
// far clip, whole there (the drivers' _rwFogEndOverride). What the far clip
// used to cut through is drawn whole, in the fog's colour beyond it: the big
// buildings and LODs drawn out to the far clip and a little past it
// (CRenderer's SetupMapEntityVisibility: the far clip plus the model's radius,
// measured to its centre; with DrawDistanceToFog many more reach it), whose far
// part was sliced off by the far plane, showing the sky through a
// straight-edged gap that moved as the camera turned (#5781: downtown SF from
// the Doherty garage at night). PC had the cut too: its far plane is the fog's
// end. Nothing more is scanned or drawn: the render lists are built from the
// far clip as before, and the far plane goes as far as the farthest of them
// reaches (CRenderer::ms_fFarthestDrawn, their distance plus their bound
// radius; #5814: of those that rise above the camera's eye level, seen against
// the sky) and FAR_CLIP_BEYOND_FOG_MARGIN more, at most
// FAR_CLIP_BEYOND_FOG_MOST past the far clip. The effects drawn after the scene
// (coronas, particles, the water's fog, the glass, the first-person vehicle)
// keep that far plane, as they depth-test against the scene's depth: drawn with
// PC's, a lamp's corona came out tens of metres deeper than the scene had it
// and hid behind the hill or building behind its lamp. CSprite's own depth (its
// Im2D sprites' screen z) takes the same far plane
// (CSprite::ms_fDepthFarClipZ). Their fog ends at the far clip too, and the
// volumetric clouds reach only as far as it
// (CClouds::VolumetricCloudsGetMaxDistance); the motion blur and the 2D after
// them have PC's
#define FAR_CLIP_BEYOND_FOG_MARGIN 10.0f
// the map's largest bound radius is 331 m (model 4315, the seabed tile
// sbseabed_CN03, over the building pool), and an entity is drawn while its
// centre is within the far clip plus its radius, so the farthest drawn reaches
// at most twice that past it
#define FAR_CLIP_BEYOND_FOG_MOST 700.0f
extern "C" {
// the drivers' fog end when not 0 (D3D9's d3d9rendst.c and RWMBR's barstate.cpp
// read it); defined here, as the Windows exe links both drivers
RwReal _rwFogEndOverride = 0.0f;
}
int32 CRenderer::ms_nChosenDrawBeyondFarClip = -1;

bool CRenderer::GetDrawBeyondFarClip() {
  if (ms_nChosenDrawBeyondFarClip < 0) {
    char value[16];
    ms_nChosenDrawBeyondFarClip =
        CUserSettings::GetNamed("DrawBeyondFarClip", value, sizeof(value))
            ? atoi(value)
            : 1;
  }
  return ms_nChosenDrawBeyondFarClip != 0;
}

void CRenderer::BeginFarClipBeyondFog() {
  if (!GetDrawBeyondFarClip())
    return;
  float farClip = RwCameraGetFarClipPlane(Scene.camera);
  float beyond = CRenderer::ms_fFarthestDrawn - farClip;
  if (beyond <= 0.0f)
    return;
  beyond = CMaths::Min(beyond + FAR_CLIP_BEYOND_FOG_MARGIN,
                       FAR_CLIP_BEYOND_FOG_MOST);
  _rwFogEndOverride = farClip;
  RwCameraSetFarClipPlane(Scene.camera, farClip + beyond);
  CSprite::ms_fDepthFarClipZ =
      farClip + beyond; // the coronas' and the other sprites' depth
  // the drivers build the projection when the camera's update begins: again, so
  // the whole scene is drawn with this far plane
  // (CRenderer::RenderEverythingBarRoads begins it again for the LODs' z shift,
  // and a scene drawn half with one far plane and half with another doesn't
  // depth-test right: a wall drawn with one and the night windows laid over it
  // with the other)
  RwCameraEndUpdate(Scene.camera);
  RwCameraBeginUpdate(Scene.camera);
  RwRenderStateSetValue(
      rwRENDERSTATEFOGTYPE,
      rwFOGTYPELINEAR); // the drivers take the fog's planes here
}

void CRenderer::EndFarClipBeyondFog() {
  if (_rwFogEndOverride <= 0.0f)
    return;
  RwCameraSetFarClipPlane(Scene.camera, _rwFogEndOverride);
  _rwFogEndOverride = 0.0f;
  CSprite::ms_fDepthFarClipZ = 0.0f;
  RwCameraEndUpdate(Scene.camera);
  RwCameraBeginUpdate(Scene.camera);
  RwRenderStateSetValue(rwRENDERSTATEFOGTYPE, rwFOGTYPELINEAR);
}

void RenderScene() {
  bool bUnderWater = CWeather::UnderWaterness > 0.0f;

  // statics of the function in libGTASA's DWARF (3278, 3283), not of the file;
  // mobile's code doesn't use them
  static float gBufferFixAmount = 2.0f;
  static float smallestZUnit = 1.0f / 16777216.0f;

  RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
  RwRenderStateSetValue(rwRENDERSTATEZTESTENABLE, FALSE);
  RwRenderStateSetValue(rwRENDERSTATEZWRITEENABLE, FALSE);
  RwRenderStateSetValue(rwRENDERSTATEVERTEXALPHAENABLE, FALSE);

  // not PC's (stagetimes): the detailed overlay's render stages
  // (CPerfOverlay::SetStage) here and below
  CPerfOverlay::SetStage(PORT_STAGE_SKY);
  if (CMirrors::TypeOfMirror == CMirrors::MIRTYPE_NONE) {
    CMovingThings::Render_BeforeClouds();
    CClouds::Render();
  }

  RwRenderStateSetValue(rwRENDERSTATEZTESTENABLE, TRUE);
  RwRenderStateSetValue(rwRENDERSTATEZWRITEENABLE, TRUE);
  RwRenderStateSetValue(rwRENDERSTATESHADEMODE, rwSHADEMODEGOURAUD);

  DoRWRenderHorizon();

  CPerfOverlay::SetStage(PORT_STAGE_WORLD);
  CRenderer::RenderRoads();

  CCoronas::RenderReflections();

  CRenderer::RenderEverythingBarRoads();

  CPerfOverlay::SetStage(PORT_STAGE_WORLD);
  g_breakMan.Render(false);

  CPerfOverlay::SetStage(PORT_STAGE_ALPHA);
  CRenderer::RenderFadingInUnderwaterEntities();

  if (!bUnderWater) {
    CPerfOverlay::SetStage(PORT_STAGE_WATER);
    RwRenderStateSetValue(rwRENDERSTATECULLMODE, rwCULLMODECULLNONE);
    CWaterLevel::RenderWater();
    RwRenderStateSetValue(rwRENDERSTATECULLMODE, rwCULLMODECULLBACK);
  }

  CPerfOverlay::SetStage(PORT_STAGE_ALPHA);
  CRenderer::RenderFadingInEntities();

  CPerfOverlay::SetStage(PORT_STAGE_SHADOWS);
  if (!CMirrors::bRenderingReflection) {
    float zFix = smallestZUnit * gBufferFixAmount;
    float clipNearOld = RwCameraGetNearClipPlane(Scene.camera);
    float lookDownAmount = TheCamera.Cams[TheCamera.ActiveCam].Front.z;
    lookDownAmount = lookDownAmount > 0.0f ? 0.0f : -lookDownAmount;
    float n = (zFix + (zFix * 0.25f - zFix) * lookDownAmount) *
              (RwCameraGetFarClipPlane(Scene.camera) - clipNearOld);

    RwCameraEndUpdate(Scene.camera);
    RwCameraSetNearClipPlane(Scene.camera, clipNearOld + n);
    RwCameraBeginUpdate(Scene.camera);

    CShadows::UpdateStaticShadows();
    // Fix from SilentPatch (MIT, by Silent): the static and stored shadows are
    // drawn with the alpha test off. PC leaves it on, and the shadow functions
    // set its reference to 0, so a pixel needs some alpha: the light patches
    // the fires and the pickups store (SHAD_TYPE_ADDITIVE) carry their light in
    // the colour, with a brightness, the vertices' alpha, of 0, so every pixel
    // of them was thrown away and the glow on the ground never showed
    void *alphaTestFunction;
    RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &alphaTestFunction);
    RwRenderStateSetValue(rwRENDERSTATEALPHATESTFUNCTION,
                          rwALPHATESTFUNCTIONALWAYS);
    CShadows::RenderStaticShadows();
    CShadows::RenderStoredShadows();
    RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, alphaTestFunction);

    RwCameraEndUpdate(Scene.camera);
    RwCameraSetNearClipPlane(Scene.camera, clipNearOld);
    RwCameraBeginUpdate(Scene.camera);
  }

  CPerfOverlay::SetStage(PORT_STAGE_WORLD);
  g_breakMan.Render(true);

  CPlantMgr::Render();

  RwRenderStateSetValue(rwRENDERSTATECULLMODE, rwCULLMODECULLNONE);

  if (CMirrors::TypeOfMirror == CMirrors::MIRTYPE_NONE) {
    CPerfOverlay::SetStage(PORT_STAGE_SKY);
    CClouds::RenderBottomFromHeight();
    CPerfOverlay::SetStage(PORT_STAGE_EFFECTS);
    CWeather::RenderRainStreaks();
    CCoronas::RenderSunReflection();
  }

  if (bUnderWater) {
    CPerfOverlay::SetStage(PORT_STAGE_WATER);
    RwRenderStateSetValue(rwRENDERSTATECULLMODE, rwCULLMODECULLNONE);
    CWaterLevel::RenderWater();
    RwRenderStateSetValue(rwRENDERSTATECULLMODE, rwCULLMODECULLBACK);
  }

  CPerfOverlay::SetStage(PORT_STAGE_SHADOWS);
  RenderStencilShadows();
}

void RenderEffects() {
  // not PC's (stagetimes): the detailed overlay's render stages
  CPerfOverlay::SetStage(PORT_STAGE_EFFECTS);
  CBirds::Render();

  CSkidmarks::Render();

  CRopes::Render();

  CGlass::Render();

  CMovingThings::Render();

  CPerfOverlay::SetStage(PORT_STAGE_ALPHA);
  CVisibilityPlugins::RenderReallyDrawLastObjects();

  CPerfOverlay::SetStage(PORT_STAGE_EFFECTS);
  CCoronas::Render();

  g_fx.Render(TheCamera.m_pRwCamera, false);

  CWaterCannons::Render();

  CWaterLevel::RenderWaterFog();

  CClouds::MovingFogRender();
  CClouds::VolumetricCloudsRender();

  if (CHeli::GetNumberOfHeliSearchLights() ||
      CTheScripts::GetNumberOfSearchLights()) {
    CHeli::Pre_SearchLightCone();
    CHeli::RenderAllHeliSearchLights();
    CTheScripts::RenderAllSearchLights();
    CHeli::Post_SearchLightCone();
  }

  CWeaponEffects::Render();

  if (CReplay::Mode != REPLAY_MODE_PLAYBACK && !CPad::GetPad(0)->IsDisabled())
    FindPlayerPed()->DrawTriangleForMouseRecruitPed();

  CSpecialFX::Render();
  CVehicleRecording::Render();

  CPointLights::RenderFogEffect();

  CPerfOverlay::SetStage(PORT_STAGE_PEDS_VEHICLES);
  CRenderer::RenderFirstPersonVehicle();

  CPerfOverlay::SetStage(PORT_STAGE_POST);
  // #6241: the depth ReShade's effects read, before the post effects: the heat
  // haze's alpha mask clears it (CPostEffects::HeatHazeFX)
  PortRenderEffects(PORT_EFFECTS_DEPTH);
  CPostEffects::Render();
}

// the scaled sizes go through SCALE_HUD_X and SCALE_HUD_Y: written out as `h /
// 2 + 170.0f * (h / 448.0f)`, cl does each sum's fiadd after the first
// argument's push, and the macro's brackets round the product put it where the
// original has it
void Render2dStuff() {
  RwRenderStateSetValue(rwRENDERSTATEZTESTENABLE, FALSE);
  RwRenderStateSetValue(rwRENDERSTATEZWRITEENABLE, FALSE);
  RwRenderStateSetValue(rwRENDERSTATEVERTEXALPHAENABLE, TRUE);
  RwRenderStateSetValue(rwRENDERSTATESRCBLEND, rwBLENDSRCALPHA);
  RwRenderStateSetValue(rwRENDERSTATEDESTBLEND, rwBLENDINVSRCALPHA);
  RwRenderStateSetValue(rwRENDERSTATEFOGENABLE, FALSE);

  RwRenderStateSetValue(rwRENDERSTATECULLMODE, rwCULLMODECULLNONE);

  CPopCycle::Display();

  // the pickups' text (#4427, cost1): PC printed it here, so it took the font
  // settings it doesn't set itself (the edge, the drop shadow, the alpha fade,
  // the slant...) as they stand here. It's printed below now, after the HUD, so
  // it gets them as they stand here, not as the HUD's last text left them (a
  // dark, outlined, opaque price over a property for sale, from #5573 on)
  // a copy: the settings change before it's used
  // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
  const CFontDetails PickUpTextFont = CFont::GetDetails();

  // the cutscene borders: PC left them out with its Widescreen row on, whose
  // 16:9 world already looked letterboxed; the Hor+ world (#5554) keeps 4:3's
  // height, so they're always drawn
  if (TheCamera.m_WideScreenOn) {
    TheCamera.DrawBordersForWideScreen();
  }

  // unarmed with no player ped, where PC read it uninitialised
  eWeaponType weaponType = WEAPONTYPE_UNARMED;
  CPed *pPed = FindPlayerPed();
  if (pPed)
    weaponType = pPed->GetWeapon()->m_eWeaponType;

  Int16 mode = TheCamera.Cams[TheCamera.ActiveCam].Mode;
  bool bFirstPersonWeapon = false;
  if (mode == CCam::MODE_SNIPER || mode == CCam::MODE_SNIPER_RUNABOUT ||
      mode == CCam::MODE_ROCKETLAUNCHER ||
      mode == CCam::MODE_ROCKETLAUNCHER_RUNABOUT || mode == CCam::MODE_CAMERA ||
      mode == CCam::MODE_HELICANNON_1STPERSON)
    bFirstPersonWeapon = true;

  if ((weaponType == WEAPONTYPE_SNIPERRIFLE ||
       weaponType == WEAPONTYPE_ROCKET) &&
      bFirstPersonWeapon) {
    CRGBA black(0, 0, 0, 255);

    if (weaponType == WEAPONTYPE_ROCKET) {
      CSprite2d::DrawRect(CRect(0.0f, 0.0f, RsGlobal.screenWidth,
                                HUD_CENTER_Y(ROCKET_SCOPE_CLEAR_TOP)),
                          black);
      CSprite2d::DrawRect(CRect(0.0f,
                                RsGlobal.screenHeight / 2 +
                                    SCALE_HUD_Y(ROCKET_SCOPE_CLEAR_BOTTOM),
                                RsGlobal.screenWidth, RsGlobal.screenHeight),
                          black);
    } else {
      CSprite2d::DrawRect(CRect(0.0f, 0.0f, RsGlobal.screenWidth,
                                HUD_CENTER_Y(SNIPER_SCOPE_CLEAR_HALF_HEIGHT)),
                          black);
      CSprite2d::DrawRect(CRect(0.0f,
                                RsGlobal.screenHeight / 2 +
                                    SCALE_HUD_Y(SNIPER_SCOPE_CLEAR_HALF_HEIGHT),
                                RsGlobal.screenWidth, RsGlobal.screenHeight),
                          black);
    }
    CSprite2d::DrawRect(
        CRect(0.0f, 0.0f,
              RsGlobal.screenWidth / 2 - SCALE_HUD_X(SCOPE_CLEAR_HALF_WIDTH),
              RsGlobal.screenHeight),
        black);
    CSprite2d::DrawRect(
        CRect(RsGlobal.screenWidth / 2 + SCALE_HUD_X(SCOPE_CLEAR_HALF_WIDTH),
              0.0f, RsGlobal.screenWidth, RsGlobal.screenHeight),
        black);
  }

  // Widescreen (#5554): the HUD and the rest of the 2D, laid out on PC's
  // stretched 640 x 448 screen, are drawn as a 4:3 screen in the middle
  // (CSprite2d's 2D transform), as the menus are. The cutscene borders and the
  // scopes' black surround above cover the screen. Inside it, the scripts'
  // full-screen rectangles (CTheScripts::DrawScriptSpritesAndRectangles), the
  // video and lift cameras' overlays and the camera's flash
  // (CSpecialFX::Render2DFXs) still do
  // HUD Aspect and HUD Scale (CSprite2d::SetHudAnchor, CHud::Draw): the text
  // here is placed from a corner or the middle as the HUD's is; the special
  // effects stay in the plain box
  CSprite2d::BeginCentred43();

  CSprite2d::SetHudAnchor(CSprite2d::HUD_ANCHOR_LEFT,
                          CSprite2d::HUD_ANCHOR_TOP);
  CReplay::Display();

  CSprite2d::SetHudAnchor(CSprite2d::HUD_ANCHOR_CENTRE,
                          CSprite2d::HUD_ANCHOR_TOP);
  AudioEngine.DisplayRadioStationName();

  CHud::Draw();
  // not PC's: gtasamf's mods' notifications (thirdparty/gtasamf), right after
  // CHud::Draw returns: on retail PC the same call is an after-hook on it
  gtasamf_embed_after_hud_draw(RsGlobal.screenWidth, RsGlobal.screenHeight);

  CSprite2d::ClearHudAnchor();
  CSpecialFX::Render2DFXs();
  CUserDisplay::OnscnTimer.ProcessForDisplay();
  CMessages::Display(true);
  CSprite2d::SetHudAnchor(CSprite2d::HUD_ANCHOR_RIGHT,
                          CSprite2d::HUD_ANCHOR_TOP);
  CDarkel::DrawMessages();
  CSprite2d::SetHudAnchor(CSprite2d::HUD_ANCHOR_CENTRE,
                          CSprite2d::HUD_ANCHOR_MIDDLE);
  CGarages::PrintMessages();
  RenderFontBuffer();

  CSprite2d::EndCentred43();

  // the pickups' text is placed on the 3D picture, which fills the screen, so
  // it's drawn outside the transform. PC printed it first, under the rest of
  // this function's text, all drawn here at the end; it's now over that text.
  // It gets the font settings PC printed it with (above), and the settings the
  // HUD left are back for what follows
  // a copy: the settings change before it's used
  // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
  const CFontDetails HudFont = CFont::GetDetails();
  CFont::SetDetails(PickUpTextFont);
  CPickups::RenderPickUpText();
  RenderFontBuffer();
  CFont::SetDetails(HudFont);
}

void drawMenu() {
  if (FrontEndMenuManager.m_bMenuActive) {
    // Widescreen (#5554): the front end is laid out on PC's stretched 640 x 448
    // screen, and is drawn as a 4:3 screen in the middle, black at the sides
    // (CSprite2d::ScreenX; the mouse is taken back through it in
    // CMenuManager::UserInput). Its text is drawn before the transform ends, so
    // ahead of the fade
    const float scale = CDraw::GetWideScreenScale();
    if (scale > 1.0f)
      CSprite2d::DrawRect(CRect(-5.0f, -5.0f, RsGlobal.screenWidth + 5,
                                RsGlobal.screenHeight + 5),
                          CRGBA(0, 0, 0, 255));
    CSprite2d::BeginCentred43();
    FrontEndMenuManager.DrawFrontEnd();
    if (scale > 1.0f) {
      RenderFontBuffer();
      CSprite2d::EndCentred43();
      // what the menus draw past the stretched screen's edges (the map screen's
      // sea beyond its window) lands at the sides now: they're black again
      const float side = RsGlobal.screenWidth * (1.0f - 1.0f / scale) * 0.5f;
      CSprite2d::DrawRect(CRect(-5.0f, -5.0f, side, RsGlobal.screenHeight + 5),
                          CRGBA(0, 0, 0, 255));
      CSprite2d::DrawRect(CRect(RsGlobal.screenWidth - side, -5.0f,
                                RsGlobal.screenWidth + 5,
                                RsGlobal.screenHeight + 5),
                          CRGBA(0, 0, 0, 255));
    }
    // not PC's: gtasamf's notice and window (GtasamfUi.h) once the menu is
    // drawn: on retail PC an after-hook on CMenuManager::DrawFrontEnd (drawMenu
    // is inlined there). They stay in the menu's 4:3 box, which its cursor
    // can't leave (CMenuManager::UserInput); PC's menu fills the screen, as the
    // whole screen here without the box
    const int32 menuSide =
        scale > 1.0f
            ? (int32)(RsGlobal.screenWidth * (1.0f - 1.0f / scale) * 0.5f)
            : 0;
    gtasamf_embed_menu_area(menuSide, 0, RsGlobal.screenWidth - 2 * menuSide,
                            RsGlobal.screenHeight);
    gtasamf_embed_after_draw_menu(1, gGameState);
  }
}

void Render2dStuffAfterFade() {
  // Widescreen (#5554): drawn as a 4:3 screen in the middle, as Render2dStuff's
  // HUD
  CSprite2d::BeginCentred43();
  CHud::DrawAfterFade();

  CMessages::Display(false);
  RenderFontBuffer();
  CSprite2d::EndCentred43();
  CCredits::Render();
}

// libGTASA's DWARF declares MultiPlayerMapDatFiles (4739, no location), as
// Android's text does. With no parameters its DIE's place can't tell a removed
// static from a local (#3549). This exe has no table of map .dat names that an
// initialised static would leave (an uninitialised one cl drops too), so it's
// written as Android's unused local
void InitialiseGame() {

  version_number = 78;

  // Main.obj's copy of InitialiseFog (53d480) shows some code in Main.cpp
  // called it, but an empty inline's call leaves no bytes, so nothing shows
  // where: this call may not be the original's, only one that gives its copy
  CDraw::InitialiseFog();

  CGame::Initialise("DATA\\GTA.DAT");

  AudioEngine.Restart();

  if (FrontEndMenuManager.WantsToLoad) {
    FrontEndMenuManager.m_WantsToRestartGame = true;
  }
}

void DoFade() {
  if (TIMER_PAUSED)
    return;

  if (JustLoadedDontFadeInYet == true) {
    TimeStartedCountingForFade = CTimer::GetTimeInMilliseconds();
    JustLoadedDontFadeInYet = false;
  }

  if (StillToFadeOut == true) {
    if (CTimer::GetTimeInMilliseconds() - TimeStartedCountingForFade >
        TimeToStayFadedBeforeFadeOut) {
      StillToFadeOut = false;
      TheCamera.Fade(LOAD_FADE_IN_TIME, CCamera::FADE_IN);
      TheCamera.ProcessFade();
      TheCamera.ProcessMusicFade();
    } else {
      TheCamera.SetFadeColour(0, 0, 0);
      TheCamera.Fade(0.0f, CCamera::FADE_OUT);
      TheCamera.ProcessFade();
    }
  }

  if (CDraw::FadeValue != 0) {
    CRGBA FadeColour;
    Int32 FadeVal32 = CDraw::FadeValue;
    CRect ScreenRect;

    if (TheCamera.m_FadeTargetIsSplashScreen)
      FadeVal32 = 0;

    if (FadeVal32 == 0) {
      FadeColour.alpha = 0;
      FadeColour.blue = 0;
      FadeColour.green = 0;
      FadeColour.red = 0;
    } else {
      FadeColour.red = CDraw::FadeRed * FadeVal32 / FadeVal32;
      FadeColour.green = CDraw::FadeGreen * FadeVal32 / FadeVal32;
      FadeColour.blue = CDraw::FadeBlue * FadeVal32 / FadeVal32;
      FadeColour.alpha = FadeVal32 < 0 ? 0 : FadeVal32;
    }

    ScreenRect.left = -FADE_RECT_MARGIN;
    ScreenRect.right = RsGlobal.screenWidth + FADE_RECT_MARGIN;
    ScreenRect.top = -FADE_RECT_MARGIN;
    ScreenRect.bottom = RsGlobal.screenHeight + FADE_RECT_MARGIN;

    CSprite2d::DrawRect(ScreenRect, FadeColour);
  }
}

void FrontendIdle() {
  CDraw::CalculateAspectRatio();
  CTimer::Update();
  CSprite2d::SetRecipNearClip();
  CSprite2d::InitPerFrame();
  CFont::InitPerFrame();
  CPad::UpdatePads();

  if (FrontEndMenuManager.m_bWantsToOpenMenu)
    FrontEndMenuManager.m_bMenuActive = true;

  FrontEndMenuManager.Process();

  if (RsGlobal.quit)
    return;

  AudioEngine.Service();

  // F12's screenshot (#5829): with Render Scale above 1, the menu drawn at the
  // scene's size for it
  CScreenshot::BeginFrame();
  if (CScreenshot::IsSceneHeld())
    PortRenderScaleBeginScene();

  float ViewWindow = CMaths::Tan(CDraw::GetFOV() * (PI / 360.0f));
  CameraSize(Scene.camera, nullptr, ViewWindow, CDraw::GetAspectRatio());
  CVisibilityPlugins::SetRenderWareCamera(Scene.camera);
  RwCameraClear(Scene.camera, static_cast<RwRGBA *>(&gColourTop),
                rwCAMERACLEARZ);
  if (!RsCameraBeginUpdate(Scene.camera))
    return;

  DefinedState();

  drawMenu();

  SecuromStateDisplay();

  DoFade();
  Render2dStuffAfterFade();
  RenderFontBuffer();
  DoRWStuffEndOfFrame();
}

void Idle(void *param) {
  // A fix of PC's own frame pacing (#4932, GTA_FIXES: docs/decompiling.md).
  // GetCurrentTimeInMilleseconds is the time since the last CTimer::Update, not
  // a clock, so PC's test below compares it with the previous frame's length:
  // after a long frame it passes at once (the unsigned difference wraps), after
  // a short one it waits that frame's length and MIN_FRAME_TIME more. The
  // frames alternate, 1 ms and 15 ms with the frame limiter off (the follow
  // camera then jumps 6 cm back and forth each frame, as its time step goes
  // 0.05 and 0.75), 33 and 47 ms with it on (25 fps, not 30). Here there's no
  // wait: the main loop (osw.cpp's, osw_linux.cpp's WaitForFrameLimit) starts
  // the frames at the menu's frame limit on a real clock, or at once when it's
  // uncapped

  // not PC's (#6075): the performance overlay's frame starts
  CPerfOverlay::BeginFrame();

  CTimer::Update();

  CSprite2d::InitPerFrame();
  CFont::InitPerFrame();

  CPointLights::InitForFrame();

  CGame::Process();
  CPerfOverlay::Process(); // #6075: its key, after the pads' update

  AudioEngine.Service();

  SetLightsWithTimeOfDayColour(Scene.world);

  if (param == nullptr)
    return;

  // F12's screenshot (#5829): this frame's, if it was pressed since the last;
  // the help box says when one's saved
  CScreenshot::BeginFrame();
  CScreenshot::ShowSaved();

  if (!FrontEndMenuManager.m_bMenuActive &&
      TheCamera.GetScreenFadeStatus() != DARK_SCREEN) {
    RwV2d pos;
    pos.x = RsGlobal.screenWidth * 0.5f;
    pos.y = RsGlobal.screenHeight * 0.5f;
    RsMouseSetPos(&pos);

    CRenderer::ConstructRenderList();

    CRenderer::PreRender();
    CWorld::ProcessPedsAfterPreRender();

    g_realTimeShadowMan.Update();
    // #6025: Shadow Quality High's map, after the real-time shadows' cameras
    CPerfOverlay::BeginShadowMap(); // #6075: its time on the main thread
    CShadowMap::Update();
    CPerfOverlay::EndShadowMap();

    CMirrors::BeforeMainRender();

    // Render Scale (#5816, Frontend_PC.cpp's GetRenderScale): the 3D scene from
    // its clear to the motion blur at the setting's scale times the screen's
    // size, the HUD after it at the screen's (the renderers', not PC's)
    PortRenderScaleBeginScene();

    // stagetimes: the clear and the sky's polygons
    CPerfOverlay::SetStage(PORT_STAGE_SKY);
    if (CWeather::LightningFlash) {
      CTimeCycle::SetFogRed(255);
      CTimeCycle::SetFogGreen(255);
      CTimeCycle::SetFogBlue(255);
      if (!DoRWStuffStartOfFrame_Horizon(255, 255, 255, 255, 255, 255, 255))
        return;
    } else {
      if (!DoRWStuffStartOfFrame_Horizon(
              CTimeCycle::m_CurrentColours.m_nSkyTopRed,
              CTimeCycle::m_CurrentColours.m_nSkyTopGreen,
              CTimeCycle::m_CurrentColours.m_nSkyTopBlue,
              CTimeCycle::m_CurrentColours.m_nSkyBottomRed,
              CTimeCycle::m_CurrentColours.m_nSkyBottomGreen,
              CTimeCycle::m_CurrentColours.m_nSkyBottomBlue, 255))
        return;
    }

    DefinedState();

    RwCameraSetFarClipPlane(Scene.camera, CTimeCycle::GetFarClip());
    Scene.camera->fogPlane = CTimeCycle::GetFogStart();

    // #6025: the mirror's and the scene's meshes receive the shadow map
    CShadowMap::BeginReceivers();

    CMirrors::RenderMirrorBuffer();

    // #5781: the scene is drawn as far as the farthest thing in it reaches,
    // with the fog still whole at the far clip
    CRenderer::BeginFarClipBeyondFog();
    RenderScene();

    CPerfOverlay::SetStage(PORT_STAGE_PEDS_VEHICLES); // stagetimes
    CVisibilityPlugins::RenderWeaponPedsForPC();
    CVisibilityPlugins::ResetWeaponPedsForPC();
    CShadowMap::EndReceivers(); // #6025

    RenderEffects();
    // #5781: after the effects, which depth-test against the scene, so they
    // have the far plane its depth has
    CRenderer::EndFarClipBeyondFog();

    if ((TheCamera.GetBlurType() == 0 || TheCamera.GetBlurType() == 2) &&
        TheCamera.m_ScreenReductionPercentage > 0.0f)
      TheCamera.SetMotionBlurAlpha(150);

    TheCamera.RenderMotionBlur();

    // #6241: ReShade's effects, on the scene with the game's post effects and
    // motion blur, before the HUD (and before F12's held scene takes it)
    PortRenderEffects(PORT_EFFECTS_RUN);

    // #5816: the scene filtered to the screen's size, the HUD drawn over it;
    // with F12's screenshot (#5829) at Render Scale above 1, the HUD drawn into
    // the scene at its size, and the scene ended at the swap
    if (!CScreenshot::IsSceneHeld())
      PortRenderScaleEndScene();

    CPerfOverlay::SetStage(PORT_STAGE_HUD); // stagetimes
    Render2dStuff();
  } else {
    CPerfOverlay::SetStage(PORT_STAGE_HUD); // stagetimes: the menu's frame
    // F12's screenshot (#5829): with Render Scale above 1, the menu or the dark
    // screen drawn at the scene's size
    if (CScreenshot::IsSceneHeld())
      PortRenderScaleBeginScene();
    CDraw::CalculateAspectRatio();
    CameraSize(Scene.camera, nullptr,
               CMaths::Tan(CDraw::GetFOV() * (PI / 360.0f)),
               CDraw::GetAspectRatio());
    CVisibilityPlugins::SetRenderWareCamera(Scene.camera);
    RwCameraClear(Scene.camera, static_cast<RwRGBA *>(&gColourTop),
                  rwCAMERACLEARZ);
    if (!RsCameraBeginUpdate(Scene.camera))
      return;
    // A fix of PC's own (#4427, GTA_FIXES: the wiki's Fixes page). A static
    // shadow that nobody stored in a frame is freed only by RenderScene's
    // CShadows::UpdateStaticShadows, and a dark screen skips RenderScene.
    // Through an entry exit's transition, a death or a mission's fade, the last
    // area's static shadows (mostly street lights' pools, by then far from the
    // camera) kept their poly bunches. The new area's shadows, stored by the
    // first drawn frame's PreRender before RenderScene freed the old ones, were
    // refused or cut short, and a shadow cut short stays cut short while it's
    // stored in the same place. A dark frame frees them as a drawn frame does;
    // the permanent shadows that CGame::Process stored this frame stay
    if (TheCamera.GetScreenFadeStatus() == DARK_SCREEN)
      CShadows::UpdateStaticShadows();
  }

  drawMenu();

  RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
  DoFade();

  Render2dStuffAfterFade();
  CCredits::Render();

  // not PC's (#6075): the performance overlay, over everything during play
  CPerfOverlay::Draw();

  DoRWStuffEndOfFrame();
}

void DiscordPresenceProcess(); // port/linux/platform/discord_presence.cpp's:
                               // Discord Rich Presence (#5599)
void DiscordPresenceShutdown();

RsEventStatus AppEventHandler(RsEvent event, void *param) {
  switch (event) {
  case rsINITIALIZE:
    CGame::InitialiseOnceBeforeRW();
    return RsInitialize() ? rsEVENTPROCESSED : rsEVENTERROR;

  case rsCAMERASIZE: {
    float ViewWindow = CMaths::Tan(CDraw::GetFOV() * (PI / 360.0f));
    CameraSize(Scene.camera, static_cast<RwRect *>(param), ViewWindow,
               DEFAULT_ASPECTRATIO);
    return rsEVENTPROCESSED;
  }

  case rsRWINITIALIZE: {
    RwBool rt = Initialise3D(param);
    return rt ? rsEVENTPROCESSED : rsEVENTERROR;
  }

  case rsRWTERMINATE:
    Terminate3D(param);
    return rsEVENTPROCESSED;

  case rsTERMINATE:
    DiscordPresenceShutdown(); // the activity cleared from the player's Discord
                               // profile
    CGame::FinalShutdown();
    return rsEVENTPROCESSED;

  case rsPLUGINATTACH:
    return PluginAttach() ? rsEVENTPROCESSED : rsEVENTERROR;

  case rsINPUTDEVICEATTACH:
    AttachInputDevices();
    return rsEVENTPROCESSED;

  case rsIDLE:
    DiscordPresenceProcess();
    Idle(param);
    return rsEVENTPROCESSED;

  case rsFRONTENDIDLE:
    DiscordPresenceProcess();
    FrontendIdle();
    return rsEVENTPROCESSED;

  case rsACTIVATE:
    return rsEVENTPROCESSED;

  default:
    return rsEVENTNOTPROCESSED;
  }
}
