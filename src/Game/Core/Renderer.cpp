#include "Renderer.h"
#include "../Control/replay.h"
#include "../Control/tag.h"
#include "../Control/trafficlights.h"
#include "../FrontEnd/Frontend.h"
#include "../Maths/Maths.h"
#include "../ModelInfo/AtomicModelInfo.h"
#include "../ModelInfo/ModelInfo.h"
#include "../ModelInfo/TimeModelInfo.h"
#include "../ModelInfo/VehicleModelInfo.h"
#include "../Objects/CutsceneObject.h"
#include "../Objects/Object.h"
#include "../Peds/Ped.h"
#include "../Peds/PlayerPed.h"
#include "../Pipes/CarFXRenderer.h"
#include "../Pipes/MBR/CustomBuildingDNPipeline.h"
#include "../Pipes/MBR/CustomBuildingPipeline.h"
#include "../Renderer/Draw.h"
#include "../Renderer/PostEffects.h"
#include "../Renderer/Shadows.h"
#include "../Renderer/Streaming.h"
#include "../Renderer/glass.h"
#include "../Renderer/occlusion.h"
#include "../Renderer/pointlights.h"
#include "../Renderer/specialfx.h"
#include "../Renderer/worldscan.h"
#include "../Renderer/zonecull.h"
#include "../RwStuff/PipelinePlugin.h"
#include "../RwStuff/VisibilityPlugins.h"
#include "../RwStuff/lights.h"
#include "../RwStuff/setup.h"
#include "../Vehicles/Bike.h"
#include "../Vehicles/Heli.h"
#include "../Vehicles/Vehicle.h"
#include "../skeleton/skeleton.h"
#include "Camera.h"
#include "Clock.h"
#include "Entity.h"
#include "Game.h"
#include "General.h"
#include "ModelIds.h"
#include "PerfOverlay.h" // stagetimes: the render stages
#include "Physical.h"
#include "PtrList.h"
#include "Sector.h"
#include "TimeCycle.h"
#include "World.h"
#include "player.h"
#include <rpmatfx.h>
#include <rpworld.h>
#include <rwcore.h>

// Renderer.cpp.h
struct EntityInfo {
  CEntity *pEntity;
  float dist;
};

// PC_Scratch
#include "../win/osw.h"

#include "../Buildings/Building.h"
#include "Dummy.h"
#include "Pools.h"
#include "UserSettings.h"
#include <stdint.h>
#include <string.h>
// Direct3D 9's d3d9.h (the Windows SDK's; the ports' stand-in) for the second
// pass's depth test (D3DRS_ZFUNC)
#include "../RwStuff/RenderState.h"
#include <d3d9.h>
#include <stdlib.h>

// PC_Scratch holds ConstructPtrList's five lists, then the two LOD lists
#define LOD_RENDER_LIST_START 3
#define LOD_DONT_RENDER_LIST_START 1024
// PC's model fades over a fixed distance, where Android's has a setting. The
// name is ours.
#define LOD_FADE_LENGTH 20.0f
// A LOD sector's lower edge in world units. The original's line table has its
// int subtraction, conversion and multiply at one column, a macro's, with the
// `+ 100.0f` after it at a column of its own. Name ours, not the original's
// (unconfirmed).
#define LOD_SECTOR_TO_WORLD(n) (((n) - 15) * 200.0f)
// WORLD_TO_SECTOR and WORLD_TO_LOD_SECTOR, the frustum triangles' conversions,
// are in World.h. The frustum scans' points (Android has the literals): 0 is
// the camera, 1 to 4 the far plane's corners (top left, top right, bottom
// right, bottom left), 5, 6, 9 and 10 the same corners at SECTOR_SCAN_DIST, and
// 7, 8, 11 and 12 those at a fifth of the width and height (ScanWorld works
// them out, nothing reads them). frustumTri is the polygon
// CWorldScan::ScanWorld fills, given with its number of points: the camera and
// two or four corners.
#define NUM_FRUSTUM_POINTS 13 // real name unknown
// how far the sector scans reach: ScanWorld's near scan (its LOD sector scan
// covers the whole far plane), and the far clip RequestObjectsInFrustum and
// GetObjectsInFrustum set
#define SECTOR_SCAN_DIST 300.0f // real name unknown
// ConstructPtrList's lists in PC_Scratch: the sector's buildings, the repeat
// sector's objects, vehicles and peds, and the sector's dummies
#define NUM_SCAN_LISTS 5 // real name unknown
// RequestObjectsInDirection's heading conversion is Maths.h's RADTODEG:
// libGTASA's row 2467:34 puts the multiply and the divide in one column, and
// the + 180.0f at a column of its own (was `heading * 180.0f / PI`)

CVector CRenderer::ms_vecCameraPosition;
static CEntity **gpEntityList;
bool CRenderer::ms_bInTheSky;
bool CRenderer::m_loadingPriority;
float CRenderer::ms_fCameraHeading;
float CRenderer::ms_fFarClipPlane;
int32 CRenderer::ms_nNoOfVisibleEntities;
int32 CRenderer::ms_nNoOfVisibleLods;
int32 CRenderer::ms_nNoOfInVisibleEntities;
int32 CRenderer::ms_nNoOfVisibleSuperLods;
CEntity *CRenderer::ms_aVisibleEntityPtrs[MAX_VISIBLE_ENTITY_PTRS];
CEntity *CRenderer::ms_aVisibleLodPtrs[MAX_VISIBLE_LOD_PTRS];
CEntity *CRenderer::ms_aVisibleSuperLodPtrs[MAX_VISIBLE_SUPERLOD_PTRS];
CEntity *CRenderer::ms_aInVisibleEntityPtrs[MAX_INVISIBLE_ENTITY_PTRS];
int32 CRenderer::ms_nNoOfLightOnlyEntities; // #5777
CEntity *CRenderer::ms_aLightOnlyEntityPtrs[MAX_LIGHT_ONLY_ENTITY_PTRS];
CEntity *CRenderer::m_pFirstPersonVehicle;
EntityInfo *CRenderer::ms_pLodRenderList;
EntityInfo *CRenderer::ms_pLodDontRenderList;
// Set when the camera hardly moved since the last ScanWorld, and read by
// nothing here (the name is ours)
static bool gbCameraStill;
static int32 gStreamingFlags;
bool CRenderer::ms_bRenderOutsideTunnels;
bool CRenderer::ms_bRenderTunnels;
float CRenderer::ms_lodDistScale = 1.2f;
float CRenderer::ms_lowLodDistScale = 1.0f;
float CRenderer::ms_fSectorScanDist = SECTOR_SCAN_DIST;
float CRenderer::ms_fFogDrawDist = 0.0f;
float CRenderer::ms_fFogPixelScale = 0.0f;
float CRenderer::ms_fIplLoadMargin = 0.0f;
// the low LOD scale's range, as heights and a scale, which aren't folded so are
// variables
static float gfLowLodScaleMinHeight = 80.0f;
static float gfLowLodScaleMaxHeight = 250.0f;
static float gfLowLodScaleMax = 2.2f;
static float gfLodZShift = -100.0f;
// a const in .rdata, as 1.0f minus it isn't folded (the DWARF's name,
// Renderer.cpp:1018)
static const float TEST_BASE_LIGHTING_VAL = 0.05f;

// The float literals left bare in this file are tuning (forces, speeds,
// distances, times, scales) and arithmetic, most used once with no meaning
// beyond it. Android's Renderer.cpp has 45 of their 48 values as literals too,
// and no name is known for them, so they stay numbers (#4452).

void CRenderer::Init() {}

void CRenderer::Shutdown() {}

// #5729 (#5705): the Draw Distance setting (ms_lodDistScale) goes to 4.0, where
// PC's menu stopped at 1.8, and sa.ini's [Display] DrawDistanceToFog has the
// map drawn to the far clip, so it appears hidden in the fog. Read once, and
// set by Display > Graphics' Draw Into Fog row (#5783), which takes effect at
// the next frame (SetupDrawDistances reads it)
#define PC_LOD_DIST_SCALE_MAX                                                  \
  1.8f // the most PC's menu set (Frontend.h's LOD_PC_MAX)
// the most SetupDrawDistances loads the map's IPLs further out than PC: the far
// clip is at most 1500 m (CTimeCycle), and an IPL loads within 200-350 m of its
// entities' bounds, plus 1200 m covers it
#define IPL_LOAD_MARGIN_MAX 1200.0f
// where a procedural object has faded in, with DrawDistanceToFog:
// PC_PlantsMgr.h's PLANTMGR_LOCTRI_RANGE (100 m, where they're made) less
// LOD_FADE_LENGTH and a margin for the triangle's size
#define PROC_OBJECT_FADE_DIST 70.0f
int32 CRenderer::ms_nChosenDrawToFog = -1;

bool CRenderer::GetDrawToFog() {
  if (ms_nChosenDrawToFog < 0) {
    // CUserSettings::GetNamed checks the value (UserSettings.cpp's
    // ms_aNamedKeys) and says on stderr when it can't take one
    char value[16];
    ms_nChosenDrawToFog =
        CUserSettings::GetNamed("DrawDistanceToFog", value, sizeof(value))
            ? atoi(value)
            : 0; // #6026: the Medium preset's, PC's (1 before)
  }
  return ms_nChosenDrawToFog != 0;
}

// new (#5783): Display > Graphics' Draw Into Fog row, and its Restore Defaults
// (on); kept in sa.ini
void CRenderer::SetDrawToFog(bool on) {
  ms_nChosenDrawToFog = on ? 1 : 0;
  CUserSettings::SetNamed("DrawDistanceToFog", on ? "1" : "0");
}

// New (#5777): the map's lights had ranges of their own that the Draw Distance
// setting never touched (PC's too): a street lamp's or a neon's corona its
// model's (the 2d effect's far clip: 100 m for the street lamps, 30-300 m for
// most others, 800-900 m for lights on buildings, lit at night; faded in from
// there to half of it, CCoronas::Render), a traffic light's
// TRAFFIC_LIGHT_CORONA_RANGE (50 m), and their pools of light on the ground
// STATIC_SHADOW_DEFAULT_DRAW_DIST (40 m). (What really hid the lights near the
// camera was the corona pool, full at night: Coronas.h's MAX_NUM_CORONAS.) PC's
// menu stopped at 1.8, where the lamps themselves were drawn out to a few
// hundred metres, so the lights came on close by, along a street lit up to
// there and dark past it; at 4.0
// (#5729) the street is drawn far further, and the lights' edge looked like
// them popping in close to the camera. Above PC's 1.8 every such range is
// scaled by the setting over 1.8 (2.2 at 4.0), as SetupDrawDistances scales the
// near scan, so they reach as far past the lamps' own range as at 1.8; at 1.8
// and below they're PC's. What's lit further out stays in the fog: a corona
// this scales dims with it (GetFogVisibility, CCoronas::Render), so it doesn't
// shine through what hides its lamp. The vehicles' lights already had the
// setting in their ranges on PC (150 m times TheCamera.LODDistMultiplier), as
// did the traffic lights' lit lenses (CBrightLights), so they're as they were
float CRenderer::GetLightRangeScale() {
  return CMaths::Max(1.0f, ms_lodDistScale / PC_LOD_DIST_SCALE_MAX);
}

// New (#5777): how much of a thing at this distance from the camera the time
// cycle's fog leaves to be seen, from 1 nearer than its fog start to 0 at the
// far clip: the fog is linear between them over the camera's depth
// (RenderScene: the camera's fogPlane to farPlane, which the renderers' table
// fog takes per pixel)
float CRenderer::GetFogVisibility(float dist) {
  float fogStart = CMaths::Max(0.0f, CTimeCycle::GetFogStart());
  float farClip = CTimeCycle::GetFarClip();
  if (dist <= fogStart || farClip <= fogStart)
    return 1.0f;
  return CMaths::Max(0.0f, (farClip - dist) / (farClip - fogStart));
}

// New (#5729): the distances ConstructRenderList draws to, from the Draw
// Distance setting and the far clip.
// - ms_fSectorScanDist, how far ScanWorld's near scan reaches (the map's
// ordinary sectors: everything but the big
//   buildings and LODs, whose own scan reaches the far clip). PC's was always
//   SECTOR_SCAN_DIST, 300 m, so whatever had a longer draw range (a model's own
//   times the setting) faded out at 300 m: at PC's 1.8 that's anything whose
//   own range is over 167 m. Above 1.8 the scan reaches 300 m times the setting
//   / 1.8, so that cut comes at the same models' ranges as at 1.8 (667 m
//   at 4.0), and never past the far clip, beyond which nothing is drawn.
// - ms_fFogDrawDist, with DrawDistanceToFog: the far clip, as far as
// GetFogDrawDistance draws anything; 0 without.
//   The fog is linear from CTimeCycle's fog start to the far clip (RenderScene:
//   the camera's fogPlane to farPlane), so at the far clip it is whole. The fog
//   and the far clip themselves stay PC's.
// At 1.8 and below and without DrawDistanceToFog, both are PC's: 300 m and
// nothing. New (#5729): how far DrawDistanceToFog draws an entity of the map,
// at least (0 when it's off). The time cycle's fog is linear from its fog start
// to the far clip (RenderScene: the camera's fogPlane to farPlane), whole at
// the far clip, so an entity that starts to draw there appears hidden. Drawing
// everything out that far cost a lot over a city (an LS flight at 2560x1440 on
// an RX 5700 XT: 938 entities drawn against PC's 190, 80 fps against 268),
// mostly small things hardly to be seen. So an entity is drawn out to where
// it's FOG_DRAW_MIN_PIXELS on screen less what the fog takes of it (its radius
// in pixels times the fog's 1 - fraction there), or to the far clip if nearer:
// past that point it would appear as a speck in the haze. A detailed model in
// place of its LOD (a swap, not an appearance) goes to
// FOG_DRAW_MIN_PIXELS_DETAIL. Over the same flight: 476 entities, 127 fps
// #5782: FOG_DRAW_MIN_PIXELS is sa.ini's [Display] FogDrawPixels
// (FOG_DRAW_PIXELS_DEFAULT; #5729's was 4): a lower one starts to draw things
// deeper in the fog, where it hides more of them (GetFogDrawPixels has the
// numbers)
#define FOG_DRAW_MIN_PIXELS_DETAIL 16.0f
float CRenderer::GetFogDrawDistance(CEntity *pEntity, float boundRadius) {
  if (ms_fFogDrawDist <= 0.0f)
    return 0.0f;
  float pixels =
      pEntity->GetLod() ? FOG_DRAW_MIN_PIXELS_DETAIL : ms_fFogDrawPixels;
  float farClip = ms_fFogDrawDist;
  if (pixels <= 0.0f) // #5782: FogDrawPixels 0, everything out to the far clip
    return farClip;
  float rk = boundRadius * ms_fFogPixelScale;
  float fogStart = CMaths::Max(0.0f, CTimeCycle::GetFogStart());
  // rk / d pixels at d; with the fog, rk / d * (farClip - d) / (farClip -
  // fogStart) past the fog's start
  float dist = rk / pixels;
  if (dist > fogStart && farClip > fogStart)
    dist = rk * farClip / (rk + pixels * (farClip - fogStart));
  return CMaths::Min(dist, farClip);
}

// New (#5729): a map entity's draw range with DrawDistanceToFog, from PC's
// (lodDist: the model's own times the Draw Distance setting, as
// SetupMapEntityVisibility and CVisibilityPlugins::CalculateFadingAtomicAlpha
// have it). Both use it, so an entity fades over the LOD_FADE_LENGTH before the
// range it's drawn to (#5734: the fade took PC's range, so past it the alpha
// went below 0 and wrapped round in the material's 8 bits; see
// CalculateFadingAtomicAlpha)
float CRenderer::GetMapEntityDrawDistance(CEntity *pEntity,
                                          CBaseModelInfo *pModelInfo,
                                          float lodDist) {
  // #5729: with sa.ini's DrawDistanceToFog it starts to draw hidden in the fog
  // instead of popping in in plain view (GetFogDrawDistance, 0 when it's off:
  // PC's draw range, the model's own times the Draw Distance setting)
  float fogDist =
      GetFogDrawDistance(pEntity, pModelInfo->GetColModel().GetBoundRadius());
  if (lodDist < fogDist)
    lodDist = fogDist;
  // #5729: but a procedural object (procobj.dat's bushes, grass, flowers,
  // rubble) only exists within the plant manager's 100 m of the camera
  // (PLANTMGR_LOCTRI_RANGE, where ProcObjectMan_c makes it), so it can't be
  // drawn out in the fog: drawn from the moment it's made, it popped in at
  // about 100 m. With DrawDistanceToFog it fades in instead, over the last
  // LOD_FADE_LENGTH before the edge (PC's range there, 59 m x 1.8, was past the
  // edge too: a pop)
  if (pEntity->m_nFlags.bIsProcObject && ms_fFogDrawDist > 0.0f)
    lodDist = CMaths::Min(lodDist, PROC_OBJECT_FADE_DIST);
  return lodDist;
}

// New (#5782): what's drawn at the fog's edge with DrawDistanceToFog (#5729)
// looked like it popped in: each thing faded over PC's fixed LOD_FADE_LENGTH
// (20 m) before the range it's drawn to, crossed in a split second at speed or
// far out, so it appeared as a faint speck or silhouette. Three sa.ini settings
// ([Display], on by default) soften it:
// - FogFadeInMs: an entity of the map fades in over this many milliseconds of
// the game clock the first time it's
//   drawn after being out of its range or with its model not loaded
//   (UpdateEntityFadeIn), whatever DrawDistanceToFog is; 0 is PC's: no fade in
//   time but the model's own (IncreaseAlpha's, a newly loaded model's, 0.64 s)
// - FogFadePercent: with DrawDistanceToFog, an entity fades out over this
// percentage of its draw range instead of
//   LOD_FADE_LENGTH, ending where it ends (GetMapEntityFadeLength); 0 is PC's
//   20 m
// - FogDrawPixels: with DrawDistanceToFog, how many pixels a thing is on screen
// less what the fog takes of it at the
//   point it starts to be drawn (GetFogDrawDistance)
#define FOG_FADE_IN_MS_DEFAULT 500
#define FOG_FADE_IN_MS_MAX 5000
#define FOG_FADE_PERCENT_DEFAULT 10
#define FOG_FADE_PERCENT_MAX 50
// #5729's 4 pixels drew 476 entities over the LS flight. The LS flight at
// 2560x1440 on an RX 5700 XT (vkft1's route, the user's settings), its first 4
// minutes, fps by FogDrawPixels (journal 2026-12-22-fog1):
// FOG_DRAW_PIXELS_MEASURED
#define FOG_DRAW_PIXELS_DEFAULT 3
#define FOG_DRAW_PIXELS_MAX 16
int32 CRenderer::ms_nChosenFogFadeInMs = -1;
int32 CRenderer::ms_nChosenFogFadePercent = -1;
int32 CRenderer::ms_nChosenFogDrawPixels = -1;

