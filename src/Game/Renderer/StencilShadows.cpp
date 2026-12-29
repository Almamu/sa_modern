/* PC only: the stencil shadows, which Android doesn't have, so all of this is
   written from the asm, and the names are made up unless a label gave them */

// the original's file defines d3d8.h's 12 IIDs at 87275c-87281c, after its
// plain .rdata (MAX_HORIZ_MOUSE_ACCEL and handlingMgr.h's constants) and before
// birds.cpp's, in its .rdata's run: the DirectX 9.0b SDK's d3d8.h read under
// INITGUID gives exactly those, in that order, and as cl writes the file's
// plain .rdata where its last member is, ahead of the game's headers. windows.h
// comes in ahead of <initguid.h>, or its own headers' GUIDs would be made too,
// and its MoveMemory macro would rename CMemoryMgr's (controllerconfig.h's
// #undef). dxguid.lib has the same GUIDs, which LINK would pull and put among
// the libraries' data sa_modern leaves out d3d8.h, which the Windows SDK
// doesn't have: nothing here uses it, it was only read for where the original's
// GUIDs are
#ifndef PLATFORM_LINUX // the Linux port defines no DirectX GUIDs
                       // (docs/linux-port.md)
#include <windows.h>

#include <initguid.h>
#undef MoveMemory
#endif
#include <rpworld.h>
#include <rwcore.h>

#include "../Collision/ColModel.h"
#include "../Collision/ColPoint.h"
#include "../Collision/ColTriangle.h"
#include "../Core/Camera.h"
#include "../Core/Entity.h"
#include "../Core/Pools.h"
#include "../Core/PtrList.h"
#include "../Core/Sector.h"
#include "../Core/TimeCycle.h"
#include "../Core/World.h"
#include "../Effects/fx.h"
#include "../Maths/Maths.h"
#include "../Maths/Vector.h"
#include "../ModelInfo/BaseModelInfo.h"
#include "../ModelInfo/ModelInfo.h"
#include "../ModelInfo/VehicleModelInfo.h"
#include "../Objects/Object.h"
#include "../RwStuff/MemoryMgr.h"
#include "../RwStuff/setup.h"
#include "../Vehicles/Bike.h"
#include "../Vehicles/Heli.h"
#include "../Vehicles/Vehicle.h"
#include "../Vehicles/handlingMgr.h"
#include "../skeleton/skeleton.h"
#include "Sprite.h"
#include "color.h"
#include "sprite2d.h"

#include <algorithm>

// LittleTest
#include "../Core/Pad.h"

// The numbers left bare in this file (#4452) are the shadow volumes' geometry:
// a triangle's 3 corners and 3 edges, a quad's 6 vertices (two triangles) and
// its 4 corners as subscripts, and the colours' components and alphas, written
// as literals by Android too.

// The stencil shadows' constants, here with CStencilShadowObject, which only
// this file knows (StencilShadows.h, which this file doesn't include, only
// declares what other units call). All PC only, so all names are made up the
// shadow objects, and their m_nType: a building's or object's shadow, or a
// vehicle's
#define MAX_STENCIL_SHADOW_OBJECTS 64  // real name unknown
#define STENCIL_SHADOW_TYPE_BUILDING 1 // real name unknown
#define STENCIL_SHADOW_TYPE_VEHICLE 2  // real name unknown
// the frame buffer depth (bits) the stencil shadows need
#define STENCIL_SHADOW_MIN_RASTER_DEPTH 32 // real name unknown
// how far a volume is pushed away from the light: a plane's or heli's, any
// other vehicle's, and a building's
#define STENCIL_SHADOW_FLYING_EXTRUDE 40.0f   // real name unknown
#define STENCIL_SHADOW_VEHICLE_EXTRUDE 5.0f   // real name unknown
#define STENCIL_SHADOW_BUILDING_EXTRUDE 60.0f // real name unknown
// the distance from the centre the entities get their shadows within, and its
// square
#define STENCIL_SHADOW_RANGE 50.0f       // real name unknown
#define STENCIL_SHADOW_RANGE_SQR 2500.0f // real name unknown

/* An entity's shadow, kept in one of two lists: the free ones and the ones in
 * use */
class CStencilShadowObject {
public:
  CEntity *m_pOwner;
  Int16 m_nNumShadowTriangles;
  UInt8
      m_nType; /* STENCIL_SHADOW_TYPE_BUILDING or STENCIL_SHADOW_TYPE_VEHICLE */
  Int32 m_nMaxVertices;
  Int32 m_nNumVertices;
  CVector *m_pVertices;
  CStencilShadowObject *m_pNext;
  CStencilShadowObject *m_pPrev;
  // #5788: a building's volume, how far each point of its shadow mesh is pushed
  // (in light vectors), each to the first surface on its way (or its floor,
  // m_fExtrudeFloorZ); worked out for the light and position below, from point
  // m_nNextExtrude on
  float *m_pExtrudes;
  Int32 m_nNumExtrudes;
  Int32 m_nNextExtrude;
  bool m_bExtrudesReady;
  float m_fExtrudeFloorZ;
  CVector m_vecExtrudeLight;
  CVector m_vecExtrudePos;
  // #5948: a vehicle's shadow mesh closed where it's open, the triangles that
  // fill its holes (FindStencilShadowMeshCaps), after its own
  CColTriangle *m_pCapTriangles;
  Int32 m_nNumCapTriangles;

  CStencilShadowObject();
  ~CStencilShadowObject();
  CStencilShadowObject *Init(CEntity *pEntity, UInt8 type);
  void Shutdown();
};

// the original's file works out Camera.h and handlingMgr.h's constants at
// startup (854aa0-854b40, #383), and then constructs these (854b60)
CStencilShadowObject aStencilShadowObjects[MAX_STENCIL_SHADOW_OBJECTS];

// The file's plain globals, defined last to first as the original's .bss has
// them (c6a168-c6a17c)
struct CStencilShadowEdge;
CVector *pointOut;
CVector *pointIn;
CStencilShadowEdge *pStencilShadowEdges;
CStencilShadowObject *pStencilShadowObjects;
CStencilShadowObject *pFreeStencilShadowObjects;

RwV3d vecStencilShadowLightDirection = {1.0f, 1.0f, -2.0f};

/* A shadow's silhouette edges, while it's built: pairs of indices into pointOut
 */
struct CStencilShadowEdge {
  UInt16 m_nVertex1;
  UInt16 m_nVertex2;
};

CStencilShadowObject::CStencilShadowObject() {}

CStencilShadowObject::~CStencilShadowObject() {}

// real name unknown: named from what it does (PC only): empties the temporary
// buffers (was sub_70F8F0)
void ResetStencilShadowBuffers() {
  TempBufferIndicesStored = 0;
  TempBufferVerticesStored = 0;
}

// real name unknown: named from what it does (PC only): takes indices from the
// temporary buffer (was sub_70F900)
RwImVertexIndex *AllocStencilShadowIndices(Int32 *pFirstIndex,
                                           Int32 numIndices) {
  RwImVertexIndex *pIndices =
      &TempBufferRenderIndexList[TempBufferIndicesStored];

  *pFirstIndex = TempBufferIndicesStored;
  TempBufferIndicesStored += numIndices;
  return pIndices;
}

// real name unknown: named from what it does (PC only): takes vertices from the
// temporary buffer (was sub_70F930)
RwIm3DVertex *AllocStencilShadowVertices(Int32 numVertices) {
  RwIm3DVertex *pVertices = &TempVertexBuffer.m_3d[TempBufferVerticesStored];
  TempBufferVerticesStored += numVertices;
  return pVertices;
}

/* True for an object that's invisible, has exploded or has been shattered. The
   three flags are read into bools first, as the original's shift-and-test of
   each shows; tested straight in the return, cl tests the bits in place
   (2026-11-18) */
// real name unknown: named from what it does (PC only) (was sub_70F950)
inline bool IsStencilShadowCasterHidden(CEntity *pEntity) {
  if (pEntity->GetIsTypeObject()) {
    CObject *pObject = (CObject *)pEntity;
    bool bInvisible = !pEntity->GetIsVisible();
    bool bExploded = pObject->m_nObjectFlags.bHasExploded;
    bool bShattered = pObject->m_nObjectFlags.bHasBeenShattered;
    return bInvisible || bExploded || bShattered;
  }
  return false;
}

// real name unknown: named from what it does (PC only): medium effects quality
// or better and a 32-bit raster (was sub_70f9b0)
inline bool AreStencilShadowsEnabled() {
  bool bEnabled = false;

  if (g_fx.GetFxQuality() >= FX_QUALITY_MEDIUM &&
      RwRasterGetDepth(RwCameraGetRaster(Scene.camera)) >=
          STENCIL_SHADOW_MIN_RASTER_DEPTH)
    bEnabled = true;
  return bEnabled;
}
#if defined(__GNUC__) || defined(__clang__)
// the other units' calls (Shadows.cpp, specialfx.cpp) take cl's out-of-line
// copy of the inline (70f9b0); clang and gcc emit one only where a use isn't
// inlined, so the port (and modern.py's clang link at -O2, #4714) takes its
// address
static bool (*const portAreStencilShadowsEnabled)()
    __attribute__((used)) = AreStencilShadowsEnabled;
