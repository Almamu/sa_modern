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
class CPed;
class CPtrNode;
struct RpAtomic;
struct RpGeometry;
struct RwCamera;
struct RwRaster;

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

  // the far cascades (1-3; cascade 0 is the box)
  static constexpr int32 NUM_FAR_CASCADES = 3;
  // each level's atlas (ShadowMap.cpp's VERY_HIGH_LAYOUT and HIGH_LAYOUT)
  struct LevelLayout {
    int32 atlasWidth, atlasHeight;
    int32 farSize[NUM_FAR_CASCADES];
    int32 farX[NUM_FAR_CASCADES], farY[NUM_FAR_CASCADES];
    float farSpacing[NUM_FAR_CASCADES];
    bool near; // the near cascade, at NEAR_X, NEAR_Y
  };

private:
  static constexpr int32 MAX_COVERED_LODS = 16384;
  // the world's casters gathered at once (a far cascade's whole scan, so its
  // LODs are sorted out at the end)
  static constexpr int32 MAX_STATIC_CASTERS = 32768;
  static constexpr int32 MAX_INSTANCES = 1024; // a set's most (RWMBR's
                                               // RQ_INSTANCE_MAX)
  static constexpr int32 RINGS_SIZE = 3 * 16 + 4 + 4 + 12 + 4;
  struct FarCascade {
    RwCamera *pCamera;
    bool bValid;       // drawn, outdoors
    float fHalf;       // its half width
    CVector vecCentre; // its centre
    CVector vecWanted; // its sphere's centre, unsnapped, when it was drawn
    float aMatrix[16]; // the world to its clip space
  };
  // the world's casters drawn as one atomic each (buildings, dummies,
  // objects: the trees and props among them), gathered by the scan and drawn
  // by geometry, the copies of a model as instances where the renderer draws
  // them (PortInstancesSet, as CRenderer::GroupInstances does for the scene)
  struct StaticCaster {
    RpGeometry *pGeometry;
    RpAtomic *pAtomic;
    CEntity *pLodEntity; // the LOD it is, in a far pass, else null
  };

  static RwCamera *CreateMapCamera(float half, float depth);
  static void DestroyMapCamera(RwCamera *&camera);
  static bool CreateCamera(bool veryHigh);
  static float SmoothStep(float from, float to, float x);
  static float FindLight(CVector &toLight, float &litLevel);
  static CVector PlaceMapCamera(RwCamera *camera, float half, float ahead,
                                int32 size, float depth,
                                const float *depthAlong);
  static CVector PlaceSphereCamera(RwCamera *camera, const CVector &centre,
                                   float half, int32 size, float depth);
  static float FogReach();
  static void FitSlices();
  static void PlaceBox(const CVector &toLight);
  static bool InBox(const CVector &centre, float radius);
  static RpAtomic *RenderCasterAtomicCB(RpAtomic *atomic, void *data);
  static void RenderCasterObject(CEntity *pEntity);
  static void RenderCasterPed(CPed *pPed);
  static int CompareStaticCasters(const void *a, const void *b);
  static int CompareEntityPointers(const void *a, const void *b);
  static void RenderStaticCasters();
  static void GatherDrawn();
  static bool IsDrawnNow(CEntity *pEntity);
  static void FindPairedTimeModels();
  static int CompareModelIndices(const void *a, const void *b);
  static bool IsPairedTimeModel(int32 modelIndex);
  static bool IsFlatOverlayModel(CEntity *pEntity);
  static bool IsCasterModel(CEntity *pEntity);
  static void RenderCasterList(CPtrNode *pNode);
  static void RenderCasters(const CVector &toLight);
  static bool IsPlayerCaster(CEntity *pEntity);
  static void RenderInteriorCasters();
  static bool RenderMap(RwCamera *camera, const CVector &centre, float half,
                        float depth, int32 x, int32 y, int32 size,
                        int32 farIndex, float *matrix, const CVector &toLight);
  static void MultiplyMatrices(const float *a, const float *b, float *out);
  static void InvertAffine(const float *m, float *out);
  static void FarReceiverMatrix(const float *farClip, float *out);
  static bool RenderFarCascades(const CVector &toLight);
  static void SetFarReceivers();

  static int32 ms_nCastersDrawn;     // this frame's passes'
  static int32 ms_nCastersLastFrame; // the last frame's
  static RwCamera *ms_pCamera;       // the box's (cascade 0)
  static RwCamera *ms_pNearCamera;   // the near cascade's
  static RwRaster *ms_pRaster;       // the atlas
  static bool ms_bVeryHigh; // the atlas's level (Very High's, else High's)
  static const LevelLayout *ms_pLayout;
  static uint32 ms_nFrame; // High's turns
  static bool ms_bOn;
  static bool ms_bReceiving;
  // the box and the light's axes
  static CVector ms_vecCentre, ms_vecRight, ms_vecUp, ms_vecAt;
  static CVector ms_vecNearCentre; // the near box
  static CVector ms_vecBoxCentre;  // the box being drawn (any cascade's)
  static float ms_fBoxHalf;        // and its half width
  static float ms_fMainHalf; // the box's (cascade 0's) half width this frame
  static float ms_aMatrix[16];
  static float ms_aNearMatrix[16];
  static float ms_aParams[4];
  static float ms_aLight[4];
  static float ms_aCascade[4];
  static float ms_fBoxDepth; // the box being drawn's depth each side of its
                             // centre
  // every cascade casts what the scene draws there (the user's test of the
  // far rings: shadows far out that flickered and stepped as the sun moved,
  // whatever the resolution; and of the cascades, flying a jetpack: a
  // building whose detailed model hadn't streamed in yet showed as its LOD
  // without a shadow near the camera, until it did). A building whose
  // detailed model is loaded casts itself and its LOD doesn't (with
  // DrawDistanceToFog the scene draws a loaded model out to the fog); a LOD
  // casts only where none of its children is loaded. The rings had a loaded
  // LOD cast in place of its children, and its coarse ground, a little above
  // or below the detailed ground drawn there, shadowed it in streaks at a low
  // sun. ms_apCoveredLods: the LODs with a loaded child this pass, sorted out
  // at its end
  static bool ms_bFarthest; // the pass is the farthest cascade's: the
                            // buildings and the LODs alone
  static CEntity *ms_apCoveredLods[MAX_COVERED_LODS];
  static int32 ms_nCoveredLods;
  static FarCascade ms_aFarCascades[NUM_FAR_CASCADES];
  // the receivers' (RQShader.h): each far cascade's matrix from the box's
  // coordinates to its own (ShadowRing0-2), the biases (ShadowRings: cascade
  // 1's in xy, cascade 2's in zw; ShadowRings2: cascade 3's in xy, the box's
  // depth range over its width, 1 / the atlas's height), the far cascades'
  // squares (ShadowTile0-2: x, y, size) and the near cascade's
  // (ShadowNearTile)
  static float ms_aRings[RINGS_SIZE];
  // the four slices of the view (0 the box's) and their bounding spheres
  // (FitSlices)
  static float ms_aSliceFar[NUM_FAR_CASCADES + 1];
  static CVector ms_aSliceCentre[NUM_FAR_CASCADES + 1];
  static float ms_aSliceRadius[NUM_FAR_CASCADES + 1];
  static StaticCaster ms_aStaticCasters[MAX_STATIC_CASTERS];
  static int32 ms_nStaticCasters;
  static float ms_aInstanceMatrices[MAX_INSTANCES][16];
  static CEntity *ms_apDrawn[]; // the render lists' entities (GatherDrawn)
  static int32 ms_nDrawn;
  // the timed models that another one's CTimeInfo names as its other time
  // model (a day or night swap's second half), sorted (FindPairedTimeModels);
  // -1 until they're found
  static constexpr int32 MAX_PAIRED_TIME_MODELS = 1024;
  static int16 ms_anPairedTimeModels[MAX_PAIRED_TIME_MODELS];
  static int32 ms_nPairedTimeModels;
};