// a NUMBER setting of UserSettings.cpp's ms_aNamedKeys, read once (it checks
// the range and says on stderr when it can't take one)
int32 CRenderer::GetFogSetting(int32 &chosen, const char *name, int32 byDefault,
                               int32 highest) {
  if (chosen < 0) {
    char value[16];
    chosen = CUserSettings::GetNamed(name, value, sizeof(value)) ? atoi(value)
                                                                 : byDefault;
    chosen = CMaths::Min(CMaths::Max(chosen, (int32)0), highest);
  }
  return chosen;
}

float CRenderer::ms_fFogDrawPixels = FOG_DRAW_PIXELS_DEFAULT;
float CRenderer::ms_fFarthestDrawn;

// New (#5781): how far from the camera the farthest map entity drawn this frame
// reaches: its distance plus its bound radius, the furthest any of it can be.
// Main.cpp's BeginFarClipBeyondFog takes the camera's far plane just past it,
// so what crosses the far clip is drawn whole, and no further
void CRenderer::NoteFarthestDrawn(CEntity *pEntity,
                                  CBaseModelInfo *pModelInfo) {
  // not what's under the water (the seabed's tiles, the largest models there
  // are, 331 m across): the water hides where the far clip cuts it
  if (pEntity->m_nFlags.bUnderwater)
    return;
  float reach = (pEntity->GetPosition() - ms_vecCameraPosition).Magnitude() +
                pModelInfo->GetColModel().GetBoundRadius();
  if (reach <= ms_fFarthestDrawn || reach <= ms_fFarClipPlane)
    return;
  // #5814: nor what stays below the camera's eye level. The cut #5781 mends is
  // a gap in something seen against the sky, a tower's far part sliced off,
  // which only what rises above the horizon can show. Seen from above, the far
  // clip cuts the ground in one line, as on PC; drawn whole, the bay's and the
  // far shore's LOD tiles came out as flat fog-coloured shapes with the map's
  // straight block edges, over the water and the sky's bottom (another colour),
  // out to some 1300 m from a San Francisco roof at 235 m at dawn: PC's height
  // LOD scale (ms_lowLodDistScale) draws big LODs well past the far clip plus
  // their radius, and its far plane hid them
  const CBox &box = pModelInfo->GetColModel().GetBoundBox();
  float top = 0.0f;
  for (int32 i = 0; i < 8; i++) {
    CVector corner((i & 1) ? box.m_vecMax.x : box.m_vecMin.x,
                   (i & 2) ? box.m_vecMax.y : box.m_vecMin.y,
                   (i & 4) ? box.m_vecMax.z : box.m_vecMin.z);
    CVector world;
    pEntity->TransformIntoWorldSpace(world, corner);
    if (i == 0 || world.z > top)
      top = world.z;
  }
  if (top > ms_vecCameraPosition.z)
    ms_fFarthestDrawn = reach;
}

// New (#5782): the fade length an entity of the map fades out over before its
// draw range ends (lodDist, as GetMapEntityDrawDistance gives it; fadeDist,
// PC's: LOD_FADE_LENGTH, or longer for a model with a long range of its own).
// SetupMapEntityVisibility and CVisibilityPlugins::CalculateFadingAtomicAlpha
// both take it, so the alpha never goes below 0 (#5734). With
// DrawDistanceToFog, FogFadePercent of the range, if longer: the fade still
// ends where the entity stops being drawn, LOD_FADE_LENGTH past lodDist, so
// nothing is drawn further out, and it starts further in
float CRenderer::GetMapEntityFadeLength(float lodDist, float fadeDist) {
  if (ms_fFogDrawDist <= 0.0f)
    return fadeDist;
  float percent =
      (float)GetFogSetting(ms_nChosenFogFadePercent, "FogFadePercent",
                           FOG_FADE_PERCENT_DEFAULT, FOG_FADE_PERCENT_MAX);
  return CMaths::Max(fadeDist, lodDist * percent / 100.0f);
}

// New (#5782): FogFadeInMs's state, one for each slot of the building and
// object pools (the map's entities: what SetupMapEntityVisibility draws). Peds
// and vehicles have none. An entity fades in when it's drawn after it was last
// seen out of its range, or with its model not loaded, within
// FOG_FADE_IN_RECENT_MS: so whatever comes into range or streams in late fades
// in, and what was in range all along doesn't, when the camera turns to it,
// when it comes out from behind something that hid it, or after a cut or a
// teleport, where everything is new and nothing was seen out of range just
// before (fading the whole view in there looked like the game catching up; a
// cut shows the new view at once, and only what streams in after it fades in).
// A cut is the camera moving more than FOG_FADE_IN_CUT_DIST in a frame: what
// was seen out of range before it doesn't count, as from the new place it's
// somewhere else in its range (a cutscene's cut 200 m on would fade in
// everything the last view had out of range). A slot taken by a new entity (the
// pool's reference count changed) starts over, and a new entity fades in as one
// not loaded did: what a map section (IPL) brings in when it loads late,
// already in range, and what a script makes in view; not for
// FOG_FADE_IN_RECENT_MS after a cut, where they're all new. An object made from
// a map dummy isn't new: it takes the dummy's state (TakeEntityFadeIn, #5794),
// as the dummy was drawn in its place. The map's dummies have state too
#define FOG_FADE_IN_RECENT_MS 1000
#define FOG_FADE_IN_CUT_DIST 25.0f
// not drawn for at most this long, a fade goes on where it was (an entity right
// at its range's edge, drawn one frame and not the next, doesn't start again)
#define FOG_FADE_IN_GAP_MS 100
struct CRenderer::EntityFadeIn {
  uint32 drawnFrame; // CTimer::m_FrameCounter when last drawn: alpha is that
                     // frame's
  uint32 drawnTime;  // the game clock then
  uint32 outTime;    // the game clock when last seen out of range or not loaded
  uint32 outFrame;   // CTimer::m_FrameCounter then
  uint32 startTime;  // the game clock when the fade began
  uint8 reference;   // the pool slot's reference count when this was set
  uint8 alpha;
  bool bDrawn, bOut, bFading;
};
CRenderer::EntityFadeIn *CRenderer::ms_pBuildingFadeIns;
CRenderer::EntityFadeIn *CRenderer::ms_pObjectFadeIns;
// #5794: the map's dummies are drawn too, and swap with objects
CRenderer::EntityFadeIn *CRenderer::ms_pDummyFadeIns;
// the last cut's frame (CTimer::m_FrameCounter), and the game clock then
uint32 CRenderer::ms_nFadeInCutFrame;
uint32 CRenderer::ms_nFadeInCutTime;

// a cut this frame (SetupDrawDistances, before the scans)?
void CRenderer::CheckFadeInCut() {
  static CVector lastPosition;
  static bool bHasLast;
  if (!bHasLast || (TheCamera.GetPosition() - lastPosition).MagnitudeSqr() >
                       FOG_FADE_IN_CUT_DIST * FOG_FADE_IN_CUT_DIST) {
    ms_nFadeInCutFrame = CTimer::m_FrameCounter;
    ms_nFadeInCutTime = CTimer::GetTimeInMilliseconds();
  }
  lastPosition = TheCamera.GetPosition();
  bHasLast = true;
}

CRenderer::EntityFadeIn *CRenderer::FindEntityFadeIn(CEntity *pEntity) {
  if (GetFogSetting(ms_nChosenFogFadeInMs, "FogFadeInMs",
                    FOG_FADE_IN_MS_DEFAULT, FOG_FADE_IN_MS_MAX) == 0)
    return nullptr;
  EntityFadeIn *pFadeIn;
  int32 index, reference;
  if (pEntity->GetIsTypeBuilding()) {
    CBuildingPool &pool = CPools::GetBuildingPool();
    if (!pool.IsValidPtr(AsBuilding(pEntity)))
      return nullptr;
    if (ms_pBuildingFadeIns == nullptr)
      ms_pBuildingFadeIns = new EntityFadeIn[pool.GetSize()]();
    index = pool.GetJustIndex(AsBuilding(pEntity));
    reference = pool.GetReference(index);
    pFadeIn = &ms_pBuildingFadeIns[index];
  } else if (pEntity->GetIsTypeObject()) {
    CObjectPool &pool = CPools::GetObjectPool();
    if (!pool.IsValidPtr(AsObject(pEntity)))
      return nullptr;
    if (ms_pObjectFadeIns == nullptr)
      ms_pObjectFadeIns = new EntityFadeIn[pool.GetSize()]();
    index = pool.GetJustIndex(AsObject(pEntity));
    reference = pool.GetReference(index);
    pFadeIn = &ms_pObjectFadeIns[index];
  } else if (pEntity->GetIsTypeDummy()) {
    CDummyPool &pool = CPools::GetDummyPool();
    if (!pool.IsValidPtr(static_cast<CDummy *>(pEntity)))
      return nullptr;
    if (ms_pDummyFadeIns == nullptr)
      ms_pDummyFadeIns = new EntityFadeIn[pool.GetSize()]();
    index = pool.GetJustIndex(static_cast<CDummy *>(pEntity));
    reference = pool.GetReference(index);
    pFadeIn = &ms_pDummyFadeIns[index];
  } else
    return nullptr;
  if (pFadeIn->reference != reference) {
    memset(pFadeIn, 0, sizeof(*pFadeIn));
    pFadeIn->reference = (uint8)reference;
    // a new entity, not just after a cut: as one not loaded
    int32 sinceCut = CTimer::GetTimeSince(ms_nFadeInCutTime);
    if (sinceCut < 0 || sinceCut > FOG_FADE_IN_RECENT_MS) {
      pFadeIn->outTime = CTimer::GetTimeInMilliseconds();
      pFadeIn->outFrame = CTimer::m_FrameCounter;
      pFadeIn->bOut = true;
    }
  }
  return pFadeIn;
}

// New (#5794): one entity takes another's place, the same thing at the same
// spot: CPopulation's swaps of a map dummy for the object made from it as the
// player comes within reach (street lamps, traffic lights, bins, benches) and
// back again as they leave. The new one takes the old one's fade in: drawn just
// now, it goes on being drawn as it was (no fade in if the old one was whole,
// the rest of its fade if it was fading in), and not drawn, it has the old
// one's last sightings, so it fades in if that came into range. #5782 had the
// new object fade in from nothing as a new entity, while the dummy that was
// drawn there went away: a traffic light vanished, then faded back in
void CRenderer::TakeEntityFadeIn(CEntity *pFrom, CEntity *pTo) {
  EntityFadeIn *pFrom_ = FindEntityFadeIn(pFrom);
  EntityFadeIn *pTo_ = FindEntityFadeIn(pTo);
  if (pFrom_ == nullptr || pTo_ == nullptr)
    return;
  uint8 reference = pTo_->reference;
  *pTo_ = *pFrom_;
  pTo_->reference = reference;
}

// New (#5782): SetupMapEntityVisibility found the entity out of its range, or
// its model not loaded
void CRenderer::MarkEntityOutOfRange(CEntity *pEntity) {
  EntityFadeIn *pFadeIn = FindEntityFadeIn(pEntity);
  if (pFadeIn == nullptr)
    return;
  pFadeIn->outTime = CTimer::GetTimeInMilliseconds();
  pFadeIn->outFrame = CTimer::m_FrameCounter;
  pFadeIn->bOut = true;
}

// New (#5782): SetupMapEntityVisibility draws the entity this frame: its fade
// in's alpha, MI_ALPHA_OPAQUE once done. It goes through PC's own fade, the one
// a newly loaded model has (the model's alpha, CBaseModelInfo::IncreaseAlpha):
// an entity less than opaque is drawn in the sorted list (bDistanceFade) at
// CalculateFadingAtomicAlpha's alpha times this, and isn't counted as drawn in
// its LOD's place, so the LOD stays drawn, opaque, behind it until it's whole
int32 CRenderer::UpdateEntityFadeIn(CEntity *pEntity) {
  EntityFadeIn *pFadeIn = FindEntityFadeIn(pEntity);
  if (pFadeIn == nullptr)
    return MI_ALPHA_OPAQUE;
  if (pFadeIn->bDrawn && pFadeIn->drawnFrame == CTimer::m_FrameCounter)
    return pFadeIn->alpha;
  uint32 now = CTimer::GetTimeInMilliseconds();
  // the times are the game clock's, which a replay's start takes back: a time
  // ahead of it is none
  int32 sinceDrawn =
      pFadeIn->bDrawn ? CTimer::GetTimeSince(pFadeIn->drawnTime) : -1;
  int32 sinceOut = pFadeIn->bOut ? CTimer::GetTimeSince(pFadeIn->outTime) : -1;
  bool bDrawnJustNow = sinceDrawn >= 0 && sinceDrawn <= FOG_FADE_IN_GAP_MS;
  // seen out of range since it was last drawn, in the last
  // FOG_FADE_IN_RECENT_MS, and not before a cut
  bool bOutJustNow =
      sinceOut >= 0 && sinceOut <= FOG_FADE_IN_RECENT_MS &&
      (!pFadeIn->bDrawn ||
       CTimer::GetTimeDifference(pFadeIn->outTime, pFadeIn->drawnTime) >= 0) &&
      (int32)(pFadeIn->outFrame - ms_nFadeInCutFrame) >= 0;
  if (!bDrawnJustNow) {
    pFadeIn->bFading = bOutJustNow;
    pFadeIn->startTime = now;
  }
  int32 alpha = MI_ALPHA_OPAQUE;
  if (pFadeIn->bFading) {
    int32 length = GetFogSetting(ms_nChosenFogFadeInMs, "FogFadeInMs",
                                 FOG_FADE_IN_MS_DEFAULT, FOG_FADE_IN_MS_MAX);
    int32 since = CTimer::GetTimeSince(pFadeIn->startTime);
    if (since < 0 || since >= length)
      pFadeIn->bFading = false;
    else
      alpha = since * MI_ALPHA_OPAQUE / length;
  }
  pFadeIn->drawnFrame = CTimer::m_FrameCounter;
  pFadeIn->drawnTime = now;
  pFadeIn->bDrawn = true;
  pFadeIn->alpha = (uint8)alpha;
  return alpha;
}

// New (#5782): the fade in's alpha UpdateEntityFadeIn gave the entity this
// frame; MI_ALPHA_OPAQUE when it has none
int32 CRenderer::GetEntityFadeInAlpha(CEntity *pEntity) {
  EntityFadeIn *pFadeIn = FindEntityFadeIn(pEntity);
  if (pFadeIn == nullptr || !pFadeIn->bDrawn ||
      pFadeIn->drawnFrame != CTimer::m_FrameCounter)
    return MI_ALPHA_OPAQUE;
  return pFadeIn->alpha;
}

// New (#5782): where PC tests a model's alpha to see whether the entity is
// drawn whole (its LOD then isn't), the fade in's alpha too
bool CRenderer::IsMapEntityOpaque(CEntity *pEntity,
                                  CBaseModelInfo *pModelInfo) {
  return pModelInfo->GetAlpha() == MI_ALPHA_OPAQUE &&
         GetEntityFadeInAlpha(pEntity) == MI_ALPHA_OPAQUE;
}

void CRenderer::SetupDrawDistances() {
  ms_fFogDrawDist = GetDrawToFog() ? ms_fFarClipPlane : 0.0f;
  CheckFadeInCut();
  ms_fFogDrawPixels =
      (float)GetFogSetting(ms_nChosenFogDrawPixels, "FogDrawPixels",
                           FOG_DRAW_PIXELS_DEFAULT, FOG_DRAW_PIXELS_MAX);
  // pixels on screen per metre of radius at a metre away: half the screen's
  // height over tan(half the vertical FOV; CDraw's is the horizontal one at
  // 4:3)
  ms_fFogPixelScale = RsGlobal.screenHeight * 0.5f /
                      CMaths::Tan(DEGTORAD(CDraw::GetFOV() * 0.5f) * 0.75f);

  float scan = SECTOR_SCAN_DIST;
  if (ms_lodDistScale > PC_LOD_DIST_SCALE_MAX)
    scan *= ms_lodDistScale / PC_LOD_DIST_SCALE_MAX;
  scan = CMaths::Max(scan, ms_fFogDrawDist);
  ms_fSectorScanDist =
      CMaths::Min(scan, CMaths::Max(SECTOR_SCAN_DIST, ms_fFarClipPlane));

  // - ms_fIplLoadMargin: how much further out than PC the map's streamed IPLs
  // load (CIplStore::SetIplsRequired), as
  //   far as the scans now reach past PC's 300 m, at most IPL_LOAD_MARGIN_MAX;
  //   on the main map only (an interior's own IPLs load as on PC)
  float reach =
      CMaths::Max(ms_fSectorScanDist, ms_fFogDrawDist) - SECTOR_SCAN_DIST;
  ms_fIplLoadMargin =
      CGame::currArea == AREA_MAIN_MAP
          ? CMaths::Min(CMaths::Max(reach, 0.0f), IPL_LOAD_MARGIN_MAX)
          : 0.0f;
}