#elif defined(_MSC_VER)
// the IDE projects' Normal build (MSVC, #4839): a modern cl emits the copy only
// where it's needed too, and has no attribute that keeps an unused object, so
// the pointer that takes its address has external linkage instead
extern bool (*const portAreStencilShadowsEnabled)();
bool (*const portAreStencilShadowsEnabled)() = AreStencilShadowsEnabled;
#endif

// real name unknown: named from what it does (PC only): clears the stencil and
// puts every stencil shadow object on the free list, ShutdownStencilShadows'
// counterpart (was InitUnknownRenderingSubsystem)
bool InitStencilShadows() {
  RwD3D9SetStencilClear(0);
  pFreeStencilShadowObjects = aStencilShadowObjects;
  pStencilShadowObjects = nullptr;
  for (Int32 i = 0; i < MAX_STENCIL_SHADOW_OBJECTS; i++) {
    CStencilShadowObject *pObject = &aStencilShadowObjects[i];

    pObject->m_pOwner = nullptr;
    pObject->m_nNumShadowTriangles = 0;
    pObject->m_nType = 0;
    pObject->m_nNumVertices = 0;
    pObject->m_nMaxVertices = 0;
    pObject->m_pVertices = nullptr;
    if (i == 0)
      pObject->m_pPrev = nullptr;
    else
      pObject->m_pPrev = &aStencilShadowObjects[i - 1];
    if (i == MAX_STENCIL_SHADOW_OBJECTS - 1)
      pObject->m_pNext = nullptr;
    else
      pObject->m_pNext = &aStencilShadowObjects[i + 1];
  }
  return true;
}

/* Adds edge a-b to the silhouette, or takes it out if it's there already: an
   edge two triangles facing the light share isn't on it */
// real name unknown: named from what it does (PC only): adds or takes out a
// silhouette edge (was sub_70fa70)
static void AddStencilShadowEdge(CStencilShadowEdge *pEdges, UInt16 *pNumEdges,
                                 UInt16 a, UInt16 b) {
  for (Int32 i = 0; i < *pNumEdges; i++) {
    if ((pEdges[i].m_nVertex1 == a && pEdges[i].m_nVertex2 == b) ||
        (pEdges[i].m_nVertex1 == b && pEdges[i].m_nVertex2 == a)) {
      if (*pNumEdges > 1) {
        pEdges[i].m_nVertex1 = pEdges[*pNumEdges - 1].m_nVertex1;
        pEdges[i].m_nVertex2 = pEdges[*pNumEdges - 1].m_nVertex2;
      }
      (*pNumEdges)--;
      return;
    }
  }
  pEdges[*pNumEdges].m_nVertex1 = a;
  pEdges[*pNumEdges].m_nVertex2 = b;
  (*pNumEdges)++;
}

// Fix (#5948): a stencil shadow is drawn depth-fail (RenderStencilShadows),
// which only works for a closed volume, and the volume is only closed if the
// shadow mesh it's built from is. Some vehicles' shadow meshes (in their
// models' collision) have holes: the Dune's is open where its cab meets its
// cargo box, a 2.1 x 2.0 m rectangle, and its volume leaked there: a dark or
// light square over whatever was in front of where the hole fell, walls and
// the Dune itself included. PC, the only version with stencil shadows, has the
// same mesh. Each hole is now closed once, when the vehicle gets its shadow:
// the mesh's open edges (an edge only one triangle has, the other way round
// from none) are followed around each hole, and the hole is filled with a fan
// of triangles wound the other way, a start picked whose fan has no flat
// triangle. A mesh whose open edges don't make simple loops (a point on two
// holes, or triangles wound the wrong way) is left as it was. Returns the
// number of triangles, in *ppCaps (CMemoryMgr's), or 0. sa_modern's own
static Int32 FindStencilShadowMeshCaps(const CCollisionData *pColData,
                                       CColTriangle **ppCaps) {
  *ppCaps = nullptr;
  Int32 numTriangles = pColData->m_nNoOfShadTriangles;
  Int32 numPoints = pColData->m_nNoOfShadTriangleVerts;
  if (numTriangles <= 0 || numPoints <= 0)
    return 0;

  // every edge as its triangle has it, (from << 16) | to, sorted
  Int32 numEdges = numTriangles * 3;
  UInt32 *pEdges = (UInt32 *)CMemoryMgr::Malloc(numEdges * sizeof(UInt32), 0);
  for (Int32 i = 0; i < numTriangles; i++) {
    const CColTriangle &triangle = pColData->m_pShadTriangleArray[i];
    pEdges[i * 3 + 0] = ((UInt32)triangle.m_nIndex1 << 16) | triangle.m_nIndex2;
    pEdges[i * 3 + 1] = ((UInt32)triangle.m_nIndex2 << 16) | triangle.m_nIndex3;
    pEdges[i * 3 + 2] = ((UInt32)triangle.m_nIndex3 << 16) | triangle.m_nIndex1;
  }
  std::sort(pEdges, pEdges + numEdges);
  auto hasEdge = [&](UInt32 edge) {
    return std::binary_search(pEdges, pEdges + numEdges, edge);
  };

  // each point's open edge out of it (the point it goes to + 1, 0 for none)
  Int32 *pNext = (Int32 *)CMemoryMgr::Malloc(numPoints * sizeof(Int32), 0);
  Int32 *pIncoming = (Int32 *)CMemoryMgr::Malloc(numPoints * sizeof(Int32), 0);
  for (Int32 i = 0; i < numPoints; i++)
    pNext[i] = pIncoming[i] = 0;
  bool bSimple = true;
  Int32 numOpen = 0;
  for (Int32 i = 0; i < numEdges && bSimple; i++) {
    UInt32 edge = pEdges[i];
    UInt32 from = edge >> 16, to = edge & 0xFFFF;
    bool bTwice = (i > 0 && pEdges[i - 1] == edge) ||
                  (i + 1 < numEdges && pEdges[i + 1] == edge);
    bool bReversed = hasEdge((to << 16) | from);
    if (bReversed && !bTwice)
      continue;
    if (bTwice || from == to || from >= (UInt32)numPoints ||
        to >= (UInt32)numPoints || pNext[from] || pIncoming[to])
      bSimple = false; // wound the wrong way, or a point on two holes
    else {
      pNext[from] = to + 1;
      pIncoming[to] = 1;
      numOpen++;
    }
  }

  CColTriangle *pCaps = nullptr;
  Int32 numCaps = 0;
  if (bSimple && numOpen > 0) {
    for (Int32 i = 0; i < numPoints && bSimple; i++)
      if (pNext[i] && !pIncoming[i])
        bSimple = false;
    Int32 *pLoop = (Int32 *)CMemoryMgr::Malloc(numOpen * sizeof(Int32), 0);
    CVector *pLoopPoints =
        (CVector *)CMemoryMgr::Malloc(numOpen * sizeof(CVector), 0);
    pCaps =
        (CColTriangle *)CMemoryMgr::Malloc(numOpen * sizeof(CColTriangle), 0);
    for (Int32 i = 0; i < numPoints && bSimple; i++) {
      if (!pNext[i])
        continue;
      // around the hole, back to where it started
      Int32 length = 0;
      Int32 v = i;
      do {
        if (length >= numOpen || !pNext[v]) {
          bSimple = false;
          break;
        }
        pLoop[length] = v;
        pLoopPoints[length] = CVector(0.0f, 0.0f, 0.0f);
        pColData->GetShadTrianglePoint(pLoopPoints[length], v);
        length++;
        v = pNext[v] - 1;
      } while (v != i);
      for (Int32 k = 0; k < length; k++)
        pNext[pLoop[k]] = 0; // followed
      if (!bSimple || length < 3)
        continue;
      // the fan from loop point `start`: (start, k + 1, k), against the loop's
      // way round; the first start whose triangles all have an area
      Int32 start = 0;
      for (Int32 s = 0; s < length; s++) {
        bool bFlat = false;
        for (Int32 k = 1; k < length - 1 && !bFlat; k++) {
          CVector a = pLoopPoints[s];
          CVector b = pLoopPoints[(s + k) % length];
          CVector c = pLoopPoints[(s + k + 1) % length];
          CVector normal;
          normal.FromCross(b - a, c - a);
          bFlat = normal.MagnitudeSqr() < 1.0e-6f;
        }
        if (!bFlat) {
          start = s;
          break;
        }
      }
      for (Int32 k = 1; k < length - 1; k++)
        pCaps[numCaps++].Set(pLoop[start], pLoop[(start + k + 1) % length],
                             pLoop[(start + k) % length], 0, 0);
    }
    CMemoryMgr::Free(pLoopPoints);
    CMemoryMgr::Free(pLoop);
  }
  CMemoryMgr::Free(pIncoming);
  CMemoryMgr::Free(pNext);
  CMemoryMgr::Free(pEdges);

  if (!bSimple || numCaps == 0) {
    if (pCaps)
      CMemoryMgr::Free(pCaps);
    return 0;
  }
  *ppCaps = pCaps;
  return numCaps;
}

