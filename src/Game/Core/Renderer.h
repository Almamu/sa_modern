// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Maths/Vector.h"
#include "dma.h"
#include <rwplcore.h>

class CBaseModelInfo;
class CEntity;
class CPhysical;
class CPtrList;
struct RpAtomic;
struct RpClump;
struct RpGeometry;
struct RpMaterial;
struct EntityInfo;

// the render lists' sizes (ms_aVisibleEntityPtrs, ms_aVisibleLodPtrs,
// ms_aVisibleSuperLodPtrs and ms_aInVisibleEntityPtrs, the off-screen entities
// whose pre-render effects still run) #5729: 8000 each, PC's 1000 times eight,
// for a Draw Distance up to 4.0 and DrawDistanceToFog; PC wrote past a full
// list. Full, AddEntityToRenderList leaves out what doesn't fit
#define MAX_VISIBLE_ENTITY_PTRS 8000 // real name unknown
#define MAX_VISIBLE_LOD_PTRS 8000    // real name unknown
// #5729: the LOD render list's size (PC's was what PC_Scratch had room for:
// 1021 entries); full, AddToLodRenderList leaves out what doesn't fit
#define MAX_LOD_RENDER_LIST 8192 // ours
// #6063: the super-LOD list (PC's 50; nothing in PC fills it) and the
// off-screen list (PC's 150: the entities with pre-render effects within 30 m
// of the camera, 200 m for a vehicle that always leaves skid marks; full,
// ScanSectorList leaves out the rest, and their effects stop)
#define MAX_VISIBLE_SUPERLOD_PTRS 512  // real name unknown
#define MAX_INVISIBLE_ENTITY_PTRS 1024 // real name unknown
// new (#5777): ms_aLightOnlyEntityPtrs' size, the traffic lights past their
// poles' draw range whose lights still show
#define MAX_LIGHT_ONLY_ENTITY_PTRS 512