void CRenderer::ConstructRenderList() {
  Int32 TunnelAttrFlags =
      CCullZones::FindTunnelAttributesForCoors(TheCamera.GetPosition());

  ms_bRenderTunnels =
      (TunnelAttrFlags & (ATTRZONE_TUNNEL | ATTRZONE_TUNNELTRANSITION)) != 0;
  ms_bRenderOutsideTunnels = (TunnelAttrFlags & ATTRZONE_TUNNELTRANSITION) ||
                             !(TunnelAttrFlags & ATTRZONE_TUNNEL);

  ms_lowLodDistScale = 1.0f;
  ms_bInTheSky = false;

  // Fix from SilentPatch (MIT, by Silent): with a remote-controlled vehicle
  // (Supply Lines' plane, the RC cars) the camera follows it, not CJ, but the
  // main map test for the camera height's LOD distance scale and the in-the-sky
  // test were CJ's: CJ's area and height, and FindPlayerVehicle without the
  // remote vehicle. With CJ outside the main map the scale stayed 1, so LODs
  // were drawn from too near; the remote vehicle is taken in his place
  CEntity *pPlayer = FindPlayerPed();
  if (CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle)
    pPlayer = CWorld::Players[CWorld::PlayerInFocus].pRemoteVehicle;
  if (pPlayer && pPlayer->GetAreaCode() == AREA_MAIN_MAP) {
    float groundHeight = TheCamera.CalculateGroundHeight(0);
    float buildingHeight = TheCamera.CalculateGroundHeight(2);
    if (pPlayer->GetPosition().z - groundHeight > 50.0f &&
        pPlayer->GetPosition().z - buildingHeight > 10.0f &&
        FindPlayerVehicle(-1, true))
      ms_bInTheSky = true;

    float height = TheCamera.GetPosition().z;

    if (height > gfLowLodScaleMinHeight) {
      float ratio = (height - gfLowLodScaleMinHeight) /
                    (gfLowLodScaleMaxHeight - gfLowLodScaleMinHeight);
      if (ratio > 1.0f)
        ratio = 1.0f;

      ms_lowLodDistScale = ratio * (gfLowLodScaleMax - 1.0f) + 1.0f;
    }
  }

  ms_lowLodDistScale = CTimeCycle::GetLODMultiplier() * ms_lowLodDistScale;

  CMirrors::BeforeConstructRenderList();

  COcclusion::ProcessBeforeRendering();

  ms_nNoOfVisibleEntities = 0;
  ms_nNoOfVisibleLods = 0;
  ms_nNoOfInVisibleEntities = 0;
  ms_nNoOfLightOnlyEntities = 0; // #5777

  ms_vecCameraPosition = TheCamera.GetPosition();
  ms_fCameraHeading = TheCamera.GetHeading();
  ms_fFarClipPlane =
      RwCameraGetFarClipPlane(static_cast<RwCamera *>(TheCamera));

  SetupDrawDistances();
  ms_fFarthestDrawn = 0.0f; // #5781

  ResetLodRenderLists();

  RequestModelsAhead();

  ScanWorld();

  ProcessLodRenderLists();

  CStreaming::StartRenderEntities();
}

void CRenderer::PreRender() {
  for (int32 i = 0; i < ms_nNoOfVisibleLods; i++)
    ms_aVisibleLodPtrs[i]->PreRender();

  for (int32 i = 0; i < ms_nNoOfVisibleEntities; i++)
    ms_aVisibleEntityPtrs[i]->PreRender();

  for (int32 i = 0; i < ms_nNoOfVisibleSuperLods; i++)
    ms_aVisibleSuperLodPtrs[i]->PreRender();

  for (int32 i = 0; i < ms_nNoOfInVisibleEntities; i++)
    ms_aInVisibleEntityPtrs[i]->PreRender();

  // #5777: the traffic lights past their poles' draw range show only their
  // lights (AddLightOnlyEntity)
  for (int32 i = 0; i < ms_nNoOfLightOnlyEntities; i++)
    CTrafficLights::DisplayActualLight(ms_aLightOnlyEntityPtrs[i]);

  CLink<CVisibilityPlugins::AlphaObjectInfo> *pLink;

  for (pLink = CVisibilityPlugins::GetAlphaList().GetFirst()->GetNext();
       pLink != CVisibilityPlugins::GetAlphaList().GetLast();
       pLink = pLink->GetNext()) {
    if (pLink->item.RenderFn == CVisibilityPlugins::RenderEntity) {
      static_cast<CEntity *>(pLink->item.pObj)->m_nFlags.bOffscreen = false;
      static_cast<CEntity *>(pLink->item.pObj)->PreRender();
    }
  }

  for (pLink =
           CVisibilityPlugins::GetAlphaUnderwaterList().GetFirst()->GetNext();
       pLink != CVisibilityPlugins::GetAlphaUnderwaterList().GetLast();
       pLink = pLink->GetNext()) {
    if (pLink->item.RenderFn == CVisibilityPlugins::RenderEntity) {
      static_cast<CEntity *>(pLink->item.pObj)->m_nFlags.bOffscreen = false;
      static_cast<CEntity *>(pLink->item.pObj)->PreRender();
    }
  }

  CHeli::SpecialHeliPreRender();
  CShadows::RenderExtraPlayerShadows();
}

void CRenderer::RenderRoads() {
  RwRenderStateSetValue(rwRENDERSTATEFOGENABLE, TRUE);
  RwRenderStateSetValue(rwRENDERSTATEVERTEXALPHAENABLE, TRUE);
  RwRenderStateSetValue(rwRENDERSTATECULLMODE, rwCULLMODECULLBACK);

  DeActivateDirectional();
  SetAmbientColours();

  for (int32 i = 0; i < ms_nNoOfVisibleEntities; i++) {
    CEntity *pEntity = ms_aVisibleEntityPtrs[i];
    if (pEntity->GetIsTypeBuilding() &&
        static_cast<CAtomicModelInfo *>(
            CModelInfo::GetModelInfo(pEntity->GetModelIndex()))
            ->GetWetRoadReflection())
      RenderOneRoad(pEntity);
  }
}

void CRenderer::RenderFadingInEntities() {
  RwRenderStateSetValue(rwRENDERSTATEFOGENABLE, TRUE);
  RwRenderStateSetValue(rwRENDERSTATEVERTEXALPHAENABLE, TRUE);
  RwRenderStateSetValue(rwRENDERSTATECULLMODE, rwCULLMODECULLBACK);

  DeActivateDirectional();
  SetAmbientColours();

  CVisibilityPlugins::RenderFadingEntities();

  // #5749: the translucent texels of RenderEverythingBarRoads' entities, over
  // everything they're in front of: the map, the LODs, the water, the vehicles
  // and the sorted list's entities
  RenderAlphaEdges();
}

void CRenderer::RenderFadingInUnderwaterEntities() {
  DeActivateDirectional();
  SetAmbientColours();

  CVisibilityPlugins::RenderFadingUnderwaterEntities();
}

// #5749: the translucent edges of the map's textures drawn after the rest of
// the scene ([Display] FixAlphaEdges, on by default; 0 is PC's). PC draws a
// building or object whose textures have alpha but whose model isn't "draw
// last" (the .ide's flags 4 and 8, which put an entity in the sorted alpha
// list) in the loop below with everything else, blending as it goes and writing
// its depth: so the semi-transparent texels at a texture's edges (bilinear
// filtering's soft edge of a DXT1 mask, DXT3's and DXT5's own partial alpha,
// and the mip levels' averaged alpha in a bush's gaps) blend with whatever the
// frame has behind them so far, and their depth then hides what's drawn behind
// them later:
// - in an interior the alpha test reference stays at the 2-D default's 2, so
// every soft edge shows the clear colour:
//   the blue outline round the cactus of OG Loc's studio (StudioHall_Furn's
//   cactusL, DXT3) in Cut Throat Business's last cutscene;
// - on the main map it's 140, which throws the faintest away, but the rest
// still hide whatever comes after the loop:
//   the vehicles and the draw-last entities of the sorted list, and other
//   foliage.
// The sorted list's draw-last entities (CVisibilityPlugins::RenderEntity, at a
// reference of 100 on the main map, 0 in an interior) do the same among
// themselves: it's ordered by each entity's centre, so a big one is drawn
// before what's nearer than its centre. Grove Street's plants and bushes are
// hubst3_alpha, one model 70 by 90 m whose centre is 55 m from Denise's house:
// its leaves' mip levels (alpha over 100 in the gaps between them) hid her car
// behind the bushes, and leaves of its own and of other models behind them.
// With it each such entity draws its opaque texels (alpha 255) where PC drew
// it, with the reference at 254, and the rest once the sorted list is drawn too
// (RenderAlphaEdges), over what's now really behind them. Every texel PC drew
// is drawn once, in PC's colour; only what it blends with changes. A fading
// entity (RenderEntity's bDistanceFade) is drawn as PC drew it. On the main map
// only within ALPHA_EDGES_NEAR_DIST of the camera: every such entity in view
// was 30 to 130 in a street, and drawing them all twice cost 10 to 20% of the
// frame rate. Real names unknown: new
#define ALPHA_EDGES_OPAQUE_REF 254 // GREATER than 254: alpha 255 only
#define ALPHA_EDGES_DEPTH_REF                                                  \
  127 // the second pass writes the depth of texels over half opaque
#define ALPHA_EDGES_NEAR_DIST                                                  \
  40.0f // metres from the camera to an entity's bounding sphere, on the main
        // map
int32 CRenderer::ms_nChosenFixAlphaEdges = -1;

bool CRenderer::GetFixAlphaEdges() {
  if (ms_nChosenFixAlphaEdges < 0) {
    char value[16];
    ms_nChosenFixAlphaEdges =
        CUserSettings::GetNamed("FixAlphaEdges", value, sizeof(value))
            ? atoi(value)
            : 1;
  }
  return ms_nChosenFixAlphaEdges != 0;
}

// a material that can draw a texel with alpha under 255: its colour's alpha, or
// a texture whose raster has alpha (the D3D9 driver's raster takes the TXD's
// format: 1555 for DXT1 with alpha, 4444 for DXT3, 8888; the ports' an 8888
// one)
RpMaterial *CRenderer::HasTranslucentMaterialCB(RpMaterial *pMaterial,
                                                void *pData) {
  RwTexture *pTexture = RpMaterialGetTexture(pMaterial);
  RwInt32 format = 0;
  if (pTexture && RwTextureGetRaster(pTexture))
    format = RwRasterGetFormat(RwTextureGetRaster(pTexture)) &
             rwRASTERFORMATPIXELFORMATMASK;

  if (RpMaterialGetColor(pMaterial)->alpha != 255 ||
      format == rwRASTERFORMAT1555 || format == rwRASTERFORMAT4444 ||
      format == rwRASTERFORMAT8888) {
    *static_cast<bool *>(pData) = true;
    return nullptr;
  }
  return pMaterial;
}

// an entity of the loop below that is drawn in two passes: a building, a dummy
// or an object drawn as one atomic by CEntity::Render alone (not a tag, a
// jellyfish, a road sign with its text, an object drawn only for its pre-render
// or a car's part, which draw more than the atomic), that writes its depth and
// has a translucent material; on the main map's reference, only near the camera
bool CRenderer::DrawsAlphaEdgesLast(CEntity *pEntity, RwUInt32 alphaRef,
                                    float dist) {
  // a mirror's frame is the reflection, drawn before the scene
  // (CMirrors::RenderMirrorBuffer): its reflective floor or wall is a
  // translucent material that lets it show, drawn with its depth before what's
  // below it, so it's drawn as PC drew it, and so is the rest of that frame
  // (and the reflection's own)
  if (alphaRef >= ALPHA_EDGES_OPAQUE_REF || !GetFixAlphaEdges() ||
      CMirrors::TypeOfMirror != CMirrors::MIRTYPE_NONE)
    return false;
  if (CGame::currArea == AREA_MAIN_MAP &&
      dist - pEntity->GetBoundRadius() > ALPHA_EDGES_NEAR_DIST)
    return false;
  if (!(pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy() ||
        pEntity->GetIsTypeObject()))
    return false;
  RwObject *pRwObject = pEntity->GetRwObject();
  if (pRwObject == nullptr || RwObjectGetType(pRwObject) != rpATOMIC ||
      pEntity->m_nFlags.bHasRoadsignText || CTagManager::IsTag(pEntity) ||
      pEntity->GetModelIndex() == MODEL_JELLYFISH ||
      pEntity->GetModelIndex() == MODEL_JELLYFISH01 ||
      CModelInfo::GetModelInfo(pEntity->GetModelIndex())->GetDontWriteZBuffer())
    return false;
  if (pEntity->GetIsTypeObject()) {
    CObject *pObject = AsObject(pEntity);
    if (pObject->m_nObjectFlags.bDoPreRenderButDontRender ||
        pObject->m_nParentModelIndex != -1)
      return false;
  }

  bool hasTranslucent = false;
  RpGeometryForAllMaterials(
      RpAtomicGetGeometry(reinterpret_cast<RpAtomic *>(pRwObject)),
      HasTranslucentMaterialCB, &hasTranslucent);
  return hasTranslucent;
}

struct CRenderer::AlphaEdgesEntry {
  CEntity *pEntity;
  float dist;
  RwUInt32 alphaRef; // PC's reference when the loop drew it
};
CRenderer::AlphaEdgesEntry
    CRenderer::ms_aAlphaEdgesList[MAX_VISIBLE_ENTITY_PTRS];
int32 CRenderer::ms_nNumAlphaEdges;

int CRenderer::AlphaEdgesFarthestFirst(const void *a, const void *b) {
  float distA = static_cast<const AlphaEdgesEntry *>(a)->dist;
  float distB = static_cast<const AlphaEdgesEntry *>(b)->dist;
  return distA > distB ? -1 : (distA < distB ? 1 : 0);
}

// the first pass, for RenderEverythingBarRoads' loop and the sorted list's
// draw-last entities (CVisibilityPlugins::RenderEntity): an entity that draws
// its translucent texels last is drawn here at a reference of 254 and queued
// for RenderAlphaEdges, at its reference alphaRef; false (nothing drawn) for
// any other
bool CRenderer::RenderOpaqueTexelsFirst(CEntity *pEntity, uint32 alphaRef,
                                        float dist) {
  if (ms_nNumAlphaEdges >= MAX_VISIBLE_ENTITY_PTRS ||
      !DrawsAlphaEdgesLast(pEntity, alphaRef, dist))
    return false;

  ms_aAlphaEdgesList[ms_nNumAlphaEdges].pEntity = pEntity;
  ms_aAlphaEdgesList[ms_nNumAlphaEdges].dist = dist;
  ms_aAlphaEdgesList[ms_nNumAlphaEdges].alphaRef = alphaRef;
  ms_nNumAlphaEdges++;
  RwRenderStateSetValue(rwRENDERSTATEALPHATESTFUNCTIONREF,
                        ALPHA_EDGES_OPAQUE_REF);
  RenderOneNonRoad(pEntity);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF,
                   reinterpret_cast<void *>((uintptr_t)alphaRef));
  return true;
}

// the second pass, for one entity: RenderOneNonRoad's lighting and culling
// round CEntity::Render's atomic alone
void CRenderer::RenderAlphaEdgesEntity(CEntity *pEntity) {
  bool resetColours = pEntity->SetupLighting();
  if (!pEntity->m_nFlags.bBackfaceCulled)
    RwRenderStateSetValue(rwRENDERSTATECULLMODE, rwCULLMODECULLNONE);

  pEntity->m_nFlags.bImBeingRendered = true;
  if (CPostEffects::IsVisionFXActive()) {
    if (CPostEffects::m_bNightVision)
      CPostEffects::NightVisionSetLights();
    if (CPostEffects::m_bInfraredVision)
      CPostEffects::InfraredVisionSetLightsForDefaultObjects();
    CPostEffects::FilterFX_StoreAndSetDayNightBalance();
    RpAtomicRender(pEntity->GetRwAtomic());
    CPostEffects::FilterFX_RestoreDayNightBalance();
  } else {
    RpAtomicRender(pEntity->GetRwAtomic());
  }
  pEntity->m_nFlags.bImBeingRendered = false;

  if (!pEntity->m_nFlags.bBackfaceCulled)
    RwRenderStateSetValue(rwRENDERSTATECULLMODE, rwCULLMODECULLBACK);
  pEntity->RemoveLighting(resetColours);
}

#if defined(GTASA_RENDER_SETS)
extern "C" const char *
PortRenderSetSelected(); // port/windows/renderer/render_sets.cpp
#endif

// whether the second pass can use alpha to coverage: with multisampling (the
// Antialiasing setting's 2 and up), on the ports' renderers (RWMBR's Vulkan,
// OpenGL and Metal, which take NVIDIA's D3D9 switch for it through
// render_null.cpp's RwD3D9SetRenderState). PC's D3D9 driver has no standard one
bool CRenderer::AlphaEdgesCoverage() {
#if defined(GTASA_RENDER_SETS)
  if (strcmp(PortRenderSetSelected(), "d3d9") == 0)
    return false;
#elif !defined(PLATFORM_LINUX)
  return false;
#endif
  return FrontEndMenuManager.m_PrefsAntiAliasing > 1;
}

// the second pass, after RenderFadingInEntities (and after
// RenderEverythingBarRoads where nothing else follows it, Main.cpp's other
// caller), every queued entity from the farthest to the nearest. With
// multisampling on the ports' renderers, once, with alpha to coverage: each
// texel covers as many of a pixel's samples as its alpha says, opaque, with its
// depth, so overlapping translucent texels hide each other sample by sample, in
// any order (a leaf card behind another, of the same mesh, shows through its
// soft edge), and the samples' average is the blend. Otherwise twice:
// - its texels over ALPHA_EDGES_DEPTH_REF (half opaque and more), writing their
// depth, so a mostly opaque edge hides
//   what's behind it whatever the order of the triangles: within one entity
//   (hubst3_alpha's thousands of leaves) or between entities sorted by their
//   centres it isn't the order of their pixels;
// - then the fainter ones, down to PC's reference, without their depth: one
// that wrote it hid the fainter texels
//   behind it drawn after it, as if nothing were behind.
// Both with the depth test strictly less (D3D9's D3DRS_ZFUNC, which the ports'
// renderers take too), so a texel already drawn at that depth, by the first
// pass or the half before, isn't blended again
void CRenderer::RenderAlphaEdges() {
  if (ms_nNumAlphaEdges == 0)
    return;

  qsort(ms_aAlphaEdgesList, ms_nNumAlphaEdges, sizeof(ms_aAlphaEdgesList[0]),
        AlphaEdgesFarthestFirst);

  RwUInt32 savedAlphaRef = 0; // the driver writes a RwUInt32
  RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &savedAlphaRef);
  RwD3D9SetRenderState(D3DRS_ZFUNC, D3DCMP_LESS);
  if (AlphaEdgesCoverage()) {
    static const RwUInt32 atoc =
        'A' | ('T' << 8) | ('O' << 16) | ((RwUInt32)'C' << 24); // MAKEFOURCC
    RwD3D9SetRenderState(D3DRS_ADAPTIVETESS_Y, atoc);
    RwUInt32 srcBlend = rwBLENDSRCALPHA,
             destBlend = rwBLENDINVSRCALPHA; // the driver writes RwUInt32s
    RwRenderStateGet(rwRENDERSTATESRCBLEND, &srcBlend);
    RwRenderStateGet(rwRENDERSTATEDESTBLEND, &destBlend);
    RwRenderStateSetValue(rwRENDERSTATESRCBLEND, rwBLENDONE);
    RwRenderStateSetValue(rwRENDERSTATEDESTBLEND, rwBLENDZERO);
    for (int32 i = 0; i < ms_nNumAlphaEdges; i++) {
      RwRenderStateSet(
          rwRENDERSTATEALPHATESTFUNCTIONREF,
          reinterpret_cast<void *>((uintptr_t)ms_aAlphaEdgesList[i].alphaRef));
      RenderAlphaEdgesEntity(ms_aAlphaEdgesList[i].pEntity);
    }
    RwRenderStateSet(rwRENDERSTATESRCBLEND,
                     reinterpret_cast<void *>((uintptr_t)srcBlend));
    RwRenderStateSet(rwRENDERSTATEDESTBLEND,
                     reinterpret_cast<void *>((uintptr_t)destBlend));
    RwD3D9SetRenderState(D3DRS_ADAPTIVETESS_Y, 0);
    RwD3D9SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF,
                     reinterpret_cast<void *>((uintptr_t)savedAlphaRef));
    ms_nNumAlphaEdges = 0;
    return;
  }
  for (int32 i = 0; i < ms_nNumAlphaEdges; i++) {
    RwUInt32 alphaRef = ms_aAlphaEdgesList[i].alphaRef > ALPHA_EDGES_DEPTH_REF
                            ? ms_aAlphaEdgesList[i].alphaRef
                            : ALPHA_EDGES_DEPTH_REF;
    RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF,
                     reinterpret_cast<void *>((uintptr_t)alphaRef));
    RenderAlphaEdgesEntity(ms_aAlphaEdgesList[i].pEntity);
  }
  RwRenderStateSetValue(rwRENDERSTATEZWRITEENABLE, FALSE);
  for (int32 i = 0; i < ms_nNumAlphaEdges; i++) {
    if (ms_aAlphaEdgesList[i].alphaRef >= ALPHA_EDGES_DEPTH_REF)
      continue;
    RwRenderStateSet(
        rwRENDERSTATEALPHATESTFUNCTIONREF,
        reinterpret_cast<void *>((uintptr_t)ms_aAlphaEdgesList[i].alphaRef));
    RenderAlphaEdgesEntity(ms_aAlphaEdgesList[i].pEntity);
  }
  RwRenderStateSetValue(rwRENDERSTATEZWRITEENABLE, TRUE);
  RwD3D9SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF,
                   reinterpret_cast<void *>((uintptr_t)savedAlphaRef));
  ms_nNumAlphaEdges = 0;
}