/* Builds a vehicle's shadow volume from its collision model's shadow mesh: the
   triangles facing the light as they are, the others pushed away from it, and
   the silhouette's edges joining the two */
// (frame2, 2026-11-15) The original's frame, read slot by slot with
// frame-model.py original, is sorted by references per byte only if the
// triangle's three points are one object (vecC alone, 500, sits below
// vecWorldA's 750) and the edge loop's two points share its slot as one 48-byte
// object (38 references over 48 bytes, 791, between the key-1000 slots and
// vecWorld's 750): the arrays below. The rest: vecOrigin and vecTip in a block
// of their own (not EH alias-live, so they share with vecFarA/vecFarC), each
// loop with its own index (two slots in the original), the far points computed
// A, B, C (the original's slots by computation order) and stored A, C, B,
// numTriangles before pEdges and the point pointers before numPoints (the order
// of their four stores), and the vertex count's `+= 3` in both arms (the jump
// optimiser merges the tails, so the add isn't scheduled into the loop test).
// The 48-byte object is the edge's quad, its four corners in one array: the two
// points, then each one pushed away from the light (fm4, 2026-11-19, #2611),
// where two separate far points left vec[2] and vec[3] unused. Both orders of
// the far corners give the same bytes; the index order (vec[2] from vec[0],
// vec[3] from vec[1]) is kept. real name unknown: named from what it does (PC
// only) (was sub_70fae0)
bool BuildVehicleStencilShadowVolume(CStencilShadowObject *pObject,
                                     const CVector &vecCentre) {
  CEntity *pEntity = pObject->m_pOwner;
  float fExtrude;

  if (pEntity->GetIsTypeVehicle() &&
      (((CVehicle *)pEntity)->GetVehicleType() == VEHICLE_TYPE_PLANE ||
       ((CVehicle *)pEntity)->GetVehicleType() == VEHICLE_TYPE_HELI))
    fExtrude = STENCIL_SHADOW_FLYING_EXTRUDE;
  else
    fExtrude = STENCIL_SHADOW_VEHICLE_EXTRUDE;

  CCollisionData *pColData = pEntity->GetColModel().GetCollisionData();

  if (!pColData)
    return false;
  if (pColData->m_nNoOfShadTriangles != pObject->m_nNumShadowTriangles)
    return false;

  CMatrix *pMatrix = &pEntity->GetMatrix();

  if (pEntity->GetIsTypeVehicle() &&
      ((CVehicle *)pEntity)->GetBaseVehicleType() == VEHICLE_TYPE_BIKE) {
    ((CBike *)pEntity)->CalculateLeanMatrix();
    pMatrix = &((CBike *)pEntity)->m_LeanMatrix;
  }

  CMatrix invMatrix;

  Invert(*pMatrix, invMatrix);

  CVector vecLight = vecStencilShadowLightDirection;
  CVector vecLocalLight;
  {
    CVector vecOrigin(0.0f, 0.0f, 0.0f);
    CVector vecTip = vecStencilShadowLightDirection;

    vecOrigin = invMatrix * vecOrigin;
    vecTip = invMatrix * vecTip;

    vecLocalLight = vecTip - vecOrigin;
  }
  Int32 numTriangles = pObject->m_nNumShadowTriangles;
  CStencilShadowEdge *pEdges = pStencilShadowEdges;
  UInt16 numEdges;

  pObject->m_nNumVertices = 0;
  numEdges = 0;
  CVector *pPointsIn = pointIn;
  CVector *pPointsOut = pointOut;
  Int32 numPoints = pColData->m_nNoOfShadTriangleVerts;

  for (Int32 i = 0; i < numPoints; i++)
    pColData->GetShadTrianglePoint(pPointsIn[i], i);
  TransformPoints(pPointsOut, numPoints, *pMatrix, pPointsIn);

  // #5948: the triangles that close the mesh's holes come after its own
  for (Int32 i = 0; i < numTriangles + pObject->m_nNumCapTriangles; i++) {
    CColTriangle &triangle = i < numTriangles
                                 ? pColData->m_pShadTriangleArray[i]
                                 : pObject->m_pCapTriangles[i - numTriangles];
    UInt16 a = triangle.m_nIndex1;
    UInt16 b = triangle.m_nIndex2;
    UInt16 c = triangle.m_nIndex3;
    CVector vecIn[3];
    CVector vecWorld[3];

    vecIn[0] = pPointsIn[a];
    vecIn[1] = pPointsIn[b];
    vecIn[2] = pPointsIn[c];
    vecWorld[0] = pPointsOut[a];
    vecWorld[1] = pPointsOut[b];
    vecWorld[2] = pPointsOut[c];
    CVector vecAB = vecIn[1] - vecIn[0];
    CVector vecAC = vecIn[2] - vecIn[0];
    CVector vecNormal;

    vecNormal.FromCross(vecAB, vecAC);

    if (DotProduct(vecNormal, vecLocalLight) >= 0.0f) {
      AddStencilShadowEdge(pEdges, &numEdges, a, b);
      AddStencilShadowEdge(pEdges, &numEdges, b, c);
      AddStencilShadowEdge(pEdges, &numEdges, c, a);
      if (pObject->m_nNumVertices + 3 >= pObject->m_nMaxVertices)
        break;
      CVector *pVertices = &pObject->m_pVertices[pObject->m_nNumVertices];

      *pVertices++ = vecWorld[0];
      *pVertices++ = vecWorld[2];
      *pVertices = vecWorld[1];
      pObject->m_nNumVertices += 3;
    } else {
      CVector vecFarA = vecWorld[0] + vecLight * fExtrude;
      CVector vecFarB = vecWorld[1] + vecLight * fExtrude;
      CVector vecFarC = vecWorld[2] + vecLight * fExtrude;

      if (pObject->m_nNumVertices + 3 >= pObject->m_nMaxVertices)
        break;
      CVector *pVertices = &pObject->m_pVertices[pObject->m_nNumVertices];

      *pVertices++ = vecFarA;
      *pVertices++ = vecFarC;
      *pVertices = vecFarB;
      pObject->m_nNumVertices += 3;
    }
  }

  for (Int32 i = 0; i < numEdges; i++) {
    UInt16 vertex1 = pEdges[i].m_nVertex1;
    UInt16 vertex2 = pEdges[i].m_nVertex2;
    CVector vec[4];

    vec[0] = pPointsOut[vertex1];
    vec[1] = pPointsOut[vertex2];
    vec[2] = vec[0] + vecLight * fExtrude;
    vec[3] = vec[1] + vecLight * fExtrude;

    if (pObject->m_nNumVertices + 6 >= pObject->m_nMaxVertices)
      break;
    CVector *pVertices = &pObject->m_pVertices[pObject->m_nNumVertices];

    *pVertices++ = vec[0];
    *pVertices++ = vec[1];
    *pVertices++ = vec[2];
    *pVertices++ = vec[1];
    *pVertices++ = vec[3];
    *pVertices = vec[2];
    pObject->m_nNumVertices += 6;
  }
  return true;
}

/* The same for a building or an object, pushed 60 away from the light */
// Fix (#5788): PC pushes a building's or object's shadow volume 60 times the
// light vector away from it (about 150 m, 90 m down), and a stencil shadow
// darkens everything inside its volume, whatever is in between: the fences,
// lamp posts and trees of the park on top of San Fierro's Queens tunnel put
// their shadows on the tunnel's walls and road 16 m below, through the park's
// ground. Each point of the shadow mesh is now pushed only to a little past the
// first building or ground on its way (a line along the light, the object
// itself left out), never further than PC pushed it: a shadow lands on the
// first surface under it, as one would, all the way down a slope and over a
// roof's edge, and stops there. How far past is measured too: a second line
// goes on from that surface to the next one, and the point ends halfway between
// them (1.5 m at most), inside what it hit. So the end never reaches through a
// thin wall, roof, parapet or slab into the space beyond it, where the volume's
// end would darken whatever is there. A line that starts inside something (a
// foot sunk in the ground) meets that thing's far side first, from behind: the
// point ends just before it. A point never ends short of the object's floor
// (#5804's end: 2 m under the lowest point of its shadow mesh, or under the
// ground beneath the mesh's middle if lower), and one whose line meets nothing
// in that length, or isn't worked out yet, ends there. A line that meets
// nothing runs under the ground all the way: it starts in the ground (a trunk
// sunk into a slope, a foot between a path's collision and the ground's under
// it) or slips in through a seam in the collision at a kerb or a model's edge
// just after it starts. The lengths are kept per object and worked out again
// only when the light turns or the object moves, a few hundred lines a frame at
// most.
#define STENCIL_SHADOW_RAY_MARGIN                                              \
  1.5f // the most the volume goes on past the surface it reaches (metres)