class CRenderer {
public:
  static CVector ms_vecCameraPosition;
  static float ms_fCameraHeading;
  static float ms_fFarClipPlane;
  static bool ms_bRenderOutsideTunnels;
  static bool ms_bRenderTunnels;

protected:
  static float ms_lodDistScale;

public:
  static void SetLodDistanceScale(float scale) { ms_lodDistScale = scale; }
  static float GetLodDistanceScale() { return ms_lodDistScale; }
  // new (#5729): Renderer.cpp's SetupDrawDistances has their comment
  static float ms_fSectorScanDist;
  static float ms_fFogDrawDist;
  static float ms_fFogPixelScale;
  static float GetFogDrawDistance() { return ms_fFogDrawDist; }
  static float GetFogDrawDistance(CEntity *pEntity, float boundRadius);
  static float GetMapEntityDrawDistance(CEntity *pEntity,
                                        CBaseModelInfo *pModelInfo,
                                        float lodDist);
  // new (#5782): Renderer.cpp's SetupDrawDistances has their comment
  static float ms_fFogDrawPixels;
  static float ms_fFarthestDrawn; // #5781: Renderer.cpp's NoteFarthestDrawn
  static void NoteFarthestDrawn(CEntity *pEntity, CBaseModelInfo *pModelInfo);
  static float GetMapEntityFadeLength(float lodDist, float fadeDist);
  static void MarkEntityOutOfRange(CEntity *pEntity);
  static void TakeEntityFadeIn(CEntity *pFrom, CEntity *pTo);
  static int32 UpdateEntityFadeIn(CEntity *pEntity);
  static int32 GetEntityFadeInAlpha(CEntity *pEntity);
  static bool IsMapEntityOpaque(CEntity *pEntity, CBaseModelInfo *pModelInfo);
  // #5729: how much further out than PC the map's streamed IPLs are loaded
  // (CIplStore::SetIplsRequired)
  static float ms_fIplLoadMargin;
  static float GetIplLoadMargin() { return ms_fIplLoadMargin; }
  static void SetupDrawDistances();
  // #5783: sa.ini's [Display] DrawDistanceToFog, Display > Graphics' Draw Into
  // Fog row
  static bool GetDrawToFog();
  static void SetDrawToFog(bool on);
  // new (#5777): the map's lights' ranges with the Draw Distance setting;
  // Renderer.cpp has their comment
  static float GetLightRangeScale();
  static float GetFogVisibility(float dist);
  // #6075: the render lists' entries, for the performance overlay
  static int32 GetNoOfVisibleEntities() { return ms_nNoOfVisibleEntities; }
  static int32 GetNoOfVisibleLods() { return ms_nNoOfVisibleLods; }
  static int32 GetNoOfInVisibleEntities() { return ms_nNoOfInVisibleEntities; }
  // new (smap7, #6025): the render lists' entries, for the shadow map's
  // casters (what the scene draws this frame)
  static CEntity *GetVisibleEntity(int32 i) { return ms_aVisibleEntityPtrs[i]; }
  static CEntity *GetVisibleLod(int32 i) { return ms_aVisibleLodPtrs[i]; }
  static int32 GetNoOfVisibleSuperLods() { return ms_nNoOfVisibleSuperLods; }
  static CEntity *GetVisibleSuperLod(int32 i) {
    return ms_aVisibleSuperLodPtrs[i];
  }
  // #5781: the far plane past the fog's end while the scene is drawn, for
  // RenderScene (Main.cpp, with their comment); sa.ini's DrawBeyondFarClip
  static void BeginFarClipBeyondFog();
  static void EndFarClipBeyondFog();

protected:
  static int32 ms_nNoOfVisibleEntities;
  static int32 ms_nNoOfVisibleLods;
  static int32 ms_nNoOfVisibleSuperLods;
  static int32 ms_nNoOfInVisibleEntities;
  static CEntity *ms_aVisibleEntityPtrs[MAX_VISIBLE_ENTITY_PTRS];
  static CEntity *ms_aVisibleLodPtrs[MAX_VISIBLE_LOD_PTRS];
  static CEntity *ms_aVisibleSuperLodPtrs[MAX_VISIBLE_SUPERLOD_PTRS];
  static CEntity *ms_aInVisibleEntityPtrs[MAX_INVISIBLE_ENTITY_PTRS];
  // new (#5777): SetupMapEntityVisibility's AddLightOnlyEntity has their
  // comment
  static int32 ms_nNoOfLightOnlyEntities;
  static CEntity *ms_aLightOnlyEntityPtrs[MAX_LIGHT_ONLY_ENTITY_PTRS];
  static void AddLightOnlyEntity(CEntity *pEntity, CBaseModelInfo *pModelInfo,
                                 float dist);
  static bool m_loadingPriority;

protected:
  static bool ms_bInTheSky;
  static CEntity *m_pFirstPersonVehicle;
  static float ms_lowLodDistScale;
  static EntityInfo *ms_pLodRenderList;
  static EntityInfo *ms_pLodDontRenderList;

public:
  // IsLoadingPriority ahead of SetIsLoadingPriority, as libGTASA declares them
  // (renderer.h:112, :113) and as the original's copies in streaming.cpp's run
  // come out (407360, then 407370) (#3750, phi)
  static bool IsLoadingPriority() { return m_loadingPriority; }
  static void SetIsLoadingPriority(bool pri) { m_loadingPriority = pri; }
  static float GetLowLodDistanceScale() { return ms_lowLodDistScale; }
  static void Init();
  static void Shutdown();
  static void ConstructRenderList();
  static void PreRender();
  static void RenderRoads();
  static void RenderEverythingBarRoads();
  static void RenderFadingInEntities();
  static void RenderAlphaEdges(); // #5749: real names unknown, new
  static bool RenderOpaqueTexelsFirst(CEntity *pEntity, uint32 alphaRef,
                                      float dist);
  // #5988: PS2 Visuals' alpha test, the PS2's (real names unknown, new)
  static bool RenderWithPS2AlphaTest(CEntity *pEntity, uint32 alphaRef);
  static bool IsDrawingPS2AlphaTest();
  // perf1 (#6005), not PC's: RenderEverythingBarRoads' copies of a model drawn
  // as instances (Renderer.cpp): the groups, an entity's draw, and whether
  // CEntity::Render leaves out the atomic of a copy its group's first draws
  static void GroupInstances();
  static void RenderOneNonRoadOrInstances(int32 i);
  static bool IsInstanceDrawn();
  static void RenderAtomicPS2Alpha(RpAtomic *pAtomic);
  static void RenderClumpOpaqueFirst(RpClump *pClump); // #5988, new
  static void RenderFadingInUnderwaterEntities();
  static void RenderFirstPersonVehicle();
  static void RenderOneRoad(CEntity *pEntity);
  static void RenderOneNonRoad(CEntity *pEntity);
  static bool SetupVehiclePedLights(CPhysical *pEntity);
  static void RemoveVehiclePedLights(CPhysical *pEntity, bool ResetColours);
  static void RequestObjectsInDirection(const CVector &posn, float heading,
                                        int32 flags);
  static void RequestObjectsInFrustum(RwMatrix *pMatrix, int32 flags);
  static int32 GetObjectsInFrustum(CEntity **pEntityList, float farPlane,
                                   RwMatrix *pMatrix);
  enum VisibilityState {
    ENTITY_INVISIBLE,
    ENTITY_VISIBLE,
    ENTITY_OFFSCREEN,
    ENTITY_STREAM_MODEL,
  };
  static CRenderer::VisibilityState SetupEntityVisibility(CEntity *pEntity,
                                                          float &dist);
  static CRenderer::VisibilityState SetupBigBuildingVisibility(CEntity *pEntity,
                                                               float &dist);
  static CRenderer::VisibilityState
  SetupMapEntityVisibility(CEntity *pEntity, CBaseModelInfo *pModelInfo,
                           float dist, bool doStream);
  static bool ShouldModelBeStreamed(CEntity *pEntity, const CVector &posn,
                                    float farPlane);
  static void RequestModelsAhead(); // new (#5721): Renderer.cpp has its comment
protected:
  static void AddEntityToRenderList(CEntity *pEntity, float dist);
  static void ScanWorld();
  static void ConstructPtrList(Int32 BlockX, Int32 BlockY);
  static void ScanSectorList(Int32 BlockX, Int32 BlockY);
  static void ScanSectorList_RequestModels(Int32 BlockX, Int32 BlockY);
  static void ScanPtrList_RequestModels(CPtrList &ptrList);
  static void ScanSectorList_ListModels(Int32 BlockX, Int32 BlockY);
  static void ScanSectorList_ListModelsVisible(Int32 BlockX, Int32 BlockY);
  static void ScanBigBuildingList(Int32 BlockX, Int32 BlockY);
  static EntityInfo *GetLodRenderListBase();
  static EntityInfo *GetLodDontRenderListBase();
  static void ResetLodRenderLists();
  static void AddToLodRenderList(CEntity *pEntity, float dist);
  static void AddToLodDontRenderList(CEntity *pEntity, float dist);
  static void ProcessLodRenderLists();

private:
  // sa_modern's, not PC's: Renderer.cpp says more at each. sa.ini's settings,
  // -1 until read (DrawDistanceToFog, FogFadeInMs, FogFadePercent,
  // FogDrawPixels, FixAlphaEdges, StreamingLookAheadMs, SkyStreaming,
  // BigBuildingsInView); #5782's fade-ins; the alpha edges' two passes; the
  // PS2 alpha test; the instanced draws; #5721's streaming ahead
  static int32 ms_nChosenDrawToFog;
  static int32 ms_nChosenFogFadeInMs;
  static int32 ms_nChosenFogFadePercent;
  static int32 ms_nChosenFogDrawPixels;
  static int32 GetFogSetting(int32 &chosen, const char *name, int32 byDefault,
                             int32 highest);
  struct EntityFadeIn;
  static EntityFadeIn *ms_pBuildingFadeIns;
  static EntityFadeIn *ms_pObjectFadeIns;
  static EntityFadeIn *ms_pDummyFadeIns;
  static uint32 ms_nFadeInCutFrame;
  static uint32 ms_nFadeInCutTime;
  static void CheckFadeInCut();
  static EntityFadeIn *FindEntityFadeIn(CEntity *pEntity);
  static int32 ms_nChosenFixAlphaEdges;
  static bool GetFixAlphaEdges();
  static RpMaterial *HasTranslucentMaterialCB(RpMaterial *pMaterial,
                                              void *pData);
  static bool DrawsAlphaEdgesLast(CEntity *pEntity, RwUInt32 alphaRef,
                                  float dist);
  struct AlphaEdgesEntry;
  static AlphaEdgesEntry ms_aAlphaEdgesList[MAX_VISIBLE_ENTITY_PTRS];
  static int32 ms_nNumAlphaEdges;
  static int AlphaEdgesFarthestFirst(const void *a, const void *b);
  static void RenderAlphaEdgesEntity(CEntity *pEntity);
  static bool AlphaEdgesCoverage();
  static bool ms_bDrawingPS2AlphaTest;
  static RwUInt32 ms_nPS2AlphaFaintRef;
  static bool AtomicHasTranslucentMaterial(RpAtomic *pAtomic);
  static RpAtomic *ClumpHasTranslucentMaterialCB(RpAtomic *pAtomic,
                                                 void *pData);
  static bool DrawsPS2AlphaTest(CEntity *pEntity, RwUInt32 alphaRef);
  static RpMaterial *MaterialCanBeFaintCB(RpMaterial *pMaterial, void *pData);
  static bool GeometryPrelitOpaque(RpGeometry *pGeometry);
  static void RenderAtomicTwoAlphaPasses(RpAtomic *pAtomic, RwUInt32 depthRef,
                                         RwUInt32 faintRef);
  static RpAtomic *RenderClumpAtomicPassCB(RpAtomic *pAtomic, void *pData);
  struct InstanceCandidate;
  static uint8 ms_anInstanceRole[MAX_VISIBLE_ENTITY_PTRS];
  static int32 ms_anInstanceGroupStart[MAX_VISIBLE_ENTITY_PTRS];
  static int32 ms_anInstanceGroupCount[MAX_VISIBLE_ENTITY_PTRS];
  static RwReal ms_afInstanceMatrices[MAX_VISIBLE_ENTITY_PTRS][16];
  static InstanceCandidate ms_aInstanceCandidates[MAX_VISIBLE_ENTITY_PTRS];
  static bool ms_bInstanceDrawn;
  static RpMaterial *HasMatFXCB(RpMaterial *pMaterial, void *pData);
  static RpAtomic *InstanceableAtomic(CEntity *pEntity);
  static int InstanceCandidateOrder(const void *a, const void *b);
  static bool SameInstanceKey(const InstanceCandidate &a,
                              const InstanceCandidate &b);
  static int32 ms_nChosenLookAhead;
  static int32 GetLookAheadMs();
  static CVector ms_vecAheadPosn;
  static void ScanPtrList_RequestModelsAhead(CPtrList &ptrList);
  static void ScanSectorList_RequestModelsAhead(int32 BlockX, int32 BlockY);
  static int32 ms_nChosenSkyStreaming;
  static bool GetSkyStreaming();
  static int32 ms_nChosenBigBuildingsInView;
  static bool GetBigBuildingsInView();
  // #5781 (Main.cpp): sa.ini's DrawBeyondFarClip, -1 until read
  static int32 ms_nChosenDrawBeyondFarClip;
  static bool GetDrawBeyondFarClip();
};