// #5988: PS2 Visuals' alpha test, the PS2's. Its RenderWare driver sets the
// GS's TEST_1 once (basky.c: 0x140B, alpha GEQUAL 0x40 with AFAIL FB_ONLY) and
// the game never changes it: a texel of half alpha and more (0x40 of the GS's
// 0x80) is drawn with its depth, a fainter one is still drawn, blended, but
// without its depth. PC's has one reference for both, so with the PS2's
// reference kept (no 140 in RenderEverythingBarRoads, #5943) a faint texel
// wrote its depth too, and what was drawn after it behind it was cut out:
// CsSweetHall's soft shadow (sweetshadows, andydark3), drawn before the walls
// in its clump, cut holes in them in sweet2a, Drive-Thru's first shot. So an
// entity with a translucent material draws each of its atomics twice, as the
// GS does in one: its texels over PS2_ALPHA_DEPTH_REF with their depth, then
// the fainter ones, down to PC's reference, without it, with the depth test
// strictly less, so a texel the first pass drew isn't blended again (as
// RenderAlphaEdges' passes). Real names unknown: new
#define PS2_ALPHA_DEPTH_REF 127 // GREATER than 127: the GS's GEQUAL 0x40
bool CRenderer::ms_bDrawingPS2AlphaTest;
// PC's reference, for the fainter texels
RwUInt32 CRenderer::ms_nPS2AlphaFaintRef;

bool CRenderer::AtomicHasTranslucentMaterial(RpAtomic *pAtomic) {
  bool hasTranslucent = false;
  RpGeometryForAllMaterials(RpAtomicGetGeometry(pAtomic),
                            HasTranslucentMaterialCB, &hasTranslucent);
  return hasTranslucent;
}

RpAtomic *CRenderer::ClumpHasTranslucentMaterialCB(RpAtomic *pAtomic,
                                                   void *pData) {
  if (AtomicHasTranslucentMaterial(pAtomic)) {
    *static_cast<bool *>(pData) = true;
    return nullptr;
  }
  return pAtomic;
}

// an entity of RenderEverythingBarRoads' loops drawn so: with PS2 Visuals, a
// building, a dummy or an object (an atomic, or a clump as a cutscene's
// objects are) that writes its depth and has a translucent material. Not a
// tag, a road sign with its text or a jellyfish, which set their own alpha
// test, nor while a mirror is drawn (DrawsAlphaEdgesLast's reason)
bool CRenderer::DrawsPS2AlphaTest(CEntity *pEntity, RwUInt32 alphaRef) {
  if (!CMenuManager::GetPS2Visuals() || alphaRef >= PS2_ALPHA_DEPTH_REF ||
      CMirrors::TypeOfMirror != CMirrors::MIRTYPE_NONE)
    return false;
  if (!(pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy() ||
        pEntity->GetIsTypeObject()))
    return false;
  RwObject *pRwObject = pEntity->GetRwObject();
  if (pRwObject == nullptr || pEntity->m_nFlags.bHasRoadsignText ||
      CTagManager::IsTag(pEntity) ||
      pEntity->GetModelIndex() == MODEL_JELLYFISH ||
      pEntity->GetModelIndex() == MODEL_JELLYFISH01 ||
      CModelInfo::GetModelInfo(pEntity->GetModelIndex())->GetDontWriteZBuffer())
    return false;

  if (RwObjectGetType(pRwObject) == rpATOMIC)
    return AtomicHasTranslucentMaterial(
        reinterpret_cast<RpAtomic *>(pRwObject));
  bool hasTranslucent = false;
  RpClumpForAllAtomics(reinterpret_cast<RpClump *>(pRwObject),
                       ClumpHasTranslucentMaterialCB, &hasTranslucent);
  return hasTranslucent;
}

// for RenderEverythingBarRoads' loops: an entity drawn with the PS2's alpha
// test (CEntity::Render then draws each atomic through RenderAtomicPS2Alpha);
// false (nothing drawn) for any other
bool CRenderer::RenderWithPS2AlphaTest(CEntity *pEntity, uint32 alphaRef) {
  if (!DrawsPS2AlphaTest(pEntity, alphaRef))
    return false;

  // not PC's (stagetimes): the detailed overlay's render stages, both passes
  // the see-through stage's
  CPerfOverlay::SetEntityStage(PORT_STAGE_ALPHA);
  ms_bDrawingPS2AlphaTest = true;
  ms_nPS2AlphaFaintRef = alphaRef;
  RwRenderStateSetValue(rwRENDERSTATEALPHATESTFUNCTIONREF, PS2_ALPHA_DEPTH_REF);
  RenderOneNonRoad(pEntity);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF,
                   reinterpret_cast<void *>((uintptr_t)alphaRef));
  ms_bDrawingPS2AlphaTest = false;
  return true;
}

bool CRenderer::IsDrawingPS2AlphaTest() { return ms_bDrawingPS2AlphaTest; }

// perf1, not PC's: the renderers' word on a raster's texels (RWMBR's
// bawines2.cpp: every texel uploaded has alpha 128 or more; D3D9's: FALSE, it
// doesn't look), and the second alpha pass's mesh skip (RWMBR's: a mesh that
// can't draw a texel under 128 left out while it's on; D3D9's: nothing)
extern "C" RwBool PortRasterAlphaOpaque(RwRaster *raster);
extern "C" void PortSetFaintAlphaPass(RwBool on);

RpMaterial *CRenderer::MaterialCanBeFaintCB(RpMaterial *pMaterial,
                                            void *pData) {
  RwTexture *pTexture = RpMaterialGetTexture(pMaterial);
  if (RpMaterialGetColor(pMaterial)->alpha != 255 ||
      (pTexture && !PortRasterAlphaOpaque(RwTextureGetRaster(pTexture)))) {
    *static_cast<bool *>(pData) = true;
    return nullptr;
  }
  return pMaterial;
}

// perf1, not PC's: what of an atomic can draw a texel fainter than 128 in
// RenderAtomicTwoAlphaPasses' second pass, which draws only those (the depth
// test strictly less keeps the rest out, behind the first pass's depth). A
// texel's alpha there is the texture's times the material colour's times the
// prelit colour's (the day and night colours are in the prelit ones,
// UpdateAtomicPrelitColours; a fading entity's alpha is set on its materials
// while it's drawn), and a filtered or mipmapped sample of texels all at 128 or
// more stays there. With a prelit alpha under 255 anywhere, any mesh can be
// faint; else only a material with a colour alpha under 255 or a texture with a
// texel under 128 at some level (or one the renderer can't vouch for)
bool CRenderer::GeometryPrelitOpaque(RpGeometry *pGeometry) {
  if (!(RpGeometryGetFlags(pGeometry) & rpGEOMETRYPRELIT))
    return true;
  const RwRGBA *pColours = RpGeometryGetPreLightColors(pGeometry);
  if (pColours == nullptr)
    return false;
  const RwInt32 numVertices = RpGeometryGetNumVertices(pGeometry);
  for (RwInt32 i = 0; i < numVertices; i++)
    if (pColours[i].alpha != 255)
      return false;
  return true;
}

// an atomic drawn as the GS draws it: its texels over depthRef with their
// depth, then (with a translucent material) the fainter ones down to faintRef
// without it, with the depth test strictly less, so a texel the first draw left
// isn't blended again
void CRenderer::RenderAtomicTwoAlphaPasses(RpAtomic *pAtomic, RwUInt32 depthRef,
                                           RwUInt32 faintRef) {
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF,
                   reinterpret_cast<void *>((uintptr_t)depthRef));
  RpAtomicRender(pAtomic);
  if (!AtomicHasTranslucentMaterial(pAtomic))
    return;
  // perf1: with a first pass's reference of 127 or less (PS2 Visuals'
  // PS2_ALPHA_DEPTH_REF; a clump's faint pass at the area's reference may be
  // higher) and no prelit alpha under 255, the meshes that can't draw a texel
  // under 128 draw nothing in the second pass: the renderer leaves them out
  // (PortSetFaintAlphaPass), and the whole pass when no mesh can. About two in
  // three of the second pass's meshes in perf1's scenes (an atomic with one
  // translucent material drew its opaque ones again), the pass 7-11% of a
  // frame's CPU with PS2 Visuals
  bool skipOpaqueMeshes = false;
  if (depthRef <= 127 && GeometryPrelitOpaque(RpAtomicGetGeometry(pAtomic))) {
    bool faint = false;
    RpGeometryForAllMaterials(RpAtomicGetGeometry(pAtomic),
                              MaterialCanBeFaintCB, &faint);
    if (!faint)
      return;
    skipOpaqueMeshes = true;
  }

  RwRenderStateSetValue(rwRENDERSTATEZWRITEENABLE, FALSE);
  RwD3D9SetRenderState(D3DRS_ZFUNC, D3DCMP_LESS);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF,
                   reinterpret_cast<void *>((uintptr_t)faintRef));
  if (skipOpaqueMeshes)
    PortSetFaintAlphaPass(TRUE);
  RpAtomicRender(pAtomic);
  if (skipOpaqueMeshes)
    PortSetFaintAlphaPass(FALSE);
  RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF,
                   reinterpret_cast<void *>((uintptr_t)depthRef));
  RwD3D9SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
  RwRenderStateSetValue(rwRENDERSTATEZWRITEENABLE, TRUE);
}

// one atomic with the PS2's alpha test, one after the other, so in a clump an
// atomic's faint texels are drawn before the next atomic, as on the PS2
void CRenderer::RenderAtomicPS2Alpha(RpAtomic *pAtomic) {
  RenderAtomicTwoAlphaPasses(pAtomic, PS2_ALPHA_DEPTH_REF,
                             ms_nPS2AlphaFaintRef);
}

// #5988: a building's, dummy's or object's clump (CEntity::Render):
// RpClumpRender's loop twice, the atomics with no translucent material first,
// then the others. In the file's order, a clump's translucent atomic drawn
// before an opaque one behind it blended with what was behind both and, from
// its depth, hid the opaque one: CsSweetHall draws its soft shadow
// (sweetshadows) before its walls, and from the porch, after sweet2a's camera
// change, the shadow's dark texels (over the alpha test's reference, so
// written with their depth on PC and on the PS2 alike) showed the sky through
// the hallway's wall, with PS2 Visuals off too. A vehicle's own alpha atomics
// already wait for its opaque ones (CVisibilityPlugins' alpha list).
//
// Drawn last, a translucent atomic's faint texels have nothing of their clump
// left to hide, so they're drawn too, without their depth: PC's main-map
// reference of 140 cut the shadow's soft edge into hard, speckled dark
// patches round the hallway's lamp (with PS2 Visuals, RenderAtomicPS2Alpha's
// two draws already do that). Not when the clump writes no depth, whose first
// draw leaves no depth to keep the second from blending its texels again, nor
// while a mirror is drawn (DrawsAlphaEdgesLast's reason). Real names unknown:
// new
#define CLUMP_FAINT_REF 2 // DefinedState's reference
struct ClumpPassInfo {
  bool translucent; // the pass: the atomics with a translucent material
  bool faintTexels; // the second pass draws the faint texels after the others
  RwUInt32 alphaRef;
};

RpAtomic *CRenderer::RenderClumpAtomicPassCB(RpAtomic *pAtomic, void *pData) {
  ClumpPassInfo *pPass = static_cast<ClumpPassInfo *>(pData);
  if ((RpAtomicGetFlags(pAtomic) & rpATOMICRENDER) &&
      AtomicHasTranslucentMaterial(pAtomic) == pPass->translucent) {
    RwFrameGetLTM(RpAtomicGetFrame(pAtomic));
    if (ms_bDrawingPS2AlphaTest)
      CRenderer::RenderAtomicPS2Alpha(pAtomic);
    else if (pPass->faintTexels)
      RenderAtomicTwoAlphaPasses(pAtomic, pPass->alphaRef, CLUMP_FAINT_REF);
    else
      RpAtomicRender(pAtomic);
  }
  return pAtomic;
}

void CRenderer::RenderClumpOpaqueFirst(RpClump *pClump) {
  RwUInt32 alphaRef = 0, zWrite = TRUE; // the driver writes RwUInt32s
  RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &alphaRef);
  RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &zWrite);
  ClumpPassInfo pass = {false, false, alphaRef};
  RpClumpForAllAtomics(pClump, RenderClumpAtomicPassCB, &pass);
  pass.translucent = true;
  pass.faintTexels = zWrite && alphaRef > CLUMP_FAINT_REF &&
                     CMirrors::TypeOfMirror == CMirrors::MIRTYPE_NONE;
  RpClumpForAllAtomics(pClump, RenderClumpAtomicPassCB, &pass);
}

// ---- perf1 (#6005), not PC's: repeated models drawn as instances ----
//
// RenderEverythingBarRoads' loop draws one entity after the other, and a
// frame of the city has 300-470 entities that are copies of 13-20 models
// drawn 8 times or more each, every one of them each of its meshes' draws. On
// the ports' renderers (RWMBR's: PortInstancingSupported) the copies of a model
// whose draws would be the same but for the object matrix are drawn as one:
// the first copy in the list is drawn with every copy's matrix
// (PortInstancesSet: each of its meshes' draws drawn at all of them, gl2toes2's
// instance sets), and the others' atomics aren't drawn (CEntity::Render, under
// IsInstanceDrawn), everything else of theirs (the streaming's use, their
// effects) as before, at their place in the list. Only where nothing but the
// matrix can differ, so the pixels are the same:
//  - the entity: a building, a dummy or an object drawn as one atomic by
//  CEntity::Render alone (DrawsAlphaEdgesLast's list), with the default
//  render callback, in one of the building pipelines, its frame's matrix not
//  the identity;
//  - its lighting: nothing of SetupLighting's (no bLightObject, not scorched),
//  so the scene's lights as they are for every entity; the building
//  pipelines' day and night colours are its geometry's (nvc), the same for
//  every copy;
//  - no fade: the model's alpha and the entity's fade in at 255 (a fading
//  entity is in the sorted lists anyway);
//  - opaque: no translucent material and no prelit alpha under 255, so no
//  draw blends (whose result depends on what was drawn before it) and neither
//  RenderOpaqueTexelsFirst's nor the PS2 alpha test's two passes apply; no
//  MatFX effect (PS2 Visuals' env map pass takes the atomic's matrix);
//  - the same geometry (its materials and textures), pipeline and backface
//  culling.
// The copies are drawn earlier than their place, which only an equal depth
// could show (the depth test passes a later draw at the same depth); copies at
// one place are the same mesh. Real names unknown: new
extern "C" RwBool PortInstancingSupported(void);
extern "C" void PortInstancesSet(const RwReal *matrices, RwUInt32 count);
extern "C" void PortInstancesClear(void);

#define INSTANCE_MIN_COPIES 2    // a group of fewer is drawn as it was
#define INSTANCE_MAX_COPIES 1024 // a set's most (RWMBR's RQ_INSTANCE_MAX)

struct CRenderer::InstanceCandidate {
  RpGeometry *pGeometry;
  uint32 pipelineId;
  int32 backfaceCulled;
  int32 index; // in ms_aVisibleEntityPtrs
};

enum InstanceRole : uint8 {
  INSTANCE_NONE,
  INSTANCE_FIRST, // drawn with its group's matrices
  INSTANCE_COPY,  // drawn by its group's first
};

uint8 CRenderer::ms_anInstanceRole[MAX_VISIBLE_ENTITY_PTRS];
int32 CRenderer::ms_anInstanceGroupStart[MAX_VISIBLE_ENTITY_PTRS];
int32 CRenderer::ms_anInstanceGroupCount[MAX_VISIBLE_ENTITY_PTRS];
RwReal CRenderer::ms_afInstanceMatrices[MAX_VISIBLE_ENTITY_PTRS][16];
CRenderer::InstanceCandidate
    CRenderer::ms_aInstanceCandidates[MAX_VISIBLE_ENTITY_PTRS];
bool CRenderer::ms_bInstanceDrawn;

RpMaterial *CRenderer::HasMatFXCB(RpMaterial *pMaterial, void *pData) {
  if (RpMatFXMaterialGetEffects(pMaterial) != rpMATFXEFFECTNULL) {
    *static_cast<bool *>(pData) = true;
    return nullptr;
  }
  return pMaterial;
}