#define STENCIL_SHADOW_RAY_INSIDE                                              \
  0.05f // metres short of a surface met from behind a point ends
#define STENCIL_SHADOW_RAY_BACKUP                                              \
  1.0f // metres a line starts back towards the light (a foot sunk in the
       // ground)
#define STENCIL_SHADOW_RAYS_PER_FRAME 128 // lines a frame, all objects together
#define STENCIL_SHADOW_RAY_LIGHT_COS                                           \
  0.9995f // the light turning more than this (about 1.8 degrees) works them out
          // again
#define STENCIL_SHADOW_RAY_MOVE_SQR                                            \
  (0.05f * 0.05f) // the object moving more than this (5 cm) too
#define STENCIL_SHADOW_FLOOR_MARGIN                                            \
  2.0f // how far under the object's floor a point with no surface on its line
       // ends
static Int32 nStencilShadowRaysLeft;

// how far (in light vectors) a point goes to end at the object's floor, never
// further than PC's length
static float FloorBuildingShadowPoint(const CVector &vecPoint,
                                      const CVector &vecLight, float fFloorZ) {
  if (vecLight.z >= 0.0f)
    return STENCIL_SHADOW_BUILDING_EXTRUDE;
  return MIN(STENCIL_SHADOW_BUILDING_EXTRUDE,
             MAX(vecPoint.z - fFloorZ, 0.0f) / -vecLight.z);
}

// the object's floor: STENCIL_SHADOW_FLOOR_MARGIN under the lowest point of its
// shadow mesh, or under the ground beneath the mesh's middle if lower (wires
// and signs, which don't reach the ground)
static float FindBuildingShadowFloor(const CVector *pPoints, Int32 numPoints) {
  if (numPoints <= 0)
    return 0.0f;
  float fFloorZ = pPoints[0].z;
  CVector vecMiddle(0.0f, 0.0f, 0.0f);
  for (Int32 i = 0; i < numPoints; i++) {
    fFloorZ = MIN(fFloorZ, pPoints[i].z);
    vecMiddle += pPoints[i];
  }
  vecMiddle /= (float)numPoints;
  bool bFoundGround = false;
  float fGroundZ = CWorld::FindGroundZFor3DCoord(
      vecMiddle.x, vecMiddle.y, fFloorZ + STENCIL_SHADOW_FLOOR_MARGIN,
      &bFoundGround, nullptr);
  if (bFoundGround)
    fFloorZ = MIN(fFloorZ, fGroundZ);
  return fFloorZ - STENCIL_SHADOW_FLOOR_MARGIN;
}

static float CastBuildingShadowPoint(CEntity *pOwner, const CVector &vecPoint,
                                     const CVector &vecLight, float fFloorZ) {
  const float fLightLength = vecLight.Magnitude();
  if (fLightLength <= 0.0f)
    return FloorBuildingShadowPoint(vecPoint, vecLight, fFloorZ);
  const CVector vecUnit = vecLight / fLightLength;
  const CVector vecStart = vecPoint - vecUnit * STENCIL_SHADOW_RAY_BACKUP;
  const CVector vecEnd = vecPoint + vecLight * STENCIL_SHADOW_BUILDING_EXTRUDE;
  CColPoint colPoint;
  CEntity *pHitEntity = nullptr;
  CEntity *pOldIgnore = CWorld::pIgnoreEntity;
  CWorld::pIgnoreEntity = pOwner;
  bool bHit = CWorld::ProcessLineOfSight(vecStart, vecEnd, colPoint, pHitEntity,
                                         true, false, false, false, false, true,
                                         false, false);
  if (!bHit) {
    CWorld::pIgnoreEntity = pOldIgnore;
    return FloorBuildingShadowPoint(vecPoint, vecLight, fFloorZ);
  }
  float fDistance = DotProduct(colPoint.GetPosition() - vecPoint, vecUnit);
  if (DotProduct(colPoint.GetNormal(), vecUnit) > 0.0f)
    fDistance -= STENCIL_SHADOW_RAY_INSIDE; // met from behind: the line started
                                            // inside it
  else {
    // halfway to where the line leaves what it hit (the next surface it meets
    // from behind; another one met from the front on the way, a road laid on
    // the ground, is gone through): inside it, however thin it is
    CVector vecFrom = colPoint.GetPosition() + vecUnit * 0.02f;
    const CVector vecLast =
        colPoint.GetPosition() + vecUnit * (2.0f * STENCIL_SHADOW_RAY_MARGIN);
    float fMargin = STENCIL_SHADOW_RAY_MARGIN;
    for (Int32 i = 0; i < 3; i++) {
      CColPoint nextPoint;
      CEntity *pNextEntity = nullptr;
      if (!CWorld::ProcessLineOfSight(vecFrom, vecLast, nextPoint, pNextEntity,
                                      true, false, false, false, false, true,
                                      false, false))
        break;
      nStencilShadowRaysLeft--;
      if (DotProduct(nextPoint.GetNormal(), vecUnit) > 0.0f) {
        fMargin = MIN(fMargin, DotProduct(nextPoint.GetPosition() -
                                              colPoint.GetPosition(),
                                          vecUnit) *
                                   0.5f);
        break;
      }
      vecFrom = nextPoint.GetPosition() + vecUnit * 0.02f;
    }
    nStencilShadowRaysLeft--;
    fDistance += fMargin;
  }
  CWorld::pIgnoreEntity = pOldIgnore;
  // never shorter than the floor's end: a long thin object's shadow mesh has
  // points only at its ends (an overhead cable's, at the poles it hangs from,
  // whose lines meet the poles), and the volume between them is a straight join
  // of those ends, so it has to reach the ground the whole object is over, not
  // just what its ends meet
  return MAX(
      MIN(MAX(fDistance, 0.0f) / fLightLength, STENCIL_SHADOW_BUILDING_EXTRUDE),
      FloorBuildingShadowPoint(vecPoint, vecLight, fFloorZ));
}

// the object's lengths, one for each point of its shadow mesh: those not worked
// out yet end at its floor
static void UpdateBuildingShadowExtrudes(CStencilShadowObject *pObject,
                                         const CVector *pPoints,
                                         Int32 numPoints,
                                         const CVector &vecLight) {
  CEntity *pEntity = pObject->m_pOwner;
  bool bRestart = false;
  if (pObject->m_nNumExtrudes != numPoints || !pObject->m_pExtrudes) {
    if (pObject->m_pExtrudes)
      CMemoryMgr::Free(pObject->m_pExtrudes);
    pObject->m_pExtrudes =
        (float *)CMemoryMgr::Malloc(MAX(numPoints, 1) * sizeof(float), 0);
    pObject->m_nNumExtrudes = numPoints;
    pObject->m_bExtrudesReady = false;
    bRestart = true;
  } else if (pObject->m_nNextExtrude >= numPoints) {
    CVector vecOld = pObject->m_vecExtrudeLight;
    CVector vecNew = vecLight;
    vecOld.Normalise();
    vecNew.Normalise();
    bRestart =
        DotProduct(vecOld, vecNew) < STENCIL_SHADOW_RAY_LIGHT_COS ||
        (pEntity->GetPosition() - pObject->m_vecExtrudePos).MagnitudeSqr() >
            STENCIL_SHADOW_RAY_MOVE_SQR;
  }
  if (bRestart) {
    pObject->m_nNextExtrude = 0;
    pObject->m_vecExtrudeLight = vecLight;
    pObject->m_vecExtrudePos = pEntity->GetPosition();
    pObject->m_fExtrudeFloorZ = FindBuildingShadowFloor(pPoints, numPoints);
    // a new set: until a point's line is cast it ends at the floor (#5804's
    // look), so the shadow is there from the start; a set worked out again
    // keeps its old lengths meanwhile
    if (!pObject->m_bExtrudesReady)
      for (Int32 i = 0; i < numPoints; i++)
        pObject->m_pExtrudes[i] = FloorBuildingShadowPoint(
            pPoints[i], vecLight, pObject->m_fExtrudeFloorZ);
    pObject->m_bExtrudesReady = true;
  }
  while (pObject->m_nNextExtrude < numPoints && nStencilShadowRaysLeft > 0) {
    pObject->m_pExtrudes[pObject->m_nNextExtrude] =
        CastBuildingShadowPoint(pEntity, pPoints[pObject->m_nNextExtrude],
                                vecLight, pObject->m_fExtrudeFloorZ);
    pObject->m_nNextExtrude++;
    nStencilShadowRaysLeft--;
  }
}