// the entity's atomic, if it can be drawn as a copy of its model (above)
RpAtomic *CRenderer::InstanceableAtomic(CEntity *pEntity) {
  if (!(pEntity->GetIsTypeBuilding() || pEntity->GetIsTypeDummy() ||
        pEntity->GetIsTypeObject()))
    return nullptr;
  RwObject *pRwObject = pEntity->GetRwObject();
  if (pRwObject == nullptr || RwObjectGetType(pRwObject) != rpATOMIC ||
      pEntity->m_nFlags.bHasRoadsignText || pEntity->m_nFlags.bLightObject ||
      CTagManager::IsTag(pEntity) ||
      pEntity->GetModelIndex() == MODEL_JELLYFISH ||
      pEntity->GetModelIndex() == MODEL_JELLYFISH01)
    return nullptr;
  CBaseModelInfo *pModelInfo =
      CModelInfo::GetModelInfo(pEntity->GetModelIndex());
  if (pModelInfo->GetDontWriteZBuffer() || pModelInfo->GetDrawAdditive() ||
      pModelInfo->GetAlpha() != 255 ||
      CRenderer::GetEntityFadeInAlpha(pEntity) != 255)
    return nullptr;
  if (pEntity->GetIsTypeObject()) {
    CObject *pObject = AsObject(pEntity);
    if (pObject->m_nObjectFlags.bDoPreRenderButDontRender ||
        pObject->m_nParentModelIndex != -1 ||
        pObject->m_nPhysicalFlags.bRenderScorched)
      return nullptr;
  }
  RpAtomic *pAtomic = reinterpret_cast<RpAtomic *>(pRwObject);
  if (!(RpAtomicGetFlags(pAtomic) & rpATOMICRENDER) ||
      RpAtomicGetRenderCallBack(pAtomic) != AtomicDefaultRenderCallBack)
    return nullptr;
  const uint32 pipelineId = GetPipelineID(pAtomic);
  if (pipelineId != CUSTOM_BUILDING_PIPE_ID &&
      pipelineId != CUSTOM_BUILDING_DN_PIPE_ID)
    return nullptr;
  if (rwMatrixTestFlags(RwFrameGetLTM(RpAtomicGetFrame(pAtomic)),
                        rwMATRIXINTERNALIDENTITY))
    return nullptr;
  RpGeometry *pGeometry = RpAtomicGetGeometry(pAtomic);
  bool other =
      AtomicHasTranslucentMaterial(pAtomic) || !GeometryPrelitOpaque(pGeometry);
  if (!other)
    RpGeometryForAllMaterials(pGeometry, HasMatFXCB, &other);
  return other ? nullptr : pAtomic;
}

int CRenderer::InstanceCandidateOrder(const void *a, const void *b) {
  const InstanceCandidate *pA = static_cast<const InstanceCandidate *>(a);
  const InstanceCandidate *pB = static_cast<const InstanceCandidate *>(b);
  if (pA->pGeometry != pB->pGeometry)
    return (uintptr_t)pA->pGeometry < (uintptr_t)pB->pGeometry ? -1 : 1;
  if (pA->pipelineId != pB->pipelineId)
    return pA->pipelineId < pB->pipelineId ? -1 : 1;
  if (pA->backfaceCulled != pB->backfaceCulled)
    return pA->backfaceCulled < pB->backfaceCulled ? -1 : 1;
  return pA->index - pB->index;
}

bool CRenderer::SameInstanceKey(const InstanceCandidate &a,
                                const InstanceCandidate &b) {
  return a.pGeometry == b.pGeometry && a.pipelineId == b.pipelineId &&
         a.backfaceCulled == b.backfaceCulled;
}

// the frame's groups of RenderEverythingBarRoads' list (above)
void CRenderer::GroupInstances() {
  memset(ms_anInstanceRole, INSTANCE_NONE, ms_nNoOfVisibleEntities);
  if (!PortInstancingSupported())
    return;

  int32 numCandidates = 0;
  for (int32 i = 0; i < ms_nNoOfVisibleEntities; i++) {
    CEntity *pEntity = ms_aVisibleEntityPtrs[i];
    RpAtomic *pAtomic = InstanceableAtomic(pEntity);
    if (pAtomic == nullptr)
      continue;
    InstanceCandidate &candidate = ms_aInstanceCandidates[numCandidates++];
    candidate.pGeometry = RpAtomicGetGeometry(pAtomic);
    candidate.pipelineId = GetPipelineID(pAtomic);
    candidate.backfaceCulled = pEntity->m_nFlags.bBackfaceCulled ? 1 : 0;
    candidate.index = i;
  }
  qsort(ms_aInstanceCandidates, numCandidates, sizeof(InstanceCandidate),
        InstanceCandidateOrder);

  int32 numMatrices = 0;
  for (int32 first = 0; first < numCandidates;) {
    int32 end = first + 1;
    while (end < numCandidates && end - first < INSTANCE_MAX_COPIES &&
           SameInstanceKey(ms_aInstanceCandidates[first],
                           ms_aInstanceCandidates[end]))
      end++;
    if (end - first >= INSTANCE_MIN_COPIES) {
      // the list's order within the group: its first is drawn at its place
      const int32 leader = ms_aInstanceCandidates[first].index;
      ms_anInstanceRole[leader] = INSTANCE_FIRST;
      ms_anInstanceGroupStart[leader] = numMatrices;
      ms_anInstanceGroupCount[leader] = end - first;
      for (int32 c = first; c < end; c++) {
        const int32 index = ms_aInstanceCandidates[c].index;
        if (c != first)
          ms_anInstanceRole[index] = INSTANCE_COPY;
        // the object matrix as RWMBR's atomic node loads it
        // (emu_glPushAndLoadMatrix: the RwMatrix with its fourth row 0, 0, 0,
        // 1)
        RpAtomic *pAtomic = reinterpret_cast<RpAtomic *>(
            ms_aVisibleEntityPtrs[index]->GetRwObject());
        RwReal *pMatrix = ms_afInstanceMatrices[numMatrices++];
        memcpy(pMatrix, RwFrameGetLTM(RpAtomicGetFrame(pAtomic)),
               15 * sizeof(RwReal));
        pMatrix[3] = pMatrix[7] = pMatrix[11] = 0.0f;
        pMatrix[15] = 1.0f;
      }
    }
    first = end;
  }
}

bool CRenderer::IsInstanceDrawn() { return ms_bInstanceDrawn; }

// RenderOneNonRoad for RenderEverythingBarRoads' list's entity i: a group's
// first with its group's matrices, a copy without its atomic (above)
void CRenderer::RenderOneNonRoadOrInstances(int32 i) {
  CEntity *pEntity = ms_aVisibleEntityPtrs[i];
  switch (ms_anInstanceRole[i]) {
  case INSTANCE_FIRST:
    PortInstancesSet(ms_afInstanceMatrices[ms_anInstanceGroupStart[i]],
                     ms_anInstanceGroupCount[i]);
    RenderOneNonRoad(pEntity);
    PortInstancesClear();
    break;
  case INSTANCE_COPY:
    ms_bInstanceDrawn = true;
    RenderOneNonRoad(pEntity);
    ms_bInstanceDrawn = false;
    break;
  default:
    RenderOneNonRoad(pEntity);
    break;
  }
}

void CRenderer::RenderEverythingBarRoads() {
  RwRenderStateSetValue(rwRENDERSTATEFOGENABLE, TRUE);
  RwRenderStateSetValue(rwRENDERSTATEVERTEXALPHAENABLE, TRUE);
  RwRenderStateSetValue(rwRENDERSTATECULLMODE, rwCULLMODECULLBACK);

  // a stricter alpha test outdoors, and a looser one below with the micro uzi
  // (one-off references, no names known)
  // PS2 Visuals (#5791): the PS2 keeps the alpha test as it was outdoors too,
  // softer edges on cut-out foliage and fences
  if (CGame::currArea == AREA_MAIN_MAP && !CMenuManager::GetPS2Visuals())
    RwRenderStateSetValue(rwRENDERSTATEALPHATESTFUNCTIONREF, 140);

  // perf1 (#6005): the copies of a model drawn as instances (above)
  GroupInstances();

  for (int32 i = 0; i < ms_nNoOfVisibleEntities; i++) {
    CEntity *pEntity = ms_aVisibleEntityPtrs[i];
    if (pEntity->GetIsTypeBuilding() &&
        static_cast<CAtomicModelInfo *>(
            CModelInfo::GetModelInfo(pEntity->GetModelIndex()))
            ->GetWetRoadReflection())
      continue;

    if (pEntity->GetIsTypeVehicle() ||
        (pEntity->GetIsTypePed() &&
         CVisibilityPlugins::GetClumpAlpha(pEntity->GetRwClump()) != 255)) {
      // Android assigns bUnderwater from the flag. The optimiser threads the
      // test below only through constant stores
      // (`retarget known` from each one), and a copy of the flag leaves that
      // path unthreaded with bUnderwater in a stack slot, which the original
      // hasn't, so the original stores only constants
      bool bUnderwater = false;
      if (pEntity->GetIsTypeVehicle()) {
        if (AsVehicle(pEntity)->GetBaseVehicleType() == VEHICLE_TYPE_BOAT) {
          // not from the wheel camera, from first person looking to the side,
          // or while the boat is faded
          if (!(TheCamera.Cams[TheCamera.ActiveCam].Mode ==
                    CCam::MODE_WHEELCAM ||
                (TheCamera.Cams[TheCamera.ActiveCam].Mode ==
                     CCam::MODE_1STPERSON &&
                 TheCamera.GetLookDirection() != LOOKING_FORWARD &&
                 TheCamera.GetLookDirection() != LOOKING_BEHIND) ||
                CVisibilityPlugins::GetClumpAlpha(pEntity->GetRwClump()) !=
                    255))
            bUnderwater = true;
        } else if (AsPhysical(pEntity)->m_nPhysicalFlags.bForceFullWaterCheck)
          bUnderwater = true;
      }

      if (bUnderwater) {
        if (CVisibilityPlugins::InsertEntityIntoUnderwaterList(
                pEntity,
                (ms_vecCameraPosition - pEntity->GetPosition()).Magnitude()))
          continue;
      } else {
        if (CVisibilityPlugins::InsertEntityIntoSortedList(
                pEntity,
                (ms_vecCameraPosition - pEntity->GetPosition()).Magnitude()))
          continue;
      }
    }

    // not PC's (stagetimes): the detailed overlay's render stages, a ped drawn
    // here (an opaque one) the peds' and vehicles'
    if (CPerfOverlay::StagesOn())
      CPerfOverlay::SetEntityStage(CPerfOverlay::StageOfEntity(pEntity));

    // #5749: an entity with translucent texels draws its opaque ones here, the
    // rest in RenderAlphaEdges
    RwUInt32 alphaRef = 0; // the driver writes a RwUInt32
    RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &alphaRef);
    if (RenderOpaqueTexelsFirst(
            pEntity, alphaRef,
            (ms_vecCameraPosition - pEntity->GetPosition()).Magnitude()))
      continue;
    // #5988: with PS2 Visuals, the PS2's alpha test
    if (RenderWithPS2AlphaTest(pEntity, alphaRef))
      continue;

    RenderOneNonRoadOrInstances(i);
  }

  float oldZShift = Scene.camera->zShift;
  RwCameraEndUpdate(Scene.camera);
  Scene.camera->zShift += gfLodZShift;
  RwCameraBeginUpdate(Scene.camera);

  RwUInt32 lodAlphaRef = 0; // the driver writes a RwUInt32
  RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &lodAlphaRef);
  CPerfOverlay::SetStage(PORT_STAGE_LODS); // stagetimes
  for (int32 i = 0; i < ms_nNoOfVisibleLods; i++) {
    CPerfOverlay::SetEntityStage(-1); // stagetimes: after a PS2 alpha one
    if (!RenderWithPS2AlphaTest(ms_aVisibleLodPtrs[i], lodAlphaRef))
      RenderOneNonRoad(ms_aVisibleLodPtrs[i]);
  }

  RwCameraEndUpdate(Scene.camera);
  Scene.camera->zShift = oldZShift;
  RwCameraBeginUpdate(Scene.camera);
}

void CRenderer::RenderFirstPersonVehicle() {
  if (m_pFirstPersonVehicle) {
    bool bDontDrawWindows = false;
    CPlayerPed *pPlayer = CWorld::Players[0].pPed;
    if (pPlayer->GetWeapon()->GetWeaponType() == WEAPONTYPE_MICRO_UZI) {
      bDontDrawWindows = true;
      RwRenderStateSetValue(rwRENDERSTATEALPHATESTFUNCTIONREF, 80);
    }

    RwRenderStateSetValue(rwRENDERSTATEFOGENABLE, TRUE);
    RwRenderStateSetValue(rwRENDERSTATEZWRITEENABLE, TRUE);
    RwRenderStateSetValue(rwRENDERSTATEZTESTENABLE, TRUE);
    RwRenderStateSetValue(rwRENDERSTATEVERTEXALPHAENABLE, TRUE);
    RwRenderStateSetValue(rwRENDERSTATESRCBLEND, rwBLENDSRCALPHA);
    RwRenderStateSetValue(rwRENDERSTATEDESTBLEND, rwBLENDINVSRCALPHA);

    RenderOneNonRoad(m_pFirstPersonVehicle);

    RwRenderStateSetValue(rwRENDERSTATEFOGENABLE, FALSE);

    if (bDontDrawWindows == true)
      RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, nullptr);
  }
}

void CRenderer::RenderOneRoad(CEntity *pEntity) {
  if (CPostEffects::IsVisionFXActive()) {
    CPostEffects::FilterFX_StoreAndSetDayNightBalance();
    pEntity->Render();
    CPostEffects::FilterFX_RestoreDayNightBalance();
  } else {
    pEntity->Render();
  }
}

void CRenderer::RenderOneNonRoad(CEntity *pEntity) {
  bool ResetColours;

  if (pEntity->GetIsTypePed() && AsPed(pEntity)->GetPedState() == PED_DRIVING)
    return;

  ResetColours = pEntity->SetupLighting();

  if (pEntity->GetIsTypeVehicle()) {
    CVisibilityPlugins::SetupVehicleVariables(pEntity->GetRwClump());
    CVisibilityPlugins::InitAlphaAtomicList();
    CVehicle *pVehicle = AsVehicle(pEntity);
    pVehicle->RenderDriverAndPassengers();
    pVehicle->SetupRender();
  } else if (!pEntity->m_nFlags.bBackfaceCulled) {
    RwRenderStateSetValue(rwRENDERSTATECULLMODE, rwCULLMODECULLNONE);
  }

  if (CPostEffects::IsVisionFXActive()) {
    if (CPostEffects::m_bNightVision)
      CPostEffects::NightVisionSetLights();
    if (CPostEffects::m_bInfraredVision)
      CPostEffects::InfraredVisionSetLightsForDefaultObjects();
    CPostEffects::FilterFX_StoreAndSetDayNightBalance();
    pEntity->Render();
    CPostEffects::FilterFX_RestoreDayNightBalance();
  } else {
    pEntity->Render();
  }

  if (pEntity->GetIsTypeVehicle()) {
    pEntity->m_nFlags.bImBeingRendered = true;
    CVisibilityPlugins::RenderAlphaAtomics();
    pEntity->m_nFlags.bImBeingRendered = false;
    AsVehicle(pEntity)->ResetAfterRender();
  } else if (!pEntity->m_nFlags.bBackfaceCulled) {
    RwRenderStateSetValue(rwRENDERSTATECULLMODE, rwCULLMODECULLBACK);
  }

  pEntity->RemoveLighting(ResetColours);
}

bool CEntity::SetupLighting() {
  if (m_nFlags.bLightObject) {
    ActivateDirectional();
    // libGTASA's rows put the call alone on LightMult's line (1028:24) and the
    // product in the argument (1029:49)
    float LightMult = CPointLights::GenerateLightsAffectingObject(
        &GetPosition(), nullptr, this);
    SetLightColoursForPedsCarsAndObjects(LightMult * 0.5f);
    return true;
  }
  return false;
}

void CEntity::RemoveLighting(bool reset) {
  if (reset) {
    SetAmbientColours();
    DeActivateDirectional();
    CPointLights::RemoveLightsAffectingObject();
  }
}

bool CObject::SetupLighting() {
  if (m_nPhysicalFlags.bRenderScorched) {
    WorldReplaceNormalLightsWithScorched(Scene.world, 0.18f);
    return true;
  }
  if (m_nFlags.bLightObject) {
    ActivateDirectional();
    return CRenderer::SetupVehiclePedLights(this);
  }
  return false;
}

void CObject::RemoveLighting(bool reset) {
  if (reset) {
    CRenderer::RemoveVehiclePedLights(this, reset);
    SetAmbientColours();
    DeActivateDirectional();
  }
}

inline bool CRenderer::SetupVehiclePedLights(CPhysical *pEntity) {
  float LightMult;

  CCarFXRenderer::SetFxEnvMapLightMult(1.0f);
  if (pEntity->m_nPhysicalFlags.bRenderScorched) {
    WorldReplaceNormalLightsWithScorched(Scene.world, 0.18f);
    return false;
  } else {
    CVector Temp = pEntity->GetPosition();
    pEntity->m_lightingFromPointLights = 0.0f;
    LightMult = CPointLights::GenerateLightsAffectingObject(
        &Temp, &pEntity->m_lightingFromPointLights, pEntity);
    LightMult = CMaths::MultNorm(
        LightMult, TEST_BASE_LIGHTING_VAL +
                       CMaths::MultNorm(pEntity->GetLightingFromCol(true),
                                        1.0f - TEST_BASE_LIGHTING_VAL));
  }

  CCarFXRenderer::SetFxEnvMapLightMult(LightMult);
  SetLightColoursForPedsCarsAndObjects(LightMult);
  return true;
}

void CRenderer::RemoveVehiclePedLights(CPhysical *pEntity, bool ResetColours) {
  if (!pEntity->m_nPhysicalFlags.bRenderScorched)
    CPointLights::RemoveLightsAffectingObject();
}

bool CPed::SetupLighting() {
  ActivateDirectional();
  return CRenderer::SetupVehiclePedLights(this);
}

void CPed::RemoveLighting(bool reset) {
  CRenderer::RemoveVehiclePedLights(this, reset);
  SetAmbientColours();
  DeActivateDirectional();
}

bool CVehicle::SetupLighting() {
  ActivateDirectional();
  return CRenderer::SetupVehiclePedLights(this);
}

void CVehicle::RemoveLighting(bool reset) {
  CRenderer::RemoveVehiclePedLights(this, reset);
  SetAmbientColours();
  DeActivateDirectional();
}

bool CCutsceneObject::SetupLighting() {
  ActivateDirectional();
  return CRenderer::SetupVehiclePedLights(this);
}

void CCutsceneObject::RemoveLighting(bool reset) {
  CRenderer::RemoveVehiclePedLights(this, reset);
  SetAmbientColours();
  DeActivateDirectional();
}

float CalcNewDelta(RwV2d *pStartPoint, RwV2d *pEndPoint) {
  return (pEndPoint->x - pStartPoint->x) / (pEndPoint->y - pStartPoint->y);
}

void LimitFrustumVector(CVector &vec, const CVector &origin, float minZ) {
  float ratio = (minZ - origin.z) / (vec.z - origin.z);

  vec = origin + (vec - origin) * ratio;
}

void CRenderer::ScanWorld() {
  static CVector oldCameraPosn;
  static CVector oldCameraView;
  const RwV2d *pVw = RwCameraGetViewWindow(TheCamera.m_pRwCamera);
  float farPlane = RwCameraGetFarClipPlane(static_cast<RwCamera *>(TheCamera));
  RwV3d frustumPoints[NUM_FRUSTUM_POINTS] = {
      {0.0f, 0.0f, 0.0f},
      {-pVw->x * farPlane, pVw->y * farPlane, farPlane},
      {pVw->x * farPlane, pVw->y * farPlane, farPlane},
      {pVw->x * farPlane, -pVw->y * farPlane, farPlane},
      {-pVw->x * farPlane, -pVw->y * farPlane, farPlane},
  };
  RwV2d frustumTri[5];
  RwFrame *pFrame = RwCameraGetFrame(static_cast<RwCamera *>(TheCamera));
  RwMatrix *pMatrix = RwFrameGetMatrix(pFrame);

  m_pFirstPersonVehicle = nullptr;

  CVisibilityPlugins::InitAlphaEntityList();

  CWorld::AdvanceCurrentScanCode();

  if ((TheCamera.GetPosition() - oldCameraPosn).MagnitudeSqr() < 16.0f &&
      // PC's sum, in its order: (x + z) + y
      (float)((TheCamera.m_cameraMatrix.GetForward().x * oldCameraView.x +
               TheCamera.m_cameraMatrix.GetForward().z * oldCameraView.z) +
              TheCamera.m_cameraMatrix.GetForward().y * oldCameraView.y) >
          0.98f)
    gbCameraStill = true;
  else
    gbCameraStill = false;

  oldCameraPosn = TheCamera.GetPosition();
  oldCameraView = TheCamera.m_cameraMatrix.GetForward();

  // #5729: the near scan reaches ms_fSectorScanDist, PC's SECTOR_SCAN_DIST (300
  // m) up to a Draw Distance of 1.8 (SetupDrawDistances)
  frustumPoints[5] = CVector(frustumPoints[1]) * ms_fSectorScanDist / farPlane;
  frustumPoints[6] = CVector(frustumPoints[2]) * ms_fSectorScanDist / farPlane;
  frustumPoints[7] = frustumPoints[5];
  frustumPoints[8] = frustumPoints[6];
  frustumPoints[7].x *= 0.2f;
  frustumPoints[8].x *= 0.2f;
  frustumPoints[7].y *= 0.2f;
  frustumPoints[8].y *= 0.2f;
  frustumPoints[9] = CVector(frustumPoints[3]) * ms_fSectorScanDist / farPlane;
  frustumPoints[10] = CVector(frustumPoints[4]) * ms_fSectorScanDist / farPlane;
  frustumPoints[11] = frustumPoints[9];
  frustumPoints[12] = frustumPoints[10];
  frustumPoints[11].x *= 0.2f;
  frustumPoints[12].x *= 0.2f;
  frustumPoints[11].y *= 0.2f;
  frustumPoints[12].y *= 0.2f;

  RwV3dTransformPoints(frustumPoints, frustumPoints, NUM_FRUSTUM_POINTS,
                       pMatrix);

  m_loadingPriority = false;

  {
    frustumTri[0].x = WORLD_TO_SECTOR(frustumPoints[0].x);
    frustumTri[0].y = WORLD_TO_SECTOR(frustumPoints[0].y);
    frustumTri[1].x = WORLD_TO_SECTOR(frustumPoints[5].x);
    frustumTri[1].y = WORLD_TO_SECTOR(frustumPoints[5].y);
    frustumTri[2].x = WORLD_TO_SECTOR(frustumPoints[6].x);
    frustumTri[2].y = WORLD_TO_SECTOR(frustumPoints[6].y);
    frustumTri[3].x = WORLD_TO_SECTOR(frustumPoints[9].x);
    frustumTri[3].y = WORLD_TO_SECTOR(frustumPoints[9].y);
    frustumTri[4].x = WORLD_TO_SECTOR(frustumPoints[10].x);
    frustumTri[4].y = WORLD_TO_SECTOR(frustumPoints[10].y);

    CWorldScan::ScanWorld(frustumTri, 5, ScanSectorList);
  }

  {
    frustumTri[0].x = WORLD_TO_LOD_SECTOR(frustumPoints[0].x);
    frustumTri[0].y = WORLD_TO_LOD_SECTOR(frustumPoints[0].y);
    frustumTri[1].x = WORLD_TO_LOD_SECTOR(frustumPoints[1].x);
    frustumTri[1].y = WORLD_TO_LOD_SECTOR(frustumPoints[1].y);
    frustumTri[2].x = WORLD_TO_LOD_SECTOR(frustumPoints[2].x);
    frustumTri[2].y = WORLD_TO_LOD_SECTOR(frustumPoints[2].y);
    frustumTri[3].x = WORLD_TO_LOD_SECTOR(frustumPoints[3].x);
    frustumTri[3].y = WORLD_TO_LOD_SECTOR(frustumPoints[3].y);
    frustumTri[4].x = WORLD_TO_LOD_SECTOR(frustumPoints[4].x);
    frustumTri[4].y = WORLD_TO_LOD_SECTOR(frustumPoints[4].y);

    CWorldScan::ScanWorld(frustumTri, 5, ScanBigBuildingList);
  }
}

void CRenderer::AddEntityToRenderList(CEntity *pEntity, float dist) {
  CModelInfo::GetModelInfo(pEntity->GetModelIndex())
      ->SetHasBeenPreRendered(false);

  if (pEntity->m_nFlags.bDistanceFade) {
    if (CVisibilityPlugins::InsertEntityIntoSortedList(pEntity, dist))
      return;
  } else if (pEntity->m_nFlags.bDrawLast &&
             CVisibilityPlugins::InsertEntityIntoSortedList(pEntity, dist)) {
    pEntity->m_nFlags.bDistanceFade = false;
    return;
  }

  if (pEntity->GetNumLodChildren() > 0 && !pEntity->m_nFlags.bUnderwater) {
    if (ms_nNoOfVisibleLods >=
        MAX_VISIBLE_LOD_PTRS) // #5729: PC wrote past the list
      return;
    ms_aVisibleLodPtrs[ms_nNoOfVisibleLods] = pEntity;
    ms_nNoOfVisibleLods++;
  } else {
    if (ms_nNoOfVisibleEntities >=
        MAX_VISIBLE_ENTITY_PTRS) // #5729: PC wrote past the list
      return;
    ms_aVisibleEntityPtrs[ms_nNoOfVisibleEntities] = pEntity;
    ms_nNoOfVisibleEntities++;
  }
}

// New (#5777): a traffic light's light is only registered while its pole is
// pre-rendered (CEntity::PreRender's DisplayActualLight), so it went out where
// the pole's draw range ended: the model's (CJ_TRAFFIC_LIGHT3 to 5's 60 m,
// trafficlight1's 64 m, MTraffic1 and 2's and vgsstriptlights1's 85 m) times
// TheCamera.LODDistMultiplier, 240-340 m at Draw Distance 4.0, or with
// DrawDistanceToFog where the thin pole is a few pixels in the fog
// (GetFogDrawDistance: 450-730 m on an 800 m far clip), short of its corona's
// range (CTrafficLights::GetCoronaRange: up to 1000 m). Past its draw range, a
// traffic light on screen and not occluded within its corona's range, whose
// model is loaded (for its 2d effects), shows its lights alone:
// CRenderer::PreRender calls DisplayActualLight for it, which registers its
// corona (dimmed by the fog, FogDims), its lit lens and its pool of light, each
// with its own range, without drawing the pole
void CRenderer::AddLightOnlyEntity(CEntity *pEntity, CBaseModelInfo *pModelInfo,
                                   float dist) {
  if (!CTrafficLights::IsMITrafficLight(pEntity->GetModelIndex()) ||
      !pEntity->m_nFlags.bIsVisible ||
      dist >= CTrafficLights::GetCoronaRange() ||
      ms_nNoOfLightOnlyEntities >= MAX_LIGHT_ONLY_ENTITY_PTRS)
    return;
  if (pModelInfo->GetNum2dEffects() == 0 || !pEntity->GetIsOnScreen() ||
      pEntity->IsEntityOccluded())
    return;
  ms_aLightOnlyEntityPtrs[ms_nNoOfLightOnlyEntities++] = pEntity;
}

CRenderer::VisibilityState CRenderer::SetupMapEntityVisibility(
    CEntity *pEntity, CBaseModelInfo *pModelInfo, float dist, bool doStream) {
  RwObject *pRwObject = pModelInfo->GetRwObject();
  CEntity *pLod = pEntity->GetLod();
  float fadeDist = LOD_FADE_LENGTH;
  float lodDist = CMaths::Min(pModelInfo->GetLodDistance(),
                              ms_fFarClipPlane +
                                  pModelInfo->GetColModel().GetBoundRadius());

  if (!pEntity->m_nFlags.bTunnelTransition) {
    if (!ms_bRenderTunnels && pEntity->m_nFlags.bTunnel)
      return ENTITY_INVISIBLE;
    if (!ms_bRenderOutsideTunnels && !pEntity->m_nFlags.bTunnel)
      return ENTITY_INVISIBLE;
  }

  if (pLod == nullptr) {
    float lodDistUnscaled =
        CMaths::Min(pModelInfo->GetLodDistanceUnscaled(), lodDist);
    if (lodDistUnscaled > 150.0f)
      fadeDist = (lodDistUnscaled / 15.0f) + 10.0f;
    if (pEntity->m_nFlags.bIsBIGBuilding)
      lodDist *= ms_lowLodDistScale;
  }

  lodDist = GetMapEntityDrawDistance(pEntity, pModelInfo, lodDist);
  // #5782: with DrawDistanceToFog, a fade over FogFadePercent of the range
  fadeDist = GetMapEntityFadeLength(lodDist, fadeDist);

  if (pRwObject == nullptr) {
    // #5782: not loaded, so it fades in once it is (FogFadeInMs)
    MarkEntityOutOfRange(pEntity);
    if (pLod && pLod->GetNumLodChildren() > 1 &&
        dist + fadeDist - LOD_FADE_LENGTH < lodDist) {
      AddToLodRenderList(pEntity, dist);
      return ENTITY_STREAM_MODEL;
    }
  } else if (dist + fadeDist - LOD_FADE_LENGTH < lodDist) {
    if (pEntity->GetRwObject() == nullptr) {
      pEntity->CreateRwObject();
      if (pEntity->GetRwObject() == nullptr)
        return ENTITY_INVISIBLE;
    }
    if (!pEntity->m_nFlags.bIsVisible)
      return ENTITY_INVISIBLE;
    if (pEntity->GetIsOnScreen() && !pEntity->IsEntityOccluded()) {
      // #5782: fading in (FogFadeInMs), it's drawn as while its model fades in:
      // sorted, and its LOD stays
      UpdateEntityFadeIn(pEntity);
      NoteFarthestDrawn(pEntity, pModelInfo); // #5781
      bool bOpaque = IsMapEntityOpaque(pEntity, pModelInfo);
      if (!bOpaque)
        pEntity->m_nFlags.bDistanceFade = true;
      else
        pEntity->m_nFlags.bDistanceFade = false;
      if (pLod) {
        if (bOpaque)
          pLod->AddLodChildRendered();
        if (pLod->GetNumLodChildren() > 1) {
          AddToLodRenderList(pEntity, dist);
          return ENTITY_INVISIBLE;
        }
      }
      return ENTITY_VISIBLE;
    } else {
      if (!pModelInfo->GetHasBeenPreRendered())
        pModelInfo->SetAlpha(MI_ALPHA_OPAQUE);
      pModelInfo->SetHasBeenPreRendered(false);
      return ENTITY_OFFSCREEN;
    }
  }

  if (pEntity->m_nFlags.bDontStream)
    return ENTITY_INVISIBLE;

  if (pRwObject && dist - LOD_FADE_LENGTH < lodDist) {
    if (pEntity->GetRwObject() == nullptr) {
      pEntity->CreateRwObject();
      if (pEntity->GetRwObject() == nullptr)
        return ENTITY_INVISIBLE;
    }
    if (!pEntity->m_nFlags.bIsVisible)
      return ENTITY_INVISIBLE;
    else if (pEntity->GetIsOnScreen() && !pEntity->IsEntityOccluded()) {
      UpdateEntityFadeIn(pEntity);            // #5782
      NoteFarthestDrawn(pEntity, pModelInfo); // #5781
      pEntity->m_nFlags.bDistanceFade = true;
      if (pEntity->GetLod() && pEntity->GetLod()->GetNumLodChildren() > 1) {
        AddToLodRenderList(pEntity, dist);
        return ENTITY_INVISIBLE;
      }
      AddEntityToRenderList(pEntity, dist);
      return ENTITY_INVISIBLE;
    } else {
      if (!pModelInfo->GetHasBeenPreRendered())
        pModelInfo->SetAlpha(MI_ALPHA_OPAQUE);
      pModelInfo->SetHasBeenPreRendered(false);
      return ENTITY_INVISIBLE;
    }
  }

  // #5782: out of its range (or its model not loaded, above), so it fades in
  // when it comes into it (FogFadeInMs)
  if (pRwObject) {
    MarkEntityOutOfRange(pEntity);
    AddLightOnlyEntity(pEntity, pModelInfo, dist); // #5777
  }

  if (dist - (LOD_FADE_LENGTH + (LOD_FADE_LENGTH + 10.0f)) < lodDist &&
      doStream && pEntity->m_nFlags.bIsVisible) {
    if (pEntity->GetRwObject() == nullptr)
      pEntity->CreateRwObject();
    return ENTITY_STREAM_MODEL;
  }

  return ENTITY_INVISIBLE;
}

CRenderer::VisibilityState CRenderer::SetupEntityVisibility(CEntity *pEntity,
                                                            float &dist) {
  // the early returns of ENTITY_VISIBLE below (the vehicles, the peds, the
  // draw-last ones) set no distance, and AddEntityToRenderList sorts a fading
  // entity by it: PC left the caller's last value there. The camera distance
  // for those now; the rest set their own below
  dist = (pEntity->GetPosition() - ms_vecCameraPosition).Magnitude();
  CBaseModelInfo *pModelInfo =
      CModelInfo::GetModelInfo(pEntity->GetModelIndex());
  CAtomicModelInfo *pAtomicModelInfo = pModelInfo->AsAtomicModelInfoPtr();
  int32 otherModel;
  bool doStream = true;

  if (pEntity->GetIsTypeVehicle() && !pEntity->m_nFlags.bTunnelTransition) {
    if (!ms_bRenderTunnels && pEntity->m_nFlags.bTunnel)
      return ENTITY_INVISIBLE;
    if (!ms_bRenderOutsideTunnels && !pEntity->m_nFlags.bTunnel)
      return ENTITY_INVISIBLE;
  }

  if (pAtomicModelInfo == nullptr) {
    if (pModelInfo->GetModelType() != MI_TYPE_CLUMP &&
        pModelInfo->GetModelType() != MI_TYPE_WEAPON) {
      if (FindPlayerVehicle() == pEntity) {
        if (gbFirstPersonRunThisFrame &&
            CReplay::Mode != REPLAY_MODE_PLAYBACK) {
          int32 lastCam =
              TheCamera.Cams[TheCamera.ActiveCam].DirectionWasLooking;
          if (FindPlayerVehicle()->GetBaseVehicleType() != VEHICLE_TYPE_BIKE ||
              !AsBike(FindPlayerVehicle())->m_nBikeFlags.bWheelieForCamera) {
            if (lastCam == LOOKING_FORWARD)
              return ENTITY_OFFSCREEN;
            if (pEntity->GetModelIndex() == MODEL_RHINO ||
                pEntity->GetModelIndex() == MODEL_COACH ||
                TheCamera.m_bInATunnelAndABigVehicle)
              return ENTITY_OFFSCREEN;
            if (lastCam == LOOKING_BEHIND &&
                (AsVehicle(pEntity)->pHandling->mFlags &
                 MF_NO_1STPERSON_LOOKBEHIND))
              return ENTITY_OFFSCREEN;
            if (lastCam != LOOKING_BEHIND ||
                AsVehicle(pEntity)->GetBaseVehicleType() != VEHICLE_TYPE_BOAT ||
                pEntity->GetModelIndex() == MODEL_REEFER ||
                pEntity->GetModelIndex() == MODEL_TROPIC ||
                pEntity->GetModelIndex() == MODEL_PREDATOR ||
                pEntity->GetModelIndex() == MODEL_SKIMMER) {
              m_pFirstPersonVehicle = pEntity;
              return ENTITY_OFFSCREEN;
            }
          }
        }
      }

      if (pEntity->GetRwObject() == nullptr)
        return ENTITY_INVISIBLE;
      if (!pEntity->m_nFlags.bIsVisible &&
          !(CMirrors::TypeOfMirror != CMirrors::MIRTYPE_NONE &&
            pEntity->GetModelIndex() == 0))
        return ENTITY_INVISIBLE;
      if (!pEntity->IsInCurrentArea() && pEntity->GetIsTypeVehicle())
        return ENTITY_INVISIBLE;
      if (!pEntity->GetIsOnScreen() || pEntity->IsEntityOccluded())
        return ENTITY_OFFSCREEN;
      if (pEntity->m_nFlags.bDrawLast) {
        pEntity->m_nFlags.bDistanceFade = false;
        AddEntityToRenderList(
            pEntity,
            (pEntity->GetPosition() - ms_vecCameraPosition).Magnitude());
        return ENTITY_INVISIBLE;
      }
      return ENTITY_VISIBLE;
    }
  } else if (pModelInfo->GetModelType() == MI_TYPE_TIME) {
    CTimeInfo *pTimeInfo = pModelInfo->GetTimeInfo();
    otherModel = pTimeInfo->GetOtherTimeModel();
    if (!CClock::GetIsTimeInRange(pTimeInfo->GetTimeOn(),
                                  pTimeInfo->GetTimeOff())) {
      if (otherModel == -1 ||
          CModelInfo::GetModelInfo(otherModel)->GetRwObject()) {
        pEntity->DeleteRwObject();
        return ENTITY_INVISIBLE;
      }
      doStream = false;
    } else {
      if (otherModel != -1 &&
          CModelInfo::GetModelInfo(otherModel)->GetRwObject())
        pModelInfo->SetAlpha(MI_ALPHA_OPAQUE);
    }
  } else if (pEntity->m_nFlags.bDontStream) {
    if (pEntity->GetRwObject() == nullptr)
      return ENTITY_INVISIBLE;
    if (!pEntity->m_nFlags.bIsVisible &&
        !(CMirrors::TypeOfMirror != CMirrors::MIRTYPE_NONE &&
          pEntity->GetModelIndex() == 0))
      return ENTITY_INVISIBLE;
    if (!pEntity->GetIsOnScreen() || pEntity->IsEntityOccluded())
      return ENTITY_OFFSCREEN;
    if (pEntity->m_nFlags.bDrawLast) {
      CVisibilityPlugins::InsertEntityIntoSortedList(
          pEntity, (pEntity->GetPosition() - ms_vecCameraPosition).Magnitude());
      pEntity->m_nFlags.bDistanceFade = false;
      return ENTITY_INVISIBLE;
    }
    return ENTITY_VISIBLE;
  }

  if (!pEntity->IsInCurrentArea())
    return ENTITY_INVISIBLE;

  CVector distV;
  CEntity *pLod = pEntity->GetLod();
  if (pLod)
    distV = pLod->GetPosition();
  else
    distV = pEntity->GetPosition();
  distV -= ms_vecCameraPosition;
  dist = distV.Magnitude();

  // An entity whose draw range goes past the near scan's edge fades out at the
  // edge instead of being cut off there. PC's edge is 300 m; #5729: the scan's
  // own reach, ms_fSectorScanDist, which is 300 m up to a Draw Distance of 1.8
  if (dist > ms_fSectorScanDist) {
    float lodDist = pModelInfo->GetLodDistance();
    if (ms_fSectorScanDist < lodDist && lodDist + LOD_FADE_LENGTH > dist)
      dist += lodDist - ms_fSectorScanDist;
  }

  return SetupMapEntityVisibility(pEntity, pModelInfo, dist, doStream);
}