bool someShittyCrash_afterCarBlownUp(CStencilShadowObject *pObject,
                                     const CVector &vecCentre) {
  CEntity *pEntity = pObject->m_pOwner;

  CCollisionData *pColData = pEntity->GetColModel().GetCollisionData();

  if (!pColData)
    return false;
  if (pColData->m_nNoOfShadTriangles != pObject->m_nNumShadowTriangles)
    return false;

  CMatrix *pMatrix = &pEntity->GetMatrix();

  CMatrix invMatrix;

  Invert(*pMatrix, invMatrix);

  CVector vecLight = vecStencilShadowLightDirection;
  CVector vecLocalLight;
  {
    CVector vecOrigin(0.0f, 0.0f, 0.0f);
    CVector vecTip = vecStencilShadowLightDirection;

    vecOrigin = invMatrix * vecOrigin;
    vecTip = invMatrix * vecTip;

    vecLocalLight = vecTip - vecOrigin;
  }
  Int32 numTriangles = pObject->m_nNumShadowTriangles;
  CStencilShadowEdge *pEdges = pStencilShadowEdges;
  UInt16 numEdges;

  pObject->m_nNumVertices = 0;
  numEdges = 0;
  CVector *pPointsIn = pointIn;
  CVector *pPointsOut = pointOut;
  Int32 numPoints = pColData->m_nNoOfShadTriangleVerts;

  for (Int32 i = 0; i < numPoints; i++)
    pColData->GetShadTrianglePoint(pPointsIn[i], i);
  TransformPoints(pPointsOut, numPoints, *pMatrix, pPointsIn);
  UpdateBuildingShadowExtrudes(pObject, pPointsOut, numPoints, vecLight);
  const float *pExtrudes = pObject->m_pExtrudes;

  for (Int32 i = 0; i < numTriangles; i++) {
    CColTriangle &triangle = pColData->m_pShadTriangleArray[i];
    UInt16 a = triangle.m_nIndex1;
    UInt16 b = triangle.m_nIndex2;
    UInt16 c = triangle.m_nIndex3;
    CVector vecIn[3];
    CVector vecWorld[3];

    vecIn[0] = pPointsIn[a];
    vecIn[1] = pPointsIn[b];
    vecIn[2] = pPointsIn[c];
    vecWorld[0] = pPointsOut[a];
    vecWorld[1] = pPointsOut[b];
    vecWorld[2] = pPointsOut[c];
    CVector vecAB = vecIn[1] - vecIn[0];
    CVector vecAC = vecIn[2] - vecIn[0];
    CVector vecNormal;

    vecNormal.FromCross(vecAB, vecAC);

    if (DotProduct(vecNormal, vecLocalLight) >= 0.0f) {
      AddStencilShadowEdge(pEdges, &numEdges, a, b);
      AddStencilShadowEdge(pEdges, &numEdges, b, c);
      AddStencilShadowEdge(pEdges, &numEdges, c, a);
      if (pObject->m_nNumVertices + 3 >= pObject->m_nMaxVertices)
        break;
      CVector *pVertices = &pObject->m_pVertices[pObject->m_nNumVertices];

      *pVertices++ = vecWorld[0];
      *pVertices++ = vecWorld[2];
      *pVertices = vecWorld[1];
      pObject->m_nNumVertices += 3;

      // Fix (#5788): the same triangle pushed away, turned round, is the
      // volume's far cap. PC pushed the other triangles (those facing the
      // light) for it, and joined only these triangles' outline to them. That
      // is a closed volume only when the shadow mesh is closed, and many aren't
      // (trees, lamp posts, fences): the far cap's open edges had no sides, so
      // the stencil count leaked out of the volume onto whatever was near its
      // end, as hard-edged dark patches, pale cut-outs where two shadows met
      // (#5804's pale V on the trench's road) and shadows on a wall or parapet
      // beside the object. These triangles, their outline's sides and this far
      // cap close the volume whatever the mesh, and for a closed mesh shade the
      // same: the triangles facing away from the light cover the same outline
      // as those facing it.
      if (pObject->m_nNumVertices + 3 >= pObject->m_nMaxVertices)
        break;
      pVertices = &pObject->m_pVertices[pObject->m_nNumVertices];
      *pVertices++ = vecWorld[0] + vecLight * pExtrudes[a];
      *pVertices++ = vecWorld[1] + vecLight * pExtrudes[b];
      *pVertices = vecWorld[2] + vecLight * pExtrudes[c];
      pObject->m_nNumVertices += 3;
    }
  }

  for (Int32 i = 0; i < numEdges; i++) {
    UInt16 vertex1 = pEdges[i].m_nVertex1;
    UInt16 vertex2 = pEdges[i].m_nVertex2;
    CVector vec[4];

    vec[0] = pPointsOut[vertex1];
    vec[1] = pPointsOut[vertex2];
    vec[2] = vec[0] + vecLight * pExtrudes[vertex1];
    vec[3] = vec[1] + vecLight * pExtrudes[vertex2];

    if (pObject->m_nNumVertices + 6 >= pObject->m_nMaxVertices)
      break;
    CVector *pVertices = &pObject->m_pVertices[pObject->m_nNumVertices];

    *pVertices++ = vec[0];
    *pVertices++ = vec[1];
    *pVertices++ = vec[2];
    *pVertices++ = vec[1];
    *pVertices++ = vec[3];
    *pVertices = vec[2];
    pObject->m_nNumVertices += 6;
  }
  return true;
}

// real name unknown: named from what it does (PC only) (was sub_710AF0)
bool SetStencilShadowLightFromLight(RpLight *pLight) {
  if (!pLight)
    return false;
  CVector vecDir = RwFrameGetMatrix(RpLightGetFrame(pLight))->at;
  vecDir.Normalise();
  vecStencilShadowLightDirection = vecDir;
  return true;
}

// real name unknown: named from what it does (PC only) (was sub_710b50)
bool SetStencilShadowLightDirection(const CVector &vecDirection) {
  CVector vecDir = vecDirection;
  vecDir.Normalise();
  vecStencilShadowLightDirection = vecDir;
  return true;
}

/* The entity's shadow, if it has one. Everything but ListEntities' vehicle loop
   has this inlined, and that loop calls it */
// real name unknown: named from what it does (PC only) (was sub_710ba0)
CStencilShadowObject *FindStencilShadowObject(CEntity *pEntity) {
  for (CStencilShadowObject *pObject = pStencilShadowObjects; pObject;
       pObject = pObject->m_pNext) {
    if (pObject->m_pOwner == pEntity)
      return pObject;
  }
  return nullptr;
}

/* A definition order fitted to the original's layout: StencilShadows is PC
   only, so no DWARF or Android text shows the original's. The next six come
   here, ahead of MoveStencilShadowObject and RenderStencilShadowVolumes
   (declared below). Init and Shutdown inline MoveStencilShadowObject and
   RenderStencilShadows calls RenderStencilShadowVolumes, both defined later, so
   cl holds those three a pass and writes them after the two distance functions,
   as the original's 711160-7113b0 has them */
inline void MoveStencilShadowObject(CStencilShadowObject **ppFrom,
                                    CStencilShadowObject **ppTo,
                                    CStencilShadowObject *pObject);
bool RenderStencilShadowVolumes(const CRGBA &colourArg);

/* The signed square of an entity's distance from its bounding sphere: negative
   inside it. Two copies, one for each type of shadow */
// real name unknown: named from what it does (PC only): the first of two copies
// (was sub_711160)
static float GetStencilShadowDistSq(CEntity *pEntity,
                                    const CVector &vecCentre) {
  CColModel &colModel = pEntity->GetColModel();
  CVector vecSphereCentre;

  pEntity->TransformIntoWorldSpace(vecSphereCentre, colModel.GetBoundOffset());
  float fRadius = colModel.GetBoundRadius();
  float fDistance = (vecCentre - vecSphereCentre).Magnitude();
  float fSign = 1.0f;

  if (fDistance < fRadius)
    fSign = -1.0f;
  fDistance -= fRadius;
  fSign *= fDistance;
  fSign *= fDistance;
  return fSign;
}

// real name unknown: named from what it does (PC only): the second of two
// copies, for vehicles (was sub_7111f0)
static float GetStencilShadowDistSq2(CEntity *pEntity,
                                     const CVector &vecCentre) {
  CColModel &colModel = pEntity->GetColModel();
  CVector vecSphereCentre;

  pEntity->TransformIntoWorldSpace(vecSphereCentre, colModel.GetBoundOffset());
  float fRadius = colModel.GetBoundRadius();
  float fDistance = (vecCentre - vecSphereCentre).Magnitude();
  float fSign = 1.0f;

  if (fDistance < fRadius)
    fSign = -1.0f;
  fDistance -= fRadius;
  fSign *= fDistance;
  fSign *= fDistance;
  return fSign;
}