CRenderer::VisibilityState
CRenderer::SetupBigBuildingVisibility(CEntity *pEntity, float &dist) {
  // as SetupEntityVisibility: the camera distance for the early returns
  dist = (pEntity->GetPosition() - ms_vecCameraPosition).Magnitude();
  CLodAtomicModelInfo *pModelInfo = static_cast<CLodAtomicModelInfo *>(
      CModelInfo::GetModelInfo(pEntity->GetModelIndex()));
  int32 otherModel;
  bool doStream = true;

  if (!pEntity->IsInCurrentArea())
    return ENTITY_INVISIBLE;

  if (pModelInfo->GetModelType() == MI_TYPE_TIME) {
    CTimeInfo *pTimeInfo = pModelInfo->GetTimeInfo();
    otherModel = pTimeInfo->GetOtherTimeModel();
    if (!CClock::GetIsTimeInRange(pTimeInfo->GetTimeOn(),
                                  pTimeInfo->GetTimeOff())) {
      if (otherModel == -1 ||
          CModelInfo::GetModelInfo(otherModel)->GetRwObject()) {
        pEntity->DeleteRwObject();
        return ENTITY_INVISIBLE;
      }
      doStream = false;
    } else {
      if (otherModel != -1 &&
          CModelInfo::GetModelInfo(otherModel)->GetRwObject())
        pModelInfo->SetAlpha(MI_ALPHA_OPAQUE);
    }
  } else if (pModelInfo->GetModelType() == MI_TYPE_VEHICLE) {
    if (pEntity->IsVisible() && !pEntity->IsEntityOccluded())
      return ENTITY_VISIBLE;
    return ENTITY_INVISIBLE;
  }

  CVector distV;
  CEntity *pLod = pEntity->GetLod();
  if (pLod)
    distV = pLod->GetPosition();
  else
    distV = pEntity->GetPosition();
  distV -= ms_vecCameraPosition;
  dist = distV.Magnitude();

  if (pEntity->HasLodChildBeenRendered()) {
    if (pLod)
      pLod->AddLodChildRendered();
    if (pEntity->GetNumLodChildren() > 1)
      AddToLodRenderList(pEntity, dist);
    else
      pEntity->ResetLodRenderedCounter();
    if (pEntity->GetRwObject() == nullptr)
      pEntity->CreateRwObject();
    return ENTITY_STREAM_MODEL;
  }

  VisibilityState rt =
      SetupMapEntityVisibility(pEntity, pModelInfo, dist, doStream);
  if (rt == ENTITY_VISIBLE && pEntity->GetNumLodChildren() > 1) {
    if (pLod && IsMapEntityOpaque(pEntity,
                                  pModelInfo)) // #5782: its fade in's alpha too
      pLod->AddLodChildRendered();
    AddToLodRenderList(pEntity, dist);
    return ENTITY_INVISIBLE;
  }
  return rt;
}

// libGTASA inlines this everywhere; its abstract DIE is flat, pSector declared
// first (1973) and pRSector next (1974), with GetRepeatSector inlined from 1976
// and GetSector from 1989, inside the test's arm (1986:18, body rows 1990:16
// one tab deeper). An r15c splice of this form into Android's file gives the
// same scopes and depths. ppPtrList's line is 1980; whether it is initialised
// there has no row
void CRenderer::ConstructPtrList(Int32 BlockX, Int32 BlockY) {
  CSector *pSector;
  CRepeatSector *pRSector;

  pRSector = &CWorld::GetRepeatSector(BlockX, BlockY);

  CPtrList **ppPtrList = reinterpret_cast<CPtrList **>(PC_Scratch);

  if (BlockX >= 0 && BlockY >= 0 && BlockX < NUM_SECTORS_X &&
      BlockY < NUM_SECTORS_Y) {
    pSector = &CWorld::GetSector(BlockX, BlockY);
    ppPtrList[0] = &pSector->GetOverlapBuildingPtrList();
    ppPtrList[1] = &pRSector->GetOverlapObjectPtrList();
    ppPtrList[2] = &pRSector->GetOverlapVehiclePtrList();
    ppPtrList[3] = &pRSector->GetOverlapPedPtrList();
    ppPtrList[4] = &pSector->GetOverlapDummyPtrList();
  } else {
    ppPtrList[0] = nullptr;
    ppPtrList[1] = &pRSector->GetOverlapObjectPtrList();
    ppPtrList[2] = &pRSector->GetOverlapVehiclePtrList();
    ppPtrList[3] = &pRSector->GetOverlapPedPtrList();
    ppPtrList[4] = nullptr;
  }
}

// Streaming ahead of a moving camera (#5721, #5705): sa.ini's [Game]
// StreamingLookAheadMs, how far ahead in time, 0 to 5000 (UserSettings.cpp's
// NamedKeys has the same default); 0 is PC's. Read once
#define STREAMING_LOOK_AHEAD_MS 2000
int32 CRenderer::ms_nChosenLookAhead = -1;

int32 CRenderer::GetLookAheadMs() {
  if (ms_nChosenLookAhead < 0) {
    // CUserSettings::GetNamed checks the value (UserSettings.cpp's
    // ms_aNamedKeys) and says on stderr when it can't take one
    char value[16];
    ms_nChosenLookAhead =
        CUserSettings::GetNamed("StreamingLookAheadMs", value, sizeof(value))
            ? atoi(value)
            : STREAMING_LOOK_AHEAD_MS;
  }
  return ms_nChosenLookAhead;
}

// the point RequestModelsAhead scans round: where the camera will be (real name
// unknown: ours, #5721)
CVector CRenderer::ms_vecAheadPosn;

// RequestModelsAhead's sector callback: as ScanSectorList_RequestModels, but
// for the map's entities within their draw range of the camera's place ahead,
// whose models aren't loaded, with streaming's own tests (StreamingDontDelete,
// DontStream, visible, the time of day: AddModelsToRequestList's
// ProcessEntitiesInSectorList). Real name unknown
void CRenderer::ScanPtrList_RequestModelsAhead(CPtrList &ptrList) {
  for (CPtrNode *pNode = ptrList.GetHeadPtr(); pNode;
       pNode = pNode->GetNextPtr()) {
    CEntity *pEntity = pNode->GetEntity();
    if (pEntity->GetScanCode() == CWorld::GetCurrentScanCode())
      continue;
    pEntity->SetScanCode(CWorld::GetCurrentScanCode());
    if (CStreaming::HasModelLoaded(pEntity->GetModelIndex()) ||
        pEntity->m_nFlags.bStreamingDontDelete ||
        pEntity->m_nFlags.bDontStream || !pEntity->m_nFlags.bIsVisible)
      continue;
    if (CRenderer::ShouldModelBeStreamed(pEntity, ms_vecAheadPosn,
                                         CRenderer::ms_fSectorScanDist))
      CStreaming::RequestModel(pEntity->GetModelIndex(), 0);
  }
}

void CRenderer::ScanSectorList_RequestModelsAhead(int32 BlockX, int32 BlockY) {
  if (BlockX < 0 || BlockY < 0 || BlockX >= NUM_SECTORS_X ||
      BlockY >= NUM_SECTORS_Y)
    return;
  CSector *pSector = &CWorld::GetSector(BlockX, BlockY);
  CRepeatSector *pRSector = &CWorld::GetRepeatSector(BlockX, BlockY);
  ScanPtrList_RequestModelsAhead(pSector->GetOverlapBuildingPtrList());
  ScanPtrList_RequestModelsAhead(pSector->GetOverlapDummyPtrList());
  ScanPtrList_RequestModelsAhead(pRSector->GetOverlapObjectPtrList());
}

// New (#5721, #5705): PC asks for a model only once its entity is on screen in
// a sector ScanWorld scans (within 300 m of the camera, SECTOR_SCAN_DIST) and
// within 50 m of its draw range, so moving fast, a model was asked for a
// fraction of a second before it was drawn, and one with a draw range over 300
// m not before it was due. This also asks for the models in view of where the
// camera will be StreamingLookAheadMs from now at its current speed:
// ScanWorld's sector triangle moved there, for entities within their draw range
// of that place. The speed is the camera's own (any vehicle, a cutscene's or a
// script's camera), from its movement over game time, smoothed, and taken as 0
// after a jump (a cut or a teleport). Off (0), or standing, it does nothing, as
// PC
void CRenderer::RequestModelsAhead() {
  static CVector lastPosn;
  static uint32 lastTime;
  static CVector velocity;
  CVector posn = TheCamera.GetPosition();
  uint32 time = CTimer::GetTimeInMilliseconds();
  uint32 elapsed = time - lastTime;
  int32 lookAhead = GetLookAheadMs();

  if (elapsed > 0 && elapsed < 1000) {
    CVector moved = (posn - lastPosn) / (elapsed / 1000.0f);
    // over 300 m/s is a cut or a teleport, not movement: the speed starts again
    // from it
    if (moved.MagnitudeSqr() > 300.0f * 300.0f)
      velocity = CVector(0.0f, 0.0f, 0.0f);
    else {
      // about a quarter of a second's smoothing, at any frame rate
      float blend = CMaths::Min(1.0f, elapsed / 250.0f);
      velocity = velocity * (1.0f - blend) + moved * blend;
    }
  } else if (elapsed != 0)
    velocity = CVector(0.0f, 0.0f, 0.0f);
  lastPosn = posn;
  lastTime = time;

  if (lookAhead == 0 || CStreaming::IsStreamingDisabled() ||
      CGame::currArea != AREA_MAIN_MAP)
    return;
  CVector ahead = velocity * (lookAhead / 1000.0f);
  // under 10 m ahead, what ScanWorld asks for already covers it
  if (ahead.MagnitudeSqr() < 10.0f * 10.0f)
    return;
  ms_vecAheadPosn = posn + ahead;

  // ScanWorld's triangle (the camera, then its frustum's four far corners at
  // its near scan's reach), moved ahead
  const RwV2d *pVw = RwCameraGetViewWindow(TheCamera.m_pRwCamera);
  const float reach = ms_fSectorScanDist; // #5729: SECTOR_SCAN_DIST up to a
                                          // Draw Distance of 1.8
  RwV3d points[5] = {
      {0.0f, 0.0f, 0.0f},
      {-pVw->x * reach, pVw->y * reach, reach},
      {pVw->x * reach, pVw->y * reach, reach},
      {pVw->x * reach, -pVw->y * reach, reach},
      {-pVw->x * reach, -pVw->y * reach, reach},
  };
  RwV3dTransformPoints(
      points, points, 5,
      RwFrameGetMatrix(RwCameraGetFrame(TheCamera.m_pRwCamera)));
  RwV2d tri[5];
  for (int32 i = 0; i < 5; i++) {
    tri[i].x = WORLD_TO_SECTOR(points[i].x + ahead.x);
    tri[i].y = WORLD_TO_SECTOR(points[i].y + ahead.y);
  }
  CWorld::AdvanceCurrentScanCode();
  CWorldScan::ScanWorld(tri, 5, ScanSectorList_RequestModelsAhead);
}

// Streaming while flying high (#5704): sa.ini's [Game] SkyStreaming, 1 (none or
// one it can't read) or 0. Read once
int32 CRenderer::ms_nChosenSkyStreaming = -1;

bool CRenderer::GetSkyStreaming() {
  if (ms_nChosenSkyStreaming < 0) {
    // CUserSettings::GetNamed checks the value (UserSettings.cpp's
    // ms_aNamedKeys) and says on stderr when it can't take one
    char value[16];
    ms_nChosenSkyStreaming =
        CUserSettings::GetNamed("SkyStreaming", value, sizeof(value))
            ? atoi(value)
            : 1;
  }
  return ms_nChosenSkyStreaming != 0;
}

void CRenderer::ScanSectorList(Int32 BlockX, Int32 BlockY) {
  int32 i = NUM_SCAN_LISTS;
  float DiffX, DiffY;
  VisibilityState visState;
  CPtrNode *pNode;
  float distance;
  bool bPrioritySector = false;

  // WORLD_TO_SECTOR backwards, and half a sector on: the sector's centre
  float sectorCentreX = (BlockX - 60) * 50.0f + 25.0f;
  float sectorCentreY = (BlockY - 60) * 50.0f + 25.0f;
  float diffX = sectorCentreX - ms_vecCameraPosition.x;
  float diffY = sectorCentreY - ms_vecCameraPosition.y;
  float distSqr = diffX * diffX + diffY * diffY;

  if (distSqr < 10000.0f)
    bPrioritySector = true;
  else {
    float angle = CMaths::ATan2(-diffX, diffY) - ms_fCameraHeading;
    if (CMaths::Abs(CGeneral::LimitRadianAngle(angle)) < 0.36f)
      bPrioritySector = true;
  }

  // A fix of PC's pop-in when flying high (#5704, #5705): PC asked for no
  // on-screen model at all while ms_bInTheSky was set (the player in a vehicle
  // more than 50 m over the ground and 10 m over the buildings, on the main
  // map), so anything without a LOD (trees, props) stayed blank until the plane
  // came down: about 28 entities a frame at every frame rate in a flight 80 m
  // up. Now, unless sa.ini's SkyStreaming is 0, the priority sectors (within
  // 100 m, or within 0.36 rad of the camera's heading) still ask for theirs,
  // with PC's occlusion and m_loadingPriority as they were; the rest of the
  // wide view still asks for nothing, as on PC
  bool bRequestOnScreen =
      !ms_bInTheSky || (bPrioritySector && GetSkyStreaming());

  ConstructPtrList(BlockX, BlockY);

  CPtrList **ppPtrListArray = reinterpret_cast<CPtrList **>(PC_Scratch);
  while (i--) {
    if (*ppPtrListArray != nullptr) {
      pNode = (*ppPtrListArray)->GetHeadPtr();
      while (pNode) {
        CEntity *pEntity = pNode->GetEntity();
        pNode = pNode->GetNextPtr();

        if (pEntity->GetScanCode() == CWorld::GetCurrentScanCode())
          continue;
        pEntity->SetScanCode(CWorld::GetCurrentScanCode());
        pEntity->m_nFlags.bOffscreen = false;

        visState = SetupEntityVisibility(pEntity, distance);
        switch (visState) {
        case ENTITY_STREAM_MODEL:
          if (!CStreaming::IsStreamingDisabled() && pEntity->GetIsOnScreen() &&
              bRequestOnScreen) {
            bool bPriorityEntity = false;
            if (CStreaming::HasModelLoaded(pEntity->GetModelIndex()))
              bPriorityEntity = bPrioritySector;
            else {
              if (pEntity->IsEntityOccluded() == false)
                bPriorityEntity = bPrioritySector;
              if (bPriorityEntity)
                m_loadingPriority = true;
            }
            if (bPriorityEntity || !m_loadingPriority ||
                CStreaming::GetNumberModelsRequested() < 1)
              CStreaming::RequestModel(pEntity->GetModelIndex(), 0);
          }
          break;
        case ENTITY_VISIBLE:
          AddEntityToRenderList(pEntity, distance);
          break;
        case ENTITY_INVISIBLE:
          if (!CGlass::IsObjectGlass(pEntity))
            break;
          [[fallthrough]];
        case ENTITY_OFFSCREEN:
          pEntity->m_nFlags.bOffscreen = true;
          if (pEntity->m_nFlags.bHasPreRenderEffects) {
            float DistNotVisible;
            DiffX = ms_vecCameraPosition.x - pEntity->GetPosition().x;
            DistNotVisible = 30.0f;
            if (pEntity->GetIsTypeVehicle() &&
                AsVehicle(pEntity)->m_nVehicleFlags.bAlwaysSkidMarks)
              DistNotVisible = 200.0f;
            if (DiffX > -DistNotVisible && DiffX < DistNotVisible) {
              DiffY = ms_vecCameraPosition.y - pEntity->GetPosition().y;
              if (DiffY > -DistNotVisible && DiffY < DistNotVisible) {
                if (ms_nNoOfInVisibleEntities < MAX_INVISIBLE_ENTITY_PTRS - 1) {
                  ms_aInVisibleEntityPtrs[ms_nNoOfInVisibleEntities] = pEntity;
                  ms_nNoOfInVisibleEntities++;
                }
              }
            }
          }
          break;
        }
      }
    }
    ppPtrListArray++;
  }
}

// #5721: sa.ini's [Game] StreamingBigBuildingsInView, 1 (none or one it can't
// read) or 0 (PC's). Read once
int32 CRenderer::ms_nChosenBigBuildingsInView = -1;

bool CRenderer::GetBigBuildingsInView() {
  if (ms_nChosenBigBuildingsInView < 0) {
    // CUserSettings::GetNamed checks the value (UserSettings.cpp's
    // ms_aNamedKeys) and says on stderr when it can't take one
    char value[16];
    ms_nChosenBigBuildingsInView =
        CUserSettings::GetNamed("StreamingBigBuildingsInView", value,
                                sizeof(value))
            ? atoi(value)
            : 1;
  }
  return ms_nChosenBigBuildingsInView != 0;
}

void CRenderer::ScanBigBuildingList(Int32 BlockX, Int32 BlockY) {
  if (BlockX >= 0 && BlockY >= 0 && BlockX < NUM_LOD_SECTORS_X &&
      BlockY < NUM_LOD_SECTORS_Y) {
    CPtrList *pList = &CWorld::GetLodPtrList(BlockX, BlockY);
    VisibilityState visState;
    CPtrNode *pNode = pList->GetHeadPtr();
    float distance;
    bool bPrioritySector = false;

    float sectorCentreX = LOD_SECTOR_TO_WORLD(BlockX) + 100.0f;
    float sectorCentreY = LOD_SECTOR_TO_WORLD(BlockY) + 100.0f;
    float diffX = sectorCentreX - ms_vecCameraPosition.x;
    float diffY = sectorCentreY - ms_vecCameraPosition.y;
    float distSqr = diffX * diffX + diffY * diffY;

    if (distSqr < 80000.0f)
      bPrioritySector = true;
    else {
      float angle = CMaths::ATan2(-diffX, diffY) - ms_fCameraHeading;
      if (CMaths::Abs(CGeneral::LimitRadianAngle(angle)) <= 0.7f)
        bPrioritySector = true;
    }

    for (; pNode; pNode = pNode->GetNextPtr()) {
      CEntity *pEntity = pNode->GetEntity();
      if (pEntity->GetScanCode() == CWorld::GetCurrentScanCode())
        continue;
      pEntity->SetScanCode(CWorld::GetCurrentScanCode());

      visState = SetupBigBuildingVisibility(pEntity, distance);

      switch (visState) {
      case ENTITY_STREAM_MODEL:
        // A fix of PC's distant pop-in (#5721, #5705): PC asked for a big
        // building's or a LOD's model only in a priority sector (within 283 m,
        // or within 0.7 rad of the camera's heading), so one in view further
        // off to the side stayed blank until the camera turned to it: in a 60
        // m/s drive through LS, buildings 400-900 m away with no LOD were
        // missing for up to 8 s, about 1.8 a frame. Now, unless sa.ini's
        // StreamingBigBuildingsInView is 0, one on screen is asked for wherever
        // it is; with #5719's memory budget it costs about 1 MB
        if (!CStreaming::IsStreamingDisabled() &&
            (bPrioritySector ||
             (GetBigBuildingsInView() && pEntity->GetIsOnScreen()))) {
          CStreaming::RequestModel(pEntity->GetModelIndex(), 0);
        }
        break;
      case ENTITY_VISIBLE:
        AddEntityToRenderList(pEntity, distance + 0.01f);
        pEntity->m_nFlags.bOffscreen = false;
        break;
      default:
        break;
      }
    }
  }
}

void CRenderer::ScanSectorList_RequestModels(Int32 BlockX, Int32 BlockY) {
  CSector *pSector;
  CRepeatSector *pRSector;

  if (BlockX >= 0 && BlockY >= 0 && BlockX < NUM_SECTORS_X &&
      BlockY < NUM_SECTORS_Y) {
    pRSector = &CWorld::GetRepeatSector(BlockX, BlockY);
    pSector = &CWorld::GetSector(BlockX, BlockY);

    ScanPtrList_RequestModels(pSector->GetOverlapBuildingPtrList());
    ScanPtrList_RequestModels(pSector->GetOverlapDummyPtrList());
    ScanPtrList_RequestModels(pRSector->GetOverlapObjectPtrList());
  }
}

void CRenderer::ScanPtrList_RequestModels(CPtrList &ptrList) {
  CPtrNode *pNode = ptrList.GetHeadPtr();
  while (pNode) {
    CEntity *pEntity = pNode->GetEntity();
    pNode = pNode->GetNextPtr();
    if (pEntity->GetScanCode() != CWorld::GetCurrentScanCode()) {
      pEntity->SetScanCode(CWorld::GetCurrentScanCode());
      if (ShouldModelBeStreamed(pEntity, ms_vecCameraPosition,
                                ms_fFarClipPlane))
        CStreaming::RequestModel(pEntity->GetModelIndex(), gStreamingFlags);
    }
  }
}

void CRenderer::RequestObjectsInDirection(const CVector &posn, float heading,
                                          int32 flags) {
  RwMatrix matrix;
  RwV3d xAxis = {1.0f, 0.0f, 0.0f};
  RwV3d zAxis = {0.0f, 0.0f, 1.0f};

  RwMatrixSetIdentityMacro(&matrix);
  RwMatrixRotate(&matrix, &xAxis, 90.0f, rwCOMBINEREPLACE);
  RwMatrixRotate(&matrix, &zAxis, RADTODEG(heading) + 180.0f,
                 rwCOMBINEPOSTCONCAT);
  RwMatrixTranslate(&matrix, &posn, rwCOMBINEPOSTCONCAT);

  RequestObjectsInFrustum(&matrix, STRFLAG_LOADSCENE);
}

void CRenderer::RequestObjectsInFrustum(RwMatrix *pMatrix, int32 flags) {
  const RwV2d *pVw = &TheCamera.m_pRwCamera->viewWindow;
  float farPlane = RwCameraGetFarClipPlane(static_cast<RwCamera *>(TheCamera));
  RwV3d frustumPoints[NUM_FRUSTUM_POINTS] = {
      {0.0f, 0.0f, 0.0f},
      {-pVw->x * farPlane, pVw->y * farPlane, farPlane},
      {pVw->x * farPlane, pVw->y * farPlane, farPlane},
      {pVw->x * farPlane, -pVw->y * farPlane, farPlane},
      {-pVw->x * farPlane, -pVw->y * farPlane, farPlane},
  };
  RwV2d frustumTri[4];

  CWorld::AdvanceCurrentScanCode();

  if (pMatrix == nullptr) {
    RwFrame *pFrame = RwCameraGetFrame(TheCamera.m_pRwCamera);
    pMatrix = RwFrameGetMatrix(pFrame);
  }

  ms_vecCameraPosition = *static_cast<CVector *>(&pMatrix->pos);
  ms_fFarClipPlane = SECTOR_SCAN_DIST;
  gStreamingFlags = flags;

  if (pMatrix->at.z <= 0.0f) {
    *static_cast<CVector *>(&frustumPoints[5]) =
        CVector(frustumPoints[1]) * SECTOR_SCAN_DIST / farPlane;
    *static_cast<CVector *>(&frustumPoints[6]) =
        CVector(frustumPoints[2]) * SECTOR_SCAN_DIST / farPlane;
  } else {
    *static_cast<CVector *>(&frustumPoints[5]) =
        CVector(frustumPoints[4]) * SECTOR_SCAN_DIST / farPlane;
    *static_cast<CVector *>(&frustumPoints[6]) =
        CVector(frustumPoints[3]) * SECTOR_SCAN_DIST / farPlane;
  }

  RwV3dTransformPoints(frustumPoints, frustumPoints, NUM_FRUSTUM_POINTS,
                       pMatrix);

  frustumTri[0].x = WORLD_TO_SECTOR(frustumPoints[0].x);
  frustumTri[0].y = WORLD_TO_SECTOR(frustumPoints[0].y);
  frustumTri[1].x = WORLD_TO_SECTOR(frustumPoints[5].x);
  frustumTri[1].y = WORLD_TO_SECTOR(frustumPoints[5].y);
  frustumTri[2].x = WORLD_TO_SECTOR(frustumPoints[6].x);
  frustumTri[2].y = WORLD_TO_SECTOR(frustumPoints[6].y);

  CWorldScan::ScanWorld(frustumTri, 3, ScanSectorList_RequestModels);
}

void CRenderer::ScanSectorList_ListModels(Int32 BlockX, Int32 BlockY) {
  int32 i = NUM_SCAN_LISTS;
  CPtrNode *pNode;

  ConstructPtrList(BlockX, BlockY);

  CPtrList **ppPtrListArray = reinterpret_cast<CPtrList **>(PC_Scratch);

  while (i--) {
    if (*ppPtrListArray) {
      for (pNode = (*ppPtrListArray)->GetHeadPtr(); pNode;) {
        CEntity *pEntity = pNode->GetEntity();
        pNode = pNode->GetNextPtr();
        if (pEntity->GetScanCode() != CWorld::GetCurrentScanCode()) {
          pEntity->SetScanCode(CWorld::GetCurrentScanCode());
          if (pEntity->IsInCurrentArea()) {
            *gpEntityList = pEntity;
            gpEntityList++;
          }
        }
      }
    }
    ppPtrListArray++;
  }
}

void CRenderer::ScanSectorList_ListModelsVisible(Int32 BlockX, Int32 BlockY) {
  int32 i = NUM_SCAN_LISTS;
  CPtrNode *pNode;

  ConstructPtrList(BlockX, BlockY);

  CPtrList **ppPtrListArray = reinterpret_cast<CPtrList **>(PC_Scratch);

  while (i--) {
    if (*ppPtrListArray) {
      pNode = (*ppPtrListArray)->GetHeadPtr();
      ppPtrListArray++;

      while (pNode) {
        CEntity *pEntity = pNode->GetEntity();
        pNode = pNode->GetNextPtr();

        if (pEntity->GetScanCode() != CWorld::GetCurrentScanCode()) {
          pEntity->SetScanCode(CWorld::GetCurrentScanCode());
          if (pEntity->IsInCurrentArea() && pEntity->IsVisible()) {
            *gpEntityList = pEntity;
            gpEntityList++;
          }
        }
      }
    }
  }
}

int32 CRenderer::GetObjectsInFrustum(CEntity **pEntityList, float farPlane,
                                     RwMatrix *pMatrix) {
  const RwV2d *pVw = &TheCamera.m_pRwCamera->viewWindow;
  RwV3d frustumPoints[NUM_FRUSTUM_POINTS] = {
      {0.0f, 0.0f, 0.0f},
      {-pVw->x * farPlane, pVw->y * farPlane, farPlane},
      {pVw->x * farPlane, pVw->y * farPlane, farPlane},
      {pVw->x * farPlane, -pVw->y * farPlane, farPlane},
      {-pVw->x * farPlane, -pVw->y * farPlane, farPlane},
  };
  RwV2d frustumTri[4];

  CWorld::AdvanceCurrentScanCode();

  // libGTASA's pMatrix2 has no location before the test ([+d0,+d0) and
  // [+10e,+132), r3): an r15c splice gives that only with the copy in an else
  // arm; Android's `RwMatrix *pMatrix2 = pMatrix;` adds [+a,+d0)
  RwMatrix *pMatrix2;

  if (pMatrix == nullptr) {
    RwFrame *pFrame = RwCameraGetFrame(TheCamera.m_pRwCamera);
    pMatrix2 = RwFrameGetMatrix(pFrame);
  } else
    pMatrix2 = pMatrix;

  ms_vecCameraPosition = TheCamera.GetPosition();
  ms_fFarClipPlane = SECTOR_SCAN_DIST;

  if (pMatrix2->at.z > 0.0f) {
    frustumPoints[1] = frustumPoints[4];
    frustumPoints[2] = frustumPoints[3];
  }

  RwV3dTransformPoints(frustumPoints, frustumPoints, NUM_FRUSTUM_POINTS,
                       pMatrix2);

  frustumTri[0].x = WORLD_TO_SECTOR(frustumPoints[0].x);
  frustumTri[0].y = WORLD_TO_SECTOR(frustumPoints[0].y);
  frustumTri[1].x = WORLD_TO_SECTOR(frustumPoints[1].x);
  frustumTri[1].y = WORLD_TO_SECTOR(frustumPoints[1].y);
  frustumTri[2].x = WORLD_TO_SECTOR(frustumPoints[2].x);
  frustumTri[2].y = WORLD_TO_SECTOR(frustumPoints[2].y);

  gpEntityList = pEntityList;

  if (pMatrix)
    CWorldScan::ScanWorld(frustumTri, 3, ScanSectorList_ListModels);
  else
    CWorldScan::ScanWorld(frustumTri, 3, ScanSectorList_ListModelsVisible);

  return (int32)(gpEntityList - pEntityList);
}

bool CRenderer::ShouldModelBeStreamed(CEntity *pEntity, const CVector &posn,
                                      float farPlane) {
  if (!pEntity->IsInCurrentArea())
    return false;

  CAtomicModelInfo *pModelInfo = static_cast<CAtomicModelInfo *>(
      CModelInfo::GetModelInfo(pEntity->GetModelIndex()));
  CTimeInfo *pTimeInfo = pModelInfo->GetTimeInfo();
  if (pTimeInfo && !CClock::GetIsTimeInRange(pTimeInfo->GetTimeOn(),
                                             pTimeInfo->GetTimeOff()))
    return false;

  CVector distV = pEntity->GetPosition();
  float dist;

  distV -= posn;
  dist = distV.Magnitude();
  if (dist > farPlane + pEntity->GetBoundRadius())
    return false;
  if (pModelInfo->GetLodDistance() > dist)
    return true;
  // #5729: as SetupMapEntityVisibility, with DrawDistanceToFog everything is
  // drawn up to the far clip
  if (GetFogDrawDistance(pEntity, pModelInfo->GetColModel().GetBoundRadius()) >
      dist)
    return true;
  return false;
}

EntityInfo *CRenderer::GetLodRenderListBase() {
  // #5729: a list of its own; PC's was in PC_Scratch from
  // LOD_RENDER_LIST_START, room for 1021 entries (and on a 64-bit build, with
  // EntityInfo twice the size, its end was PC_Scratch's)
  static EntityInfo lodRenderList[MAX_LOD_RENDER_LIST];
  return lodRenderList;
}

EntityInfo *CRenderer::GetLodDontRenderListBase() {
  return reinterpret_cast<EntityInfo *>(PC_Scratch) +
         LOD_DONT_RENDER_LIST_START;
}

void CRenderer::ResetLodRenderLists() {
  ms_pLodRenderList = GetLodRenderListBase();
  ms_pLodDontRenderList = GetLodDontRenderListBase();
}

void CRenderer::AddToLodRenderList(CEntity *pEntity, float dist) {
  if (ms_pLodRenderList >=
      GetLodRenderListBase() + MAX_LOD_RENDER_LIST) // #5729: full
    return;
  ms_pLodRenderList->pEntity = pEntity;
  ms_pLodRenderList->dist = dist;
  ms_pLodRenderList++;
}

void CRenderer::AddToLodDontRenderList(CEntity *pEntity, float dist) {
  ms_pLodDontRenderList->pEntity = pEntity;
  ms_pLodDontRenderList->dist = dist;
  ms_pLodDontRenderList++;
}

void CRenderer::ProcessLodRenderLists() {
  EntityInfo *pDoRenderList;
  CEntity *pEntity;
  CEntity *pLod;
  bool bAction;

  pDoRenderList = GetLodRenderListBase();
  while (pDoRenderList != ms_pLodRenderList) {
    pEntity = pDoRenderList->pEntity;
    if (pEntity) {
      if (!pEntity->m_nFlags.bIsVisible) {
        pEntity->ResetLodRenderedCounter();
        pDoRenderList->pEntity = nullptr;
      }
    }
    pDoRenderList++;
  }

  do {
    bAction = false;
    pDoRenderList = GetLodRenderListBase();
    while (pDoRenderList != ms_pLodRenderList) {
      pEntity = pDoRenderList->pEntity;
      if (pEntity) {
        if (pEntity->GetNumLodChildren() > 0 &&
            pEntity->GetNumLodChildrenRendered() ==
                pEntity->GetNumLodChildren()) {
          pEntity->ResetLodRenderedCounter();
          pDoRenderList->pEntity = nullptr;
          bAction = true;
          pDoRenderList++;
          continue;
        }

        pLod = pEntity->GetLod();
        if (pLod) {
          CBaseModelInfo *pModelInfo =
              CModelInfo::GetModelInfo(pEntity->GetModelIndex());
          // #5782: or fading in (FogFadeInMs)
          if (!IsMapEntityOpaque(pEntity, pModelInfo) &&
              pLod->CanLodChildRender() && pLod->m_nFlags.bDisplayedSuperLowLOD)
            pLod->ResetLodRenderedCounter();
          if (pEntity->GetRwObject() == nullptr) {
            if (pLod->m_nFlags.bDisplayedSuperLowLOD)
              pLod->SetLodChildCannotRender();
            pDoRenderList->pEntity = nullptr;
            pEntity->ResetLodRenderedCounter();
            CStreaming::RequestModel(pEntity->GetModelIndex(), 0);
          }
        }
      }
      pDoRenderList++;
    }
  } while (bAction);

  pDoRenderList = GetLodRenderListBase();
  while (pDoRenderList != ms_pLodRenderList) {
    pEntity = pDoRenderList->pEntity;
    if (pEntity) {
      if (pEntity->GetNumLodChildrenRendered() > 0) {
        pEntity->m_nFlags.bDisplayedSuperLowLOD = false;
        pEntity->ResetLodRenderedCounter();
        pDoRenderList->pEntity = nullptr;
      }
    }
    pDoRenderList++;
  }

  pDoRenderList = GetLodRenderListBase();
  while (pDoRenderList != ms_pLodRenderList) {
    pEntity = pDoRenderList->pEntity;
    if (pEntity) {
      if (!pEntity->CanLodChildRender() ||
          pEntity->GetNumLodChildrenRendered() == 0) {
        CBaseModelInfo *pModelInfo =
            CModelInfo::GetModelInfo(pEntity->GetModelIndex());
        pEntity->m_nFlags.bDisplayedSuperLowLOD = true;
        if (!IsMapEntityOpaque(pEntity,
                               pModelInfo)) // #5782: or fading in (FogFadeInMs)
          pEntity->m_nFlags.bDistanceFade = true;
        AddEntityToRenderList(pEntity, pDoRenderList->dist);
      }
      pEntity->ResetLodRenderedCounter();
    }
    pDoRenderList++;
  }
}