CStencilShadowObject *CStencilShadowObject::Init(CEntity *pEntity, UInt8 type) {
  if (type > 0 && type <= 2) {
    CCollisionData *pColData = pEntity->GetColModel().GetCollisionData();

    if (pColData && pColData->m_hasShadowTris) {
      Int32 numTriangles = pColData->m_nNoOfShadTriangles;

      if (numTriangles <= 0)
        return nullptr;
      m_nNumShadowTriangles = numTriangles;
      // #5948: a vehicle's mesh closed where it's open
      m_nNumCapTriangles = 0;
      m_pCapTriangles = nullptr;
      if (type == STENCIL_SHADOW_TYPE_VEHICLE)
        m_nNumCapTriangles =
            FindStencilShadowMeshCaps(pColData, &m_pCapTriangles);
      m_nMaxVertices = (numTriangles + m_nNumCapTriangles) * 15;
      m_pOwner = pEntity;
      m_nType = type;
      m_nNumVertices = 0;
      m_pVertices =
          (CVector *)CMemoryMgr::Malloc(m_nMaxVertices * sizeof(CVector), 0);
      REGREF(m_pOwner, &m_pOwner);
      MoveStencilShadowObject(&pFreeStencilShadowObjects,
                              &pStencilShadowObjects, this);
      return this;
    }
  }
  return nullptr;
}

void CStencilShadowObject::Shutdown() {
  TIDYREF(m_pOwner, &m_pOwner);
  m_pOwner = nullptr;
  m_nType = 0;
  m_nNumVertices = 0;
  m_nMaxVertices = 0;
  if (m_pVertices) {
    CMemoryMgr::Free(m_pVertices);
    m_pVertices = nullptr;
  }
  if (m_pExtrudes) {
    CMemoryMgr::Free(m_pExtrudes);
    m_pExtrudes = nullptr;
  }
  if (m_pCapTriangles) {
    CMemoryMgr::Free(m_pCapTriangles);
    m_pCapTriangles = nullptr;
  }
  m_nNumCapTriangles = 0;
  m_nNumExtrudes = 0;
  m_bExtrudesReady = false;
  MoveStencilShadowObject(&pStencilShadowObjects, &pFreeStencilShadowObjects,
                          this);
}

void ShutdownStencilShadows() // real name unknown: named from what it does (PC
                              // only) (was sub_711390)
{
  CStencilShadowObject *pObject = pStencilShadowObjects;

  while (pObject) {
    CStencilShadowObject *pNext = pObject->m_pNext;

    pObject->Shutdown();
    pObject = pNext;
  }
}

// #6013: SetStencilShadowFade's entity and fraction, and the volumes
// RenderStencilShadowVolumes leaves out or draws alone
static CEntity *pStencilShadowFadedEntity;
static float fStencilShadowFade = 1.0f;
static CEntity *pStencilShadowVolumesSkip;
static CEntity *pStencilShadowVolumesOnly;

void SetStencilShadowFade(CEntity *pEntity, float fade) {
  pStencilShadowFadedEntity = pEntity;
  fStencilShadowFade = fade;
}

static void RenderStencilShadowPass(float fade);

/* Renders the shadows: the volumes into the stencil buffer, front faces
   counting up and back faces down, then a darkening rectangle over the screen
   wherever the count isn't zero */
// real name unknown: named from what it does (PC only) (was sub_7113b0). #6013:
// PC draws every volume and then darkens where any is, once; an entity that's
// fading (SetStencilShadowFade) is left out of that and drawn after it, alone,
// on a cleared stencil, darkened by its fraction
bool RenderStencilShadows() {
  if (!AreStencilShadowsEnabled())
    return false;

  CEntity *pFaded = pStencilShadowFadedEntity;
  if (!pFaded || fStencilShadowFade >= 1.0f ||
      !FindStencilShadowObject(pFaded)) {
    RenderStencilShadowPass(1.0f);
    return true;
  }

  pStencilShadowVolumesSkip = pFaded;
  RenderStencilShadowPass(1.0f);
  pStencilShadowVolumesSkip = nullptr;

  if (fStencilShadowFade > 0.0f) {
    // the stencil cleared by a rect that leaves the colour as it is
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)FALSE);
    RwRenderStateSet(rwRENDERSTATESTENCILENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATESTENCILFUNCTION,
                     (void *)rwSTENCILFUNCTIONALWAYS);
    RwRenderStateSet(rwRENDERSTATESTENCILFAIL, (void *)rwSTENCILOPERATIONZERO);
    RwRenderStateSet(rwRENDERSTATESTENCILZFAIL, (void *)rwSTENCILOPERATIONZERO);
    RwRenderStateSet(rwRENDERSTATESTENCILPASS, (void *)rwSTENCILOPERATIONZERO);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDZERO);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
    CSprite2d::InitPerFrame();
    CSprite2d::DrawRect(CRect(0.0f, 0.0f, (float)RsGlobal.screenWidth,
                              (float)RsGlobal.screenHeight),
                        CRGBA(0, 0, 0, 128));
    RwRenderStateSet(rwRENDERSTATESTENCILENABLE, (void *)FALSE);

    pStencilShadowVolumesOnly = pFaded;
    RenderStencilShadowPass(fStencilShadowFade);
    pStencilShadowVolumesOnly = nullptr;
  }
  return true;
}

static void RenderStencilShadowPass(float fade) {
  RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
  RwRenderStateSet(rwRENDERSTATESTENCILENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATESHADEMODE, (void *)rwSHADEMODEFLAT);
  RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
  RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
  RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDZERO);
  RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);
  RwRenderStateSet(rwRENDERSTATESTENCILFUNCTIONMASK,
                   (void *)(uintptr_t)0xffffffff);
  RwRenderStateSet(rwRENDERSTATESTENCILFUNCTIONWRITEMASK,
                   (void *)(uintptr_t)0xffffffff);
  RwRenderStateSet(rwRENDERSTATESTENCILFUNCTION,
                   (void *)rwSTENCILFUNCTIONALWAYS);
  RwRenderStateSet(rwRENDERSTATESTENCILFAIL, (void *)rwSTENCILOPERATIONKEEP);
  RwRenderStateSet(rwRENDERSTATESTENCILZFAIL, (void *)rwSTENCILOPERATIONKEEP);
  RwRenderStateSet(rwRENDERSTATESTENCILPASS, (void *)rwSTENCILOPERATIONKEEP);
  RwRenderStateSet(rwRENDERSTATESTENCILFUNCTIONREF, (void *)nullptr);
  RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATESTENCILZFAIL, (void *)rwSTENCILOPERATIONINCR);
  RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLFRONT);
  RenderStencilShadowVolumes(CRGBA(0, 0, 0, 255));
  RwRenderStateSet(rwRENDERSTATESTENCILZFAIL, (void *)rwSTENCILOPERATIONDECR);
  RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLBACK);
  RenderStencilShadowVolumes(CRGBA(0, 0, 0, 255));
  RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
  RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATESTENCILENABLE, (void *)FALSE);
  RwRenderStateSet(rwRENDERSTATESHADEMODE, (void *)rwSHADEMODEGOURAUD);
  RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLBACK);

  RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
  RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)FALSE);
  RwRenderStateSet(rwRENDERSTATESTENCILENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void *)FALSE);
  RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDSRCALPHA);
  RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDINVSRCALPHA);
  RwRenderStateSet(rwRENDERSTATESHADEMODE, (void *)rwSHADEMODEFLAT);
  RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
  RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLNONE);
  RwRenderStateSet(rwRENDERSTATESTENCILFUNCTIONREF, (void *)1);
  RwRenderStateSet(rwRENDERSTATESTENCILFUNCTION,
                   (void *)rwSTENCILFUNCTIONLESSEQUAL);
  RwRenderStateSet(rwRENDERSTATESTENCILFAIL, (void *)rwSTENCILOPERATIONKEEP);
  RwRenderStateSet(rwRENDERSTATESTENCILZFAIL, (void *)rwSTENCILOPERATIONKEEP);
  RwRenderStateSet(rwRENDERSTATESTENCILPASS, (void *)rwSTENCILOPERATIONKEEP);
  CSprite2d::InitPerFrame();

  CRGBA colour(0, 0, 0, 50);

  colour.alpha = (colour.alpha * CTimeCycle::GetShadowStrength()) >> 8;
  colour.alpha = (UInt8)(colour.alpha * fade);
  CSprite2d::DrawRect(CRect(0.0f, 0.0f, (float)RsGlobal.screenWidth,
                            (float)RsGlobal.screenHeight),
                      colour);
  RwRenderStateSet(rwRENDERSTATESTENCILENABLE, (void *)FALSE);
  RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
  RwRenderStateSet(rwRENDERSTATESHADEMODE, (void *)rwSHADEMODEGOURAUD);
  RwRenderStateSet(rwRENDERSTATECULLMODE, (void *)rwCULLMODECULLBACK);
}

/* Moves pObject from the list ppFrom heads to the head of ppTo's */
// real name unknown: named from what it does (PC only): moves an object from
// one list to the head of another (was sub_710bc0)
inline void MoveStencilShadowObject(CStencilShadowObject **ppFrom,
                                    CStencilShadowObject **ppTo,
                                    CStencilShadowObject *pObject) {
  if (!pObject->m_pPrev) {
    CStencilShadowObject *pNext = pObject->m_pNext;

    *ppFrom = pNext;
    if (pNext)
      pNext->m_pPrev = nullptr;
  } else if (!pObject->m_pNext)
    pObject->m_pPrev->m_pNext = nullptr;
  else {
    pObject->m_pNext->m_pPrev = pObject->m_pPrev;
    pObject->m_pPrev->m_pNext = pObject->m_pNext;
  }

  pObject->m_pNext = *ppTo;
  pObject->m_pPrev = nullptr;
  *ppTo = pObject;
  if (pObject->m_pNext)
    pObject->m_pNext->m_pPrev = pObject;
}

// real name unknown: named from what it does (PC only) (was sub_710C20)
void FlushStencilShadowBuffers(bool bForce, Int32 numIndices,
                               Int32 numVertices) {
  if (TempBufferIndicesStored + numIndices >= TEMPBUFFERINDEXSIZE ||
      TempBufferVerticesStored + numVertices >= TEMPBUFFERVERTSIZE || bForce) {
    if (TempBufferIndicesStored && TempBufferVerticesStored) {
      RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
      LittleTest();
      if (RwIm3DTransform(TempVertexBuffer.m_3d, TempBufferVerticesStored,
                          nullptr, rwIM3D_VERTEXXYZ | rwIM3D_VERTEXRGBA)) {
        RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST,
                                     TempBufferRenderIndexList,
                                     TempBufferIndicesStored);
        RwIm3DEnd();
      }
      TempBufferVerticesStored = 0;
      TempBufferIndicesStored = 0;
    }
  }
}

// real name unknown: named from what it does (PC only) (was sub_710cc0)
void FlushStencilShadowBuffersIfFull(Int32 numIndices, Int32 numVertices) {
  if (TempBufferIndicesStored + numIndices >= TEMPBUFFERINDEXSIZE ||
      TempBufferVerticesStored + numVertices >= TEMPBUFFERVERTSIZE) {
    if (TempBufferIndicesStored && TempBufferVerticesStored) {
      RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
      LittleTest();
      if (RwIm3DTransform(TempVertexBuffer.m_3d, TempBufferVerticesStored,
                          nullptr, rwIM3D_VERTEXXYZ | rwIM3D_VERTEXRGBA)) {
        RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST,
                                     TempBufferRenderIndexList,
                                     TempBufferIndicesStored);
        RwIm3DEnd();
      }
      TempBufferVerticesStored = 0;
      TempBufferIndicesStored = 0;
    }
  }
}

/* Draws every shadow's volume in colour, two triangles at a time and then the
 * odd one out */
// real name unknown: named from what it does (PC only) (was sub_710d50)
bool RenderStencilShadowVolumes(const CRGBA &colourArg) {
  const CRGBA &colour = colourArg;
  CStencilShadowObject *pNext;

  ResetStencilShadowBuffers();
  for (CStencilShadowObject *pObject = pStencilShadowObjects; pObject;
       pObject = pNext) {
    CVector *pShadowVertices;
    Int32 numQuads;
    Int32 i;
    Int32 q;

    pNext = pObject->m_pNext;
    // #6013: the faded entity's volumes in a pass of their own
    if (pStencilShadowVolumesOnly
            ? pObject->m_pOwner != pStencilShadowVolumesOnly
            : pObject->m_pOwner == pStencilShadowVolumesSkip &&
                  pStencilShadowVolumesSkip)
      continue;
    pShadowVertices = pObject->m_pVertices;
    numQuads = pObject->m_nNumVertices / 6;
    i = 0;
    for (q = 0; q < numQuads; q++) {
      CVector v0 = pShadowVertices[i + 0];
      CVector v1 = pShadowVertices[i + 1];
      CVector v2 = pShadowVertices[i + 2];
      CVector v3 = pShadowVertices[i + 3];
      CVector v4 = pShadowVertices[i + 4];
      CVector v5 = pShadowVertices[i + 5];
      Int32 first;

      i += 6;
      FlushStencilShadowBuffersIfFull(6, 6);
      RwImVertexIndex *pIndices = AllocStencilShadowIndices(&first, 6);
      pIndices[0] = first;
      pIndices[1] = first + 1;
      pIndices[2] = first + 2;
      pIndices[3] = first + 3;
      pIndices[4] = first + 4;
      pIndices[5] = first + 5;
      RwIm3DVertex *pBase = AllocStencilShadowVertices(6);
      RwIm3DVertex *pVertices = pBase;
      RwIm3DVertexSetPos(pVertices, v0.x, v0.y, v0.z);
      RwIm3DVertexSetRGBA(pVertices, colour.red, colour.green, colour.blue,
                          colour.alpha);
      pVertices = &pBase[1];
      RwIm3DVertexSetPos(pVertices, v1.x, v1.y, v1.z);
      RwIm3DVertexSetRGBA(pVertices, colour.red, colour.green, colour.blue,
                          colour.alpha);
      pVertices = &pBase[2];
      RwIm3DVertexSetPos(pVertices, v2.x, v2.y, v2.z);
      RwIm3DVertexSetRGBA(pVertices, colour.red, colour.green, colour.blue,
                          colour.alpha);
      pVertices = &pBase[3];
      RwIm3DVertexSetPos(pVertices, v3.x, v3.y, v3.z);
      RwIm3DVertexSetRGBA(pVertices, colour.red, colour.green, colour.blue,
                          colour.alpha);
      pVertices = &pBase[4];
      RwIm3DVertexSetPos(pVertices, v4.x, v4.y, v4.z);
      RwIm3DVertexSetRGBA(pVertices, colour.red, colour.green, colour.blue,
                          colour.alpha);
      pVertices = &pBase[5];
      RwIm3DVertexSetPos(pVertices, v5.x, v5.y, v5.z);
      RwIm3DVertexSetRGBA(pVertices, colour.red, colour.green, colour.blue,
                          colour.alpha);
    }
    if ((pObject->m_nNumVertices / 3) & 1) {
      CVector v0 = pShadowVertices[i + 0];
      CVector v1 = pShadowVertices[i + 1];
      CVector v2 = pShadowVertices[i + 2];
      Int32 first;

      FlushStencilShadowBuffersIfFull(3, 3);
      RwImVertexIndex *pIndices = AllocStencilShadowIndices(&first, 3);
      pIndices[0] = first;
      pIndices[1] = first + 1;
      pIndices[2] = first + 2;
      RwIm3DVertex *pBase = AllocStencilShadowVertices(3);
      RwIm3DVertex *pVertices = pBase;
      RwIm3DVertexSetPos(pVertices, v0.x, v0.y, v0.z);
      RwIm3DVertexSetRGBA(pVertices, colour.red, colour.green, colour.blue,
                          colour.alpha);
      pVertices = &pBase[1];
      RwIm3DVertexSetPos(pVertices, v1.x, v1.y, v1.z);
      RwIm3DVertexSetRGBA(pVertices, colour.red, colour.green, colour.blue,
                          colour.alpha);
      pVertices = &pBase[2];
      RwIm3DVertexSetPos(pVertices, v2.x, v2.y, v2.z);
      RwIm3DVertexSetRGBA(pVertices, colour.red, colour.green, colour.blue,
                          colour.alpha);
    }
  }

  if (TempBufferIndicesStored && TempBufferVerticesStored) {
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
    LittleTest();
    if (RwIm3DTransform(TempVertexBuffer.m_3d, TempBufferVerticesStored,
                        nullptr, rwIM3D_VERTEXXYZ | rwIM3D_VERTEXRGBA)) {
      RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST, TempBufferRenderIndexList,
                                   TempBufferIndicesStored);
      RwIm3DEnd();
    }
    TempBufferVerticesStored = 0;
    TempBufferIndicesStored = 0;
  }
  return true;
}

// real name unknown: named from what it does (PC only) (was sub_7116E0)
CStencilShadowObject *CreateStencilShadow(CEntity *pEntity, UInt8 type,
                                          bool bFindExisting) {
  if (bFindExisting) {
    CStencilShadowObject *pObject = FindStencilShadowObject(pEntity);

    if (pObject)
      return pObject;
  }

  CStencilShadowObject *pObject = pFreeStencilShadowObjects;

  if (pObject && pObject->Init(pEntity, type))
    return pObject;
  return nullptr;
}

void RemoveStencilShadow(CEntity *pEntity) // real name unknown: named from what
                                           // it does (PC only) (was sub_711730)
{
  CStencilShadowObject *pObject = FindStencilShadowObject(pEntity);

  if (pObject)
    pObject->Shutdown();
}

/* Drops the shadows that are no longer wanted and, unless bCleanUpOnly, gives
   the vehicles, buildings and objects within 50 of vecCentre theirs. False when
   it ran out of free shadows. The if/else and the nested ifs keep one epilogue
   for every return true, as the original has. PC only, so no text or rows show
   its loops. The object walks are `while`s, reading the next object first as
   the sector walks do; as `for (...; pObject = pNext)` the else arm's walk
   would leak its loop frequency onto the vehicle loop
   (docs/decompiling.md#cl-13s-inliner-weights) and cl would inline
   FindStencilShadowObject there, where the original calls it. The sector walks
   are written out twice: as a helper cl expands them only if it's __forceinline
   (cost78 253, too big to inline by weight at any frequency) */
bool CStencilShadows__ListEntities(const CVector &vecCentre,
                                   bool bCleanUpOnly) {
  CStencilShadowObject *pObject;
  CStencilShadowObject *pNext;

  if (bCleanUpOnly) {
    pObject = pStencilShadowObjects;
    while (pObject) {
      CEntity *pEntity = pObject->m_pOwner;

      pNext = pObject->m_pNext;
      if (!pEntity || IsStencilShadowCasterHidden(pEntity))
        pObject->Shutdown();
      pObject = pNext;
    }
  } else {
    pObject = pStencilShadowObjects;
    while (pObject) {
      CEntity *pEntity = pObject->m_pOwner;

      pNext = pObject->m_pNext;
      if (pEntity && !IsStencilShadowCasterHidden(pEntity)) {
        switch (pObject->m_nType) {
        case STENCIL_SHADOW_TYPE_BUILDING:
          if (GetStencilShadowDistSq(pEntity, vecCentre) >
                  STENCIL_SHADOW_RANGE_SQR ||
              !pEntity->IsInCurrentArea())
            pObject->Shutdown();
          break;
        case STENCIL_SHADOW_TYPE_VEHICLE:
          if (GetStencilShadowDistSq2(pEntity, vecCentre) >
              STENCIL_SHADOW_RANGE_SQR)
            pObject->Shutdown();
          break;
        }
      } else
        pObject->Shutdown();
      pObject = pNext;
    }

    if (pFreeStencilShadowObjects) {
      CVehiclePool *pPool = CPools::ms_pVehiclePool;
      Int32 size = pPool->GetSize();

      for (Int32 i = 0; i < size; i++) {
        CVehicle *pVehicle = pPool->GetSlot(i);

        if (!pVehicle)
          continue;
        CColModel *pColModel = &pVehicle->GetColModel();
        if (pColModel && pColModel->GetCollisionData() &&
            pColModel->GetCollisionData()->m_hasShadowTris &&
            pVehicle->m_listEntryInfo.GetHeadPtr() &&
            !FindStencilShadowObject(pVehicle) &&
            GetStencilShadowDistSq2(pVehicle, vecCentre) <=
                STENCIL_SHADOW_RANGE_SQR) {
          if (!pFreeStencilShadowObjects)
            return false;
          pFreeStencilShadowObjects->Init(pVehicle,
                                          STENCIL_SHADOW_TYPE_VEHICLE);
          if (!pFreeStencilShadowObjects)
            return false;
        }
      }

      if (pFreeStencilShadowObjects) {
        CVector vecPos = vecCentre;
        float fMinX = vecPos.x - STENCIL_SHADOW_RANGE;
        float fMinY = vecPos.y - STENCIL_SHADOW_RANGE;
        float fMaxX = vecPos.x + STENCIL_SHADOW_RANGE;
        float fMaxY = vecPos.y + STENCIL_SHADOW_RANGE;
        Int32 nLeft = MAX((Int32)SECTOR_FROM_COORD(fMinX), 0);
        Int32 nTop = MAX((Int32)SECTOR_FROM_COORD(fMinY), 0);
        Int32 nRight = MIN((Int32)SECTOR_FROM_COORD(fMaxX), NUM_SECTORS_X - 1);
        Int32 nBottom = MIN((Int32)SECTOR_FROM_COORD(fMaxY), NUM_SECTORS_Y - 1);

        CWorld::AdvanceCurrentScanCode();
        for (Int32 y = nTop; y <= nBottom; y++) {
          for (Int32 x = nLeft; x <= nRight; x++) {
            CPtrNode *pNode = CWorld::GetSector(x, y)
                                  .GetOverlapBuildingPtrList()
                                  .GetHeadPtr();

            while (pNode) {
              CEntity *pEntity = (CEntity *)pNode->GetPtr();
              pNode = pNode->GetNextPtr();

              if (pEntity->m_nFlags.bIsProcObject ||
                  IsStencilShadowCasterHidden(pEntity))
                continue;
              CColModel *pColModel = &pEntity->GetColModel();
              if (!pColModel || !pColModel->GetCollisionData() ||
                  !pColModel->GetCollisionData()->m_hasShadowTris)
                continue;
              if (pEntity->GetScanCode() == CWorld::GetCurrentScanCode())
                continue;
              pEntity->SetScanCode(CWorld::GetCurrentScanCode());
              if (!pEntity->IsInCurrentArea())
                continue;
              if (CModelInfo::GetModelInfo(pEntity->m_nModelIndex)
                      ->GetModelType() != MI_TYPE_ATOMIC)
                continue;
              if (FindStencilShadowObject(pEntity))
                continue;
              if (GetStencilShadowDistSq(pEntity, vecCentre) <=
                  STENCIL_SHADOW_RANGE_SQR) {
                if (!pFreeStencilShadowObjects)
                  return false;
                pFreeStencilShadowObjects->Init(pEntity,
                                                STENCIL_SHADOW_TYPE_BUILDING);
                if (!pFreeStencilShadowObjects)
                  return false;
              }
            }

            pNode = CWorld::GetRepeatSector(x, y)
                        .GetOverlapObjectPtrList()
                        .GetHeadPtr();

            while (pNode) {
              CEntity *pEntity = (CEntity *)pNode->GetPtr();
              pNode = pNode->GetNextPtr();

              if (pEntity->m_nFlags.bIsProcObject ||
                  IsStencilShadowCasterHidden(pEntity))
                continue;
              CColModel *pColModel = &pEntity->GetColModel();
              if (!pColModel || !pColModel->GetCollisionData() ||
                  !pColModel->GetCollisionData()->m_hasShadowTris)
                continue;
              if (pEntity->GetScanCode() == CWorld::GetCurrentScanCode())
                continue;
              pEntity->SetScanCode(CWorld::GetCurrentScanCode());
              if (!pEntity->IsInCurrentArea())
                continue;
              if (CModelInfo::GetModelInfo(pEntity->m_nModelIndex)
                      ->GetModelType() != MI_TYPE_ATOMIC)
                continue;
              if (FindStencilShadowObject(pEntity))
                continue;
              if (GetStencilShadowDistSq(pEntity, vecCentre) <=
                  STENCIL_SHADOW_RANGE_SQR) {
                if (!pFreeStencilShadowObjects)
                  return false;
                pFreeStencilShadowObjects->Init(pEntity,
                                                STENCIL_SHADOW_TYPE_BUILDING);
                if (!pFreeStencilShadowObjects)
                  return false;
              }
            }
          }
        }
      }
    }
  }
  return true;
}

bool CStencilShadows__Process(const CVector &vecCentre) {
  // only this function reads them, and the original has them after the file's
  // dynamically initialised array (c6a898, c6a899), where a function's statics
  // go (docs/decompiling.md, "The order of a file's .bss")
  static UInt8 nStencilShadowSlot;
  static UInt8 nStencilShadowFrame;

  if (!AreStencilShadowsEnabled())
    return false;

  nStencilShadowRaysLeft = STENCIL_SHADOW_RAYS_PER_FRAME; // #5788
  nStencilShadowFrame++;
  if ((nStencilShadowFrame & 7) == 0)
    CStencilShadows__ListEntities(vecCentre, false);
  else
    CStencilShadows__ListEntities(vecCentre, true);

  pStencilShadowEdges = (CStencilShadowEdge *)CMemoryMgr::Malloc(0x6000, 0);
  pointIn = (CVector *)CMemoryMgr::Malloc(0x6000, 0);
  pointOut = (CVector *)CMemoryMgr::Malloc(0x6000, 0);

  Int32 numType1 = 0;
  CStencilShadowObject *pObject = pStencilShadowObjects;

  while (pObject) {
    CStencilShadowObject *pNext = pObject->m_pNext;

    switch (pObject->m_nType) {
    case STENCIL_SHADOW_TYPE_BUILDING:
      if ((numType1 & 3) == nStencilShadowSlot)
        someShittyCrash_afterCarBlownUp(pObject, vecCentre);
      numType1++;
      break;
    case STENCIL_SHADOW_TYPE_VEHICLE:
      BuildVehicleStencilShadowVolume(pObject, vecCentre);
      break;
    }
    pObject = pNext;
  }

  nStencilShadowSlot = (nStencilShadowSlot + 1) & 3;
  CMemoryMgr::Free(pStencilShadowEdges);
  pStencilShadowEdges = nullptr;
  CMemoryMgr::Free(pointIn);
  pointIn = nullptr;
  CMemoryMgr::Free(pointOut);
  pointOut = nullptr;
  return true;
}
