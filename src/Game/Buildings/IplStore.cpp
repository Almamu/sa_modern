#include "IplStore.h"
#include "../Objects/CutsceneObject.h"
#include <new>

#include "../Collision/ColAccel.h"
#include "../Control/script.h"
#include "Building.h"
// Streaming.h between script.h and Ped.h: the original's layout places it
// there, as its IplStore.obj has Streaming.h's copies (404490-404530) after
// CMissionCleanup::GetMissionEntities (404480) and ahead of CPed::GetPedState
// and the CPools getters (404540-404580). Nothing else IplStore.cpp includes
// brings Streaming.h in
#include "../Renderer/Streaming.h"

#include "../Peds/Ped.h"

#include "../Core/Camera.h"
#include "../Core/Dummy.h"
#include "../Core/Entity.h"
#include "../Core/FileLoader.h"
#include "../Core/Game.h"
#include "../Core/Pools.h"
#include "../Core/QuadTree.h"
#include "../Core/Renderer.h"
#include "../Core/Timer.h"
#include "../Core/UserSettings.h"
#include "../Core/World.h"
#include "../Core/player.h"
#include "../Maths/Maths.h"
#include "../Maths/Vector2D.h"
#include "../ModelInfo/ModelInfo.h"
#include "../Objects/DummyObject.h"
#include "../Objects/Object.h"
#include "../Peds/PlayerPed.h"
#include "../Peds/copped.h"
#include "../Vehicles/Heli.h"
#include "../Vehicles/Vehicle.h"
#include "../Vehicles/cargen.h"
// the original's file defined dinput.h's 51 GUIDs here (858634-858964):
// they're win/guids.cpp's now (#6143)

#include "../FrontEnd/Frontend.h"

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include <stdint.h>
#include <string.h>

// The float literals left bare in this file are tuning (forces, speeds,
// distances, times, scales) and arithmetic, most used once with no meaning
// beyond it. Android's IplStore.cpp has 16 of their 16 values as literals too,
// and no name is known for them, so they stay numbers (#4452).

// the ports' (#4421): a binary IPL's header has PC's 32-bit offsets where
// CIPLFileBinaryHeader has pointers, so it's read into one field by field, as
// Android's arm64 build does (its CIPLFileBinaryHeaderSerialize)
void CIplStore::ReadBinaryIplHeader(CIPLFileBinaryHeader *pTo,
                                    const uint8 *pFile) {
  memcpy(pTo, pFile, 12 * sizeof(int16));
  pFile += 12 * sizeof(int16);
  // the twelve offsets, in the header's order
  auto OffsetAt = [pFile](int32 i) {
    uint32 Offset;
    memcpy(&Offset, pFile + i * sizeof(Offset), sizeof(Offset));
    // the offset, kept in the pointer until the IPL is loaded
    return reinterpret_cast<void *>(static_cast<u_native>(Offset));
  };
  pTo->pObjectInstances = static_cast<CFileObjectInstance *>(OffsetAt(0));
  pTo->pMultiBuildings = OffsetAt(1);
  pTo->pZones = OffsetAt(2);
  pTo->pCullZones = OffsetAt(3);
  pTo->pOcclusionVolumes = OffsetAt(4);
  pTo->pEntryExits = OffsetAt(5);
  pTo->pGarages = OffsetAt(6);
  pTo->pPickups = OffsetAt(7);
  pTo->pCarGenerators = static_cast<CFileCarGenerator *>(OffsetAt(8));
  pTo->pStuntJumps = OffsetAt(9);
  pTo->pTimeCyclesMods = OffsetAt(10);
  pTo->pPaths = OffsetAt(11);
}

// Android's definitions (#6064: ppEntityIndexArray, numEntityIndexArrays and
// ppEntityArrayToUpdate are CIplStore's ms_entityIndexArrays and
// ms_pEntitiesToUpdate now, IplStore.h): the original's .bss (8e3ef8-8e3fdc) is
// the plain ones reversed, entityAreaCode to ms_pPool, then m_onlyBB (8e3fb4),
// the header constants and gIplPosn. m_onlyBB's `= false` stands for that:
// under /Yu, a zero-initialised global comes after the plain ones
// (docs/symptoms/2026-11-20-1342-*). Android's has no initialiser (K, #3296).
CPool<IplDef, IplDef> *CIplStore::ms_pPool;
bool CIplStore::m_onlyBB = false;
CQuadTreeNode *CIplStore::ms_pQuadTree;

static CVector gIplPosn;
static bool gCheckIplPosn;
std::vector<std::vector<CEntity *>> CIplStore::ms_entityIndexArrays; // #6064
std::vector<CEntity *> *CIplStore::ms_pEntitiesToUpdate;
static int32 entityAreaCode;

void CIplStore::Initialise() {
  CRect worldBB(-WORLD_HALF_SIZE, -WORLD_HALF_SIZE, WORLD_HALF_SIZE,
                WORLD_HALF_SIZE);

  gCheckIplPosn = false;
  if (ms_pPool == nullptr)
    ms_pPool = new CPool<IplDef, IplDef>(MAX_IPLDEFS, "IPL Files");

  AddIplSlot("generic");

  ms_pQuadTree = new CQuadTreeNode(worldBB, 3);

  ms_entityIndexArrays.clear();
  ms_pEntitiesToUpdate = nullptr;
}

// Equivalent: one byte off, base and index swapped in the read of m_aFlags
// (docs/symptoms/*pool-flag-reads-have-two-register-orders*): the original has
// [ecx + esi], and this gives [esi + ecx]. It also has to wait for its ??_G,
// Flush and ~CPool at 405a60, 4049c0 and 405960 #5729: the pools an IPL's
// instances fill, and the log of what's skipped for want of room (after
// SetIplsRequired)
enum {
  IPL_POOL_BUILDINGS,
  IPL_POOL_DUMMIES,
  IPL_POOL_PTRNODE_SINGLES,
  IPL_POOL_PTRNODE_DOUBLES,
  IPL_POOL_MATRICES,
  NUM_IPL_POOLS
};

void CIplStore::Shutdown() {
  RemoveAllIpls();
  LogIplSkipSummary(); // #5729

  for (int32 i = 0; i < GetSize(); i++) {
    if (ms_pPool->GetSlot(i))
      RemoveIplSlot(i);
  }

  delete ms_pPool;
  ms_pPool = nullptr;

  ms_entityIndexArrays.clear(); // #6064

  delete ms_pQuadTree;
  ms_pQuadTree = nullptr;
}

// Equivalent: bytes cl doesn't give: the strcpy loop has `lea esp, [esp]` in 3
// bytes as padding, [ecx + esi] and `cmp dl, bl` as 38 da, and the function
// ends in junk after the ret
// (docs/symptoms/*some-of-the-original-isnt-what-cl-emits*). loaded and
// required are cleared ahead of bb, as the original stores them ahead of left
// and bottom
int32 CIplStore::AddIplSlot(const char *pName) {
  IplDef *pIplDef = ms_pPool->New();

  // #6065: a full pool's New gives no slot, and PC wrote through it; the
  // archive's entry is left out (LoadCdDirectory says so)
  if (pIplDef == nullptr)
    return -1;

  pIplDef->loaded = false;
  pIplDef->required = false;
  pIplDef->bb.Init();
  pIplDef->firstBuilding = 32767;
  pIplDef->lastBuilding = -32768;
  pIplDef->firstDummy = 32767;
  pIplDef->lastDummy = -32768;
  pIplDef->staticIplIndex = -1;
  pIplDef->interior = false;
  pIplDef->largeIpl = false;
  strcpy(pIplDef->name, pName);
  pIplDef->ignoreWhenDeleted = false;
  pIplDef->ignore = true;

  return ms_pPool->GetJustIndex(pIplDef);
}

// Equivalent: one byte off, base and index swapped in the read of m_aFlags
// (docs/symptoms/*pool-flag-reads-have-two-register-orders*): all three
// GetSlot()s are [eax + esi] and [edx + esi], where this gives [esi + eax] and
// [esi + edx]
void CIplStore::RemoveIplSlot(int32 index) {
  IplDef *pIplDef = ms_pPool->GetSlot(index);

  if (pIplDef->loaded)
    RemoveIpl(index);

  ms_pQuadTree->DeleteItem(ms_pPool->GetSlot(index));
  ms_pPool->Delete(ms_pPool->GetSlot(index));
}

const char *CIplStore::GetIplName(int32 index) {
  IplDef *pIplDef = ms_pPool->GetSlot(index);
  return pIplDef->name;
}

void CIplStore::SetIsInterior(int32 index, bool bInterior) {
  IplDef *pIplDef = ms_pPool->GetSlot(index);
  pIplDef->interior = bInterior;
}

int32 CIplStore::FindIplSlot(const char *pName) {
  IplDef *pIplDef;
  for (int32 i = 0; i < ms_pPool->GetSize(); i++) {
    pIplDef = ms_pPool->GetSlot(i);
    if (pIplDef && !stricmp(pName, pIplDef->name))
      return i;
  }

  return -1;
}

bool CIplStore::LoadIpl(int32 index, uint8 *pData, int32 size) {
  IplDef *pIplDef = ms_pPool->GetSlot(index);

  if (pIplDef->bb.IsInvalid()) {
    bool rt = LoadIplBoundingBox(index, pData, size);

    if (rt) {
      if (pIplDef->largeIpl)
        pIplDef->bb.Grow(350.0f, 350.0f);
      else
        pIplDef->bb.Grow(200.0f, 200.0f);

      CColAccel::setIplDef(index, *pIplDef);
      ms_pQuadTree->AddItem(pIplDef, pIplDef->bb);
    }

    pIplDef->loaded = true;

    return rt;
  }

  // declared in the function, as libGTASA's DWARF has it (IplStore.cpp:283;
  // LoadIplBoundingBox's at 434)
  enum IPLLoadingStatus {
    LOADING_NOTHING,
    LOADING_INSTANCES,
  };

  char *pLine;
  IPLLoadingStatus status = LOADING_NOTHING;
  CEntity **pEntityArray = nullptr;
  CEntity *pEntity;

  if (pIplDef->staticIplIndex != -1)
    pEntityArray = GetIplEntityIndexArray(pIplDef->staticIplIndex);

  if (strncmp(reinterpret_cast<char *>(pData), "bnry", 4) == 0) {
    CIPLFileBinaryHeader Header;
    ReadBinaryIplHeader(&Header, pData + 4);
    CIPLFileBinaryHeader *p_Header = &Header;

    if (p_Header->iNumObjectInstance > 0) {
      p_Header->pObjectInstances = reinterpret_cast<CFileObjectInstance *>(
          pData + (u_native)p_Header->pObjectInstances);

      // #5729: room for every instance, or none is loaded: PC's pools were
      // sized for PC's range, and a full one was a crash (LoadObjectInstance,
      // CEntity::Add). Skipped, the IPL is asked for again
      // (ConvertBufferToObject) and loads once there's room. Each instance
      // takes a building or a dummy, at most one matrix, and PtrNodes in each
      // sector it overlaps
      {
        int32 n = p_Header->iNumObjectInstance;
        const int32 need[NUM_IPL_POOLS] = {n, n, n * 4, n, n};
        int32 pool = IplPoolShort(need);
        if (pool >= 0) {
          CFileObjectInstance *pFirst = &p_Header->pObjectInstances[0];
          LogIplSkip(pool, "the", pIplDef->name, n, pFirst->instanceIndex,
                     CVector(pFirst->posx, pFirst->posy, pFirst->posz));
          return false;
        }
      }

      for (UInt32 i = 0; i < (UInt32)p_Header->iNumObjectInstance; i++) {
        pEntity = CFileLoader::LoadObjectInstance(
            &p_Header->pObjectInstances[i], nullptr);
        // #6065: none for a model that isn't loaded (its .ide line left out);
        // PC wrote through the null instance
        if (pEntity == nullptr)
          continue;
        pEntity->SetIplIndex(index);

        if (pEntity->GetLodIndex() != -1 && pEntityArray) {
          CEntity *pLod = pEntityArray[pEntity->GetLodIndex()];
          pEntity->SetLod(pLod);
          if (pLod) // #6065: none when its model isn't loaded
            pLod->AddLodChild();
        } else {
          pEntity->SetLod(nullptr);
        }

        pEntity->Add();
        IncludeEntity(index, pEntity);
      }
    }

    if (p_Header->iNumCarGenerator > 0) {
      p_Header->pCarGenerators = reinterpret_cast<CFileCarGenerator *>(
          pData + (u_native)p_Header->pCarGenerators);

      for (UInt32 i = 0; i < (UInt32)p_Header->iNumCarGenerator; i++)
        CFileLoader::LoadCarGenerator(&p_Header->pCarGenerators[i], index);
    }
  } else {
    while ((pLine = CFileLoader::LoadLine(&pData, size)) != nullptr) {
      if (LINE_IS_EMPTY_OR_COMMENT(pLine))
        continue;

      if (status == LOADING_NOTHING) {
        if (pLine[0] == 'i' && pLine[1] == 'n' && pLine[2] == 's' &&
            pLine[3] == 't')
          status = LOADING_INSTANCES;
      } else {
        if (pLine[0] == 'e' && pLine[1] == 'n' && pLine[2] == 'd') {
          status = LOADING_NOTHING;
        } else {
          switch (status) {
          case LOADING_INSTANCES:
            pEntity = CFileLoader::LoadObjectInstance(pLine);
            // #6065: none for a model that isn't loaded (its .ide line left
            // out); PC wrote through the null instance
            if (pEntity == nullptr)
              break;
            pEntity->SetIplIndex(index);

            if (pEntity->GetLodIndex() != -1 && pEntityArray) {
              CEntity *pLod = pEntityArray[pEntity->GetLodIndex()];
              pEntity->SetLod(pLod);
              if (pLod) // #6065: none when its model isn't loaded
                pLod->AddLodChild();
            } else {
              pEntity->SetLod(nullptr);
            }

            pEntity->Add();
            IncludeEntity(index, pEntity);
            break;
          default:
            break;
          }
        }
      }
    }
  }

  pIplDef->loaded = true;

  return true;
}

// rect is unused, but libGTASA's DWARF has it (IplStore.cpp:425, between
// pIplDef and pEntity), and it is what makes this file emit CRect's default
// constructor: the copy at 404a10, the first in link order, after the
// CPool<IplDef> copies. So ColAccel.obj's two copies (5b3160, 5b3180) are
// IplDef's and CColDefAccelItem's implicit constructors, not CRect's
bool CIplStore::LoadIplBoundingBox(int32 index, uint8 *pData, int32 size) {
  IplDef *pIplDef = ms_pPool->GetSlot(index);
  CRect rect;
  CEntity *pEntity;

  enum IPLLoadingStatus {
    LOADING_NOTHING,
    LOADING_INSTANCES,
  };

  char *pLine;
  CEntity **pEntityArray = nullptr;
  IPLLoadingStatus status = LOADING_NOTHING;
  CBaseModelInfo *pModelInfo;

  if (pIplDef->staticIplIndex != -1)
    pEntityArray = GetIplEntityIndexArray(pIplDef->staticIplIndex);

  if (strncmp(reinterpret_cast<char *>(pData), "bnry", 4) == 0) {
    CIPLFileBinaryHeader Header;
    ReadBinaryIplHeader(&Header, pData + 4);
    CIPLFileBinaryHeader *p_Header = &Header;

    if (p_Header->iNumObjectInstance > 0) {
      p_Header->pObjectInstances = reinterpret_cast<CFileObjectInstance *>(
          pData + (u_native)p_Header->pObjectInstances);

      for (UInt32 i = 0; i < (UInt32)p_Header->iNumObjectInstance; i++) {
        pEntity = CFileLoader::LoadObjectInstance(
            &p_Header->pObjectInstances[i], nullptr);
        // #6065: none for a model that isn't loaded (its .ide line left out);
        // PC wrote through the null instance
        if (pEntity == nullptr)
          continue;
        pEntity->SetIplIndex(index);

        CEntity *pLod = nullptr; // #6064: GetLodFromIndexArray's bound
        if (pEntity->GetLodIndex() != -1 && pEntityArray)
          pLod = GetLodFromIndexArray(pIplDef->staticIplIndex,
                                      pEntity->GetLodIndex(), pIplDef->name);
        if (pLod) {
          pEntity->SetLod(pLod);
          pLod->AddLodChild();

          if (ms_pEntitiesToUpdate)
            ms_pEntitiesToUpdate->push_back(pEntity);
        } else {
          pEntity->SetLod(nullptr);
        }

        pModelInfo = CModelInfo::GetModelInfo(pEntity->GetModelIndex());
        if (pModelInfo->GetLodDistanceUnscaled() > 150.0f)
          pIplDef->largeIpl = true;

        pEntity->Add();
        IncludeEntity(index, pEntity);

        pIplDef->bb += pEntity->GetBoundRect();
      }
    }
  } else {
    while ((pLine = CFileLoader::LoadLine(&pData, size)) != nullptr) {
      if (LINE_IS_EMPTY_OR_COMMENT(pLine))
        continue;

      if (status == LOADING_NOTHING) {
        if (pLine[0] == 'i' && pLine[1] == 'n' && pLine[2] == 's' &&
            pLine[3] == 't')
          status = LOADING_INSTANCES;
      } else {
        if (pLine[0] == 'e' && pLine[1] == 'n' && pLine[2] == 'd') {
          status = LOADING_NOTHING;
        } else {
          switch (status) {
          case LOADING_INSTANCES: {
            pEntity = CFileLoader::LoadObjectInstance(pLine);
            // #6065: none for a model that isn't loaded (its .ide line left
            // out); PC wrote through the null instance
            if (pEntity == nullptr)
              break;
            pEntity->SetIplIndex(index);

            CEntity *pLod = nullptr; // #6064: GetLodFromIndexArray's bound
            if (pEntity->GetLodIndex() != -1 && pEntityArray)
              pLod =
                  GetLodFromIndexArray(pIplDef->staticIplIndex,
                                       pEntity->GetLodIndex(), pIplDef->name);
            if (pLod) {
              pEntity->SetLod(pLod);
              pLod->AddLodChild();

              if (ms_pEntitiesToUpdate)
                ms_pEntitiesToUpdate->push_back(pEntity);
            } else {
              pEntity->SetLod(nullptr);
            }

            pModelInfo = CModelInfo::GetModelInfo(pEntity->GetModelIndex());
            if (pModelInfo->GetLodDistanceUnscaled() > 150.0f)
              pIplDef->largeIpl = true;

            pEntity->Add();
            IncludeEntity(index, pEntity);

            pIplDef->bb += pEntity->GetBoundRect();
            break;
          }
          default:
            break;
          }
        }
      }
    }
  }

  return true;
}

void CIplStore::RemoveIpl(int32 index) {
  IplDef *pIplDef = ms_pPool->GetSlot(index);
  CBuildingPool &buildingPool = CPools::GetBuildingPool();
  CDummyPool &dummyPool = CPools::GetDummyPool();
  CObjectPool &objectPool = CPools::GetObjectPool();
  CEntity *pEntity;
  int32 i;

  pIplDef->loaded = false;

  for (i = pIplDef->firstBuilding; i <= pIplDef->lastBuilding; i++) {
    pEntity = buildingPool.GetSlot(i);
    if (pEntity && pEntity->GetIplIndex() == index) {
      CWorld::Remove(pEntity);
      delete pEntity;
    }
  }

  for (i = 0; i < objectPool.GetSize(); i++) {
    pEntity = objectPool.GetSlot(i);
    if (pEntity && pEntity->GetIplIndex() == index) {
      CObject *pObject = static_cast<CObject *>(pEntity);
      if (pObject->GetRelatedDummy())
        CWorld::Add(pObject->GetRelatedDummy());
      CWorld::Remove(pObject);
      delete pObject;
    }
  }

  for (i = pIplDef->firstDummy; i <= pIplDef->lastDummy; i++) {
    pEntity = dummyPool.GetSlot(i);
    if (pEntity && pEntity->GetIplIndex() == index) {
      CWorld::Remove(pEntity);
      delete pEntity;
    }
  }

  CTheCarGenerators::RemoveCarGenerators(index);
}

CRect &CIplStore::GetBoundingBox(int32 index) {
  IplDef *pIplDef = ms_pPool->GetSlot(index);
  return pIplDef->bb;
}

// Equivalent: one byte off, base and index swapped in the read of m_aFlags
// (docs/symptoms/*pool-flag-reads-have-two-register-orders*): the original has
// [edx + ecx], and this gives [ecx + edx]. The out-of-line GetJustIndex copies
// (4047e0, 404820, 404890) come with it
void CIplStore::IncludeEntity(int32 index, CEntity *pEntity) {
  IplDef *pIplDef = ms_pPool->GetSlot(index);

  if (pEntity->GetIsTypeBuilding()) {
    int32 index = CPools::GetBuildingPool().GetJustIndex(AsBuilding(pEntity));
    if (index < pIplDef->firstBuilding)
      pIplDef->firstBuilding = index;
    if (index > pIplDef->lastBuilding)
      pIplDef->lastBuilding = index;
  } else if (pEntity->GetIsTypeDummy()) {
    int32 index =
        CPools::GetDummyPool().GetJustIndex(static_cast<CDummy *>(pEntity));
    if (index < pIplDef->firstDummy)
      pIplDef->firstDummy = index;
    if (index > pIplDef->lastDummy)
      pIplDef->lastDummy = index;
  }
}

void CIplStore::AddIplsNeededAtPosn(const CVector &posn) {
  gCheckIplPosn = true;
  gIplPosn = posn;
}

void CIplStore::ClearIplsNeededAtPosn() { gCheckIplPosn = false; }

void CIplStore::EnableDynamicStreaming(int32 index, bool bEnable) {
  IplDef *pIplDef = ms_pPool->GetSlot(index);
  pIplDef->ignore = !bEnable;
}

int32 CIplStore::FindRelatedIplSlot(const char *pFilename) {
  const char *pName = strrchr(pFilename, '\\');
  char name[32];

  if (pName == nullptr)
    return -1;

  const char *pDot = strchr(pName, '.');
  if (pDot == nullptr)
    return -1;

  pName++;
  int32 i = 0;
  while (pName != pDot)
    name[i++] = *pName++;
  strcpy(&name[i], "_stream");
  return FindIplSlot(name);
}

int32 CIplStore::SetupRelatedIpls(const char *pFilename, int32 index,
                                  std::vector<CEntity *> *pLoadedBuildings) {
  bool bInterior = false;
  const char *pName = strrchr(pFilename, '\\');
  char name[32];

  if (pName == nullptr)
    return 0;

  const char *pDot = strchr(pName, '.');
  if (pDot == nullptr)
    return 0;

  pName++;
  int32 i = 0;
  while (pName != pDot)
    name[i++] = *pName++;
  name[i] = '\0';

  if (!stricmp(name, "gen_int1") || !stricmp(name, "gen_int2") ||
      !stricmp(name, "gen_int3") || !stricmp(name, "gen_int4") ||
      !stricmp(name, "gen_int5") || !stricmp(name, "gen_intb") ||
      !stricmp(name, "savehous") || !stricmp(name, "stadint") ||
      !stricmp(name, "int_la") || !stricmp(name, "int_sf") ||
      !stricmp(name, "int_veg") || !stricmp(name, "int_cont") ||
      !stricmp(name, "levelmap"))
    bInterior = true;

  strcpy(&name[i], "_stream");

  ms_pEntitiesToUpdate = pLoadedBuildings;
  size_t numBefore = pLoadedBuildings->size();

  if (CColAccel::isCacheLoading()) {
    for (int32 i = 0; i < ms_pPool->GetSize(); i++) {
      IplDef *pIplDef = ms_pPool->GetSlot(i);
      if (pIplDef) {
        if (!strnicmp(name, pIplDef->name, strlen(name))) {
          *pIplDef = CColAccel::getIplDef(i);
          pIplDef->staticIplIndex = index;
          pIplDef->interior = bInterior;
          pIplDef->loaded = false;
          ms_pQuadTree->AddItem(pIplDef, pIplDef->bb);
        }
      }
    }
  } else {
    for (int32 i = 0; i < ms_pPool->GetSize(); i++) {
      IplDef *pIplDef = ms_pPool->GetSlot(i);
      if (pIplDef) {
        if (!strnicmp(name, pIplDef->name, strlen(name))) {
          pIplDef->staticIplIndex = index;
          pIplDef->interior = bInterior;
          EnableDynamicStreaming(i, true);
          CStreaming::RequestIpl(i, STRFLAG_FORCE_LOAD);
        }
      }
    }

    CStreaming::LoadAllRequestedModels(false);
  }

  int32 num = (int32)(pLoadedBuildings->size() - numBefore);
  ms_pEntitiesToUpdate = nullptr;

  return num;
}

void CIplStore::RemoveRelatedIpls(int32 index) {
  for (int32 i = 0; i < ms_pPool->GetSize(); i++) {
    IplDef *pIplDef = ms_pPool->GetSlot(i);
    if (pIplDef && pIplDef->staticIplIndex == index)
      CStreaming::RemoveIpl(i);
  }
}

void SetIfIplIsRequired(const CVector2D &posn, void *data) {
  IplDef *pIplDef = static_cast<IplDef *>(data);

  if (pIplDef->interior) {
    if (entityAreaCode != AREA_MAIN_MAP &&
        pIplDef->bb.DoesIntersect(posn, -140.0f))
      pIplDef->required = true;
  } else {
    if (pIplDef->bb.IsInside(posn))
      pIplDef->required = true;
  }
}

void SetIfInteriorIplIsRequired(const CVector2D &posn, void *data) {
  IplDef *pIplDef = static_cast<IplDef *>(data);

  if (pIplDef->interior && pIplDef->bb.DoesIntersect(posn, -140.0f))
    pIplDef->required = true;
}

extern CMatrixLinkList gMatrixList; // Placeable.cpp

// #5729: SetIplsRequired's further test: an IPL within ms_fIplLoadMargin of the
// rect's centre is required too
float CIplStore::ms_fIplLoadMargin;

// #5729: whether the pools an IPL's instances fill have room for more than PC's
// range: the further IPLs load only while they have, so a full pool leaves them
// unloaded (until there's room) instead of crashing in LoadObjectInstance or
// CEntity::Add. Counted every IPL_ROOM_CHECK_FRAMES calls: each count walks a
// pool
#define IPL_ROOM_CHECK_FRAMES 30

static const char *const IplPoolNames[NUM_IPL_POOLS] = {
    "buildings", "dummies", "PtrNode singles", "PtrNode doubles", "matrices"};
#define NUM_MATRICES_KNOWN 16000 // Placeable.cpp's NUM_MATRICES, for the log
int32 CIplStore::IplPoolFree(int32 pool) {
  switch (pool) {
  case IPL_POOL_BUILDINGS:
    return CPools::GetBuildingPool().GetNoOfFreeSpaces();
  case IPL_POOL_DUMMIES:
    return CPools::GetDummyPool().GetNoOfFreeSpaces();
  case IPL_POOL_PTRNODE_SINGLES:
    return CPools::GetPtrNodeSingleLinkPool().GetNoOfFreeSpaces();
  case IPL_POOL_PTRNODE_DOUBLES:
    return CPools::GetPtrNodeDoubleLinkPool().GetNoOfFreeSpaces();
  default:
    return gMatrixList.GetNumFree();
  }
}
int32 CIplStore::IplPoolSize(int32 pool) {
  switch (pool) {
  case IPL_POOL_BUILDINGS:
    return CPools::GetBuildingPool().GetSize();
  case IPL_POOL_DUMMIES:
    return CPools::GetDummyPool().GetSize();
  case IPL_POOL_PTRNODE_SINGLES:
    return CPools::GetPtrNodeSingleLinkPool().GetSize();
  case IPL_POOL_PTRNODE_DOUBLES:
    return CPools::GetPtrNodeDoubleLinkPool().GetSize();
  default:
    return NUM_MATRICES_KNOWN;
  }
}
// the first pool with less than need[pool] free, or -1
int32 CIplStore::IplPoolShort(const int32 *need) {
  for (int32 pool = 0; pool < NUM_IPL_POOLS; pool++) {
    if (IplPoolFree(pool) < need[pool])
      return pool;
  }
  return -1;
}

// #5729: what was left unloaded for want of room, on stderr: the first
// IPL_SKIP_LOG_FULL in full, then a count every IPL_SKIP_LOG_MS, and the totals
// by pool at the end (CIplStore::Shutdown). At the pools' sizes nothing should
// be in it
#define IPL_SKIP_LOG_FULL 20
#define IPL_SKIP_LOG_MS 5000
int32 CIplStore::ms_anIplSkips[NUM_IPL_POOLS];
int32 CIplStore::ms_nIplSkipsLogged;
int32 CIplStore::ms_nIplSkipsSinceLog;
uint32 CIplStore::ms_nIplSkipLogTime;
void CIplStore::LogIplSkip(int32 pool, const char *what, const char *ipl,
                           int32 count, int32 model, const CVector &posn) {
  ms_anIplSkips[pool]++;
  if (ms_nIplSkipsLogged < IPL_SKIP_LOG_FULL) {
    ms_nIplSkipsLogged++;
    PortLogWarn(
        "streaming: the %s pool is full (%d of %d free): %s IPL %s skipped (%d "
        "instances; the first is "
        "model %d at %.0f %.0f %.0f)%s\n",
        IplPoolNames[pool], (int)IplPoolFree(pool), (int)IplPoolSize(pool),
        what, ipl, (int)count, (int)model, posn.x, posn.y, posn.z,
        ms_nIplSkipsLogged == IPL_SKIP_LOG_FULL
            ? "; from now on a count every 5 s"
            : "");
    ms_nIplSkipLogTime = CTimer::GetTimeInMilliseconds();
    return;
  }
  ms_nIplSkipsSinceLog++;
  if (CTimer::GetTimeInMilliseconds() - ms_nIplSkipLogTime >= IPL_SKIP_LOG_MS) {
    PortLogWarn("streaming: %d more IPLs skipped for a full pool in the last "
                "%d s (the last: %s, %s)\n",
                (int)ms_nIplSkipsSinceLog, IPL_SKIP_LOG_MS / 1000, ipl,
                IplPoolNames[pool]);
    ms_nIplSkipsSinceLog = 0;
    ms_nIplSkipLogTime = CTimer::GetTimeInMilliseconds();
  }
}

void CIplStore::LogIplSkipSummary() {
  if (ms_anIplSkips[0] + ms_anIplSkips[1] + ms_anIplSkips[2] +
          ms_anIplSkips[3] + ms_anIplSkips[4] >
      0)
    PortLogWarn("streaming: IPLs skipped for a full pool: buildings %d, "
                "dummies %d, PtrNode singles %d, PtrNode "
                "doubles %d, matrices %d\n",
                (int)ms_anIplSkips[0], (int)ms_anIplSkips[1],
                (int)ms_anIplSkips[2], (int)ms_anIplSkips[3],
                (int)ms_anIplSkips[4]);
}

bool CIplStore::IplRoomForFurther() {
  static int32 sinceCheck = IPL_ROOM_CHECK_FRAMES;
  static bool room;
  if (++sinceCheck < IPL_ROOM_CHECK_FRAMES)
    return room;
  sinceCheck = 0;
  // what a few large IPLs loading at once take at most, with room to spare
  static const int32 need[NUM_IPL_POOLS] = {4000, 2000, 30000, 3000, 2000};
  int32 pool = IplPoolShort(need);
  if (pool >= 0 && room)
    LogIplSkip(pool, "further", "(any further out than PC's range)", 0, -1,
               TheCamera.GetPosition());
  room = pool < 0;
  return room;
}

void CIplStore::SetIfIplIsRequiredFar(const CRect &rect, void *data) {
  IplDef *pIplDef = static_cast<IplDef *>(data);
  CVector2D centre((rect.left + rect.right) * 0.5f,
                   (rect.bottom + rect.top) * 0.5f);
  if (!pIplDef->interior &&
      pIplDef->bb.DoesIntersect(centre, ms_fIplLoadMargin))
    pIplDef->required = true;
}

void SetIfIplIsRequiredReducedBB(const CVector2D &posn, void *data) {
  IplDef *pIplDef = static_cast<IplDef *>(data);

  if (pIplDef->bb.DoesIntersect(posn, -160.0f) &&
      ((entityAreaCode != AREA_MAIN_MAP && pIplDef->interior) ||
       (entityAreaCode == AREA_MAIN_MAP && !pIplDef->interior)))
    pIplDef->required = true;
}

void CIplStore::SetIplsRequired(const CVector &posn, int32 areaCode) {
  if (areaCode == -1) {
    CPlayerPed *pPlayer = FindPlayerPed();
    if (pPlayer)
      entityAreaCode = pPlayer->GetAreaCode();
    else
      entityAreaCode = CGame::currArea;
  } else
    entityAreaCode = areaCode;

  if (entityAreaCode != AREA_MAIN_MAP && posn.z >= 900.0f)
    ms_pQuadTree->ForAllMatching(CVector2D(posn), SetIfInteriorIplIsRequired);
  else if (entityAreaCode == CGame::currArea) {
    ms_pQuadTree->ForAllMatching(CVector2D(posn), SetIfIplIsRequired);
    // #5729: PC loads a map IPL (its buildings, props and trees) once the
    // camera is within 200 m of its entities' bounds (350 m with one whose draw
    // range is over 150 m: LoadIpl's Grow). That was as far as PC drew them;
    // with a larger Draw Distance or DrawDistanceToFog they're drawn further,
    // so an IPL loading as the camera came up to it put a whole block of them
    // on screen at once, 200-450 m away. It's loaded that much further out
    // (CRenderer::GetIplLoadMargin, 0 at PC's 1.8 and below without
    // DrawDistanceToFog)
    ms_fIplLoadMargin = CRenderer::GetIplLoadMargin();
    if (ms_fIplLoadMargin > 0.0f && IplRoomForFurther())
      ms_pQuadTree->ForAllMatching(CRect(CVector2D(posn), ms_fIplLoadMargin),
                                   SetIfIplIsRequiredFar);
  } else
    ms_pQuadTree->ForAllMatching(CVector2D(posn), SetIfIplIsRequiredReducedBB);
}

// #5710: sa.ini's [Game] StreamingKeepCurrentIpls, 1 (none or one it can't
// read) or 0. Read once
int32 CIplStore::ms_nChosenKeepCurrentIpls = -1;

bool CIplStore::GetKeepCurrentIpls() {
  if (ms_nChosenKeepCurrentIpls < 0) {
    // CUserSettings::GetNamed checks the value (UserSettings.cpp's NamedKeys)
    // and says on stderr when it can't take one
    char value[16];
    ms_nChosenKeepCurrentIpls =
        CUserSettings::GetNamed("StreamingKeepCurrentIpls", value,
                                sizeof(value))
            ? atoi(value)
            : 1;
  }
  return ms_nChosenKeepCurrentIpls != 0;
}

void CIplStore::LoadIpls(CVector posn, bool bLoadScene) {
  if (CStreaming::IsStreamingDisabled())
    return;

  // #5710: PC moved the point the IPLs are kept around ahead of the player's
  // vehicle, by 80 times its move speed a time step (its Min caps that at 40 m
  // going east or north only, so going west or south it isn't capped), and kept
  // only the IPLs there. EnsureIplsAreInMemory then loads an IPL the player is
  // 190 m inside, synchronously, with the LOADCOL message. Above about 120 m/s
  // (a Hydra or a fast plane) going west or south the point ahead leaves the
  // IPL while the player is still 190 m inside it: the IPL was dropped here and
  // loaded again there, every frame, for 7 to 12 frames at each IPL's edge, 3
  // to 35 ms a frame on a hard disk (col1's measurements on #5710). Now, unless
  // StreamingKeepCurrentIpls is 0, the IPLs at the player's own position are
  // kept too
  const CVector ownPosn = posn;
  bool bAhead = false;
  CEntity *pPlayer = FindPlayerPed();
  if (pPlayer && !bLoadScene) {
    CVehicle *pVehicle = FindPlayerVehicle();
    if (pVehicle) {
      CVector vel = pVehicle->GetMoveSpeed();
      posn.x += CMaths::Min(40.0f, vel.x * 80.0f);
      posn.y += CMaths::Min(40.0f, vel.y * 80.0f);
      bAhead = true;
    }
  }

  SetIplsRequired(posn, -1);
  if (bAhead && GetKeepCurrentIpls())
    SetIplsRequired(ownPosn, -1);

  if (gCheckIplPosn)
    SetIplsRequired(gIplPosn, CGame::currArea);

  cleanup_entity_struct *pMissionEntities =
      CTheScripts::MissionCleanUp.GetMissionEntities();

  for (int32 j = 0; j < 75; j++) {
    cleanup_entity_struct *pMissionEntity = &pMissionEntities[j];
    CPhysical *pEntity = nullptr;

    if (pMissionEntity->Type == CLEANUP_CAR) {
      pEntity = CPools::GetVehiclePool().GetAt(pMissionEntity->Id);
      if (pEntity) {
        if (pEntity->m_pAttachToEntity)
          continue;
        if (pEntity->GetStatus() != STATUS_PHYSICS &&
            pEntity->GetStatus() != STATUS_SIMPLE &&
            pEntity->GetStatus() != STATUS_ABANDONED)
          continue;
      }
    } else if (pMissionEntity->Type == CLEANUP_CHAR) {
      CPed *pPed = CPools::GetPedPool().GetAt(pMissionEntity->Id);
      if (pPed) {
        if (pPed->m_pAttachToEntity)
          continue;
        if (pPed->GetPedState() == PED_DIE || pPed->GetPedState() == PED_DEAD)
          continue;
      }
      pEntity = pPed;
    } else {
      continue;
    }

    if (pEntity && !pEntity->m_nPhysicalFlags.bCoorsFrozenByScript &&
        !pEntity->m_nPhysicalFlags.bDontLoadCollision) {
      entityAreaCode = pEntity->GetAreaCode();
      ms_pQuadTree->ForAllMatching(CVector2D(pEntity->GetPosition()),
                                   SetIfIplIsRequiredReducedBB);
    }
  }

  for (int32 i = 1; i < MAX_IPLDEFS; i++) {
    if (IsValidSlot(i)) {
      IplDef *pIplDef = ms_pPool->GetSlot(i);
      if (!pIplDef->ignore) {
        if (pIplDef->required) {
          if (!pIplDef->loaded)
            CStreaming::RequestIpl(i,
                                   STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
          pIplDef->required = false;
        } else if (pIplDef->loaded) {
          CStreaming::RemoveIpl(i);
          if (pIplDef->ignoreWhenDeleted)
            pIplDef->ignore = true;
        }
      }
    }
  }

  if (!bLoadScene)
    gCheckIplPosn = false;
}

void CIplStore::EnsureIplsAreInMemory(const CVector &posn) {
  if (CStreaming::IsStreamingDisabled())
    return;

  // libGTASA's rows put the area test at depth 1 four lines below the second
  // FindPlayerPed (1028:14, 1032:5), past an else; an r15c splice of this
  // if/else gives libGTASA's rows exactly, Android's test inside the block
  // doesn't
  int32 areaCode;
  CEntity *pPlayer = FindPlayerPed();
  if (pPlayer)
    areaCode = FindPlayerPed()->GetAreaCode();
  else
    areaCode = CGame::currArea;

  if (areaCode != CGame::currArea)
    return;

  SetIplsRequired(posn, -1);

  for (int32 i = 1; i < MAX_IPLDEFS; i++) {
    IplDef *pIplDef = ms_pPool->GetSlot(i);

    if (pIplDef == nullptr || pIplDef->ignore)
      continue;

    if (pIplDef->required) {
      if (pIplDef->bb.DoesIntersect(CVector2D(posn), -190.0f) &&
          !CStreaming::HasModelLoaded(CStreaming::IplResource(i))) {
        CStreaming::RequestIpl(i, STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
        if (TheCamera.GetScreenFadeStatus() == CLEAR_SCREEN)
          FrontEndMenuManager.MessageScreen("LOADCOL", false, false);
        CTimer::Suspend();
        CStreaming::LoadAllRequestedModels(true);
        CTimer::Resume();
      }
      pIplDef->required = false;
    }
  }
}

void CIplStore::RequestIpls(const CVector &posn, int32 areaCode) {
  SetIplsRequired(posn, areaCode);

  for (int32 i = 1; i < MAX_IPLDEFS; i++) {
    IplDef *pIplDef = ms_pPool->GetSlot(i);

    if (pIplDef && pIplDef->required) {
      if (pIplDef->bb.DoesIntersect(CVector2D(posn), -190.0f))
        CStreaming::RequestIpl(i, STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
      pIplDef->required = false;
    }
  }
}

bool CIplStore::HaveIplsLoaded(const CVector &posn, int32 areaCode) {
  SetIplsRequired(posn, areaCode);

  for (int32 i = 1; i < MAX_IPLDEFS; i++) {
    IplDef *pIplDef = ms_pPool->GetSlot(i);

    if (pIplDef && pIplDef->required) {
      if (pIplDef->bb.DoesIntersect(CVector2D(posn), -190.0f) &&
          !pIplDef->loaded && !pIplDef->ignore) {
        while (i < MAX_IPLDEFS) {
          pIplDef = ms_pPool->GetSlot(i++);
          if (pIplDef)
            pIplDef->required = false;
        }
        return false;
      }
      pIplDef->required = false;
    }
  }

  return true;
}

void CIplStore::RemoveAllIpls() {
  for (int32 i = 1; i < MAX_IPLDEFS; i++) {
    if (IsValidSlot(i)) {
      if (!(CStreaming::GetIplFlags(i) &
            (STRFLAG_DONTDELETE | STRFLAG_MISSION_REQUIRED)))
        CStreaming::RemoveIpl(i);
    }
  }
}

void CIplStore::LoadAllRemainingIpls() {
  for (int32 i = 1; i < MAX_IPLDEFS; i++) {
    IplDef *pIplDef = ms_pPool->GetSlot(i);

    if (pIplDef && pIplDef->bb.IsInvalid()) {
      if (CColAccel::isCacheLoading()) {
        *pIplDef = CColAccel::getIplDef(i);
        pIplDef->loaded = false;
        ms_pQuadTree->AddItem(pIplDef, pIplDef->bb);
      } else {
        CStreaming::RequestIpl(i, STRFLAG_FORCE_LOAD | STRFLAG_PRIORITY_LOAD);
        CStreaming::LoadAllRequestedModels(true);
        CStreaming::RemoveIpl(i);
      }
    }
  }
}

// Equivalent: one byte off, base and index swapped in the read of m_aFlags
// (docs/symptoms/*pool-flag-reads-have-two-register-orders*): the original has
// [edx + eax], and this gives [eax + edx]
void CIplStore::RequestIplAndIgnore(int32 index) {
  IplDef *pIplDef = ms_pPool->GetSlot(index);
  CStreaming::RequestIpl(index, STRFLAG_FORCE_LOAD);
  pIplDef->ignore = true;
  pIplDef->ignoreWhenDeleted = false;
}

// Equivalent: one byte off, base and index swapped in the read of m_aFlags
// (docs/symptoms/*pool-flag-reads-have-two-register-orders*): the original has
// [edx + eax], and this gives [eax + edx]
void CIplStore::RemoveIplAndIgnore(int32 index) {
  IplDef *pIplDef = ms_pPool->GetSlot(index);
  CStreaming::RemoveIpl(index);
  pIplDef->ignore = true;
  pIplDef->ignoreWhenDeleted = false;
}

// Equivalent: one byte off, base and index swapped in the read of m_aFlags
// (docs/symptoms/*pool-flag-reads-have-two-register-orders*): the original has
// [edx + eax], and this gives [eax + edx]
void CIplStore::RemoveIplWhenFarAway(int32 index) {
  IplDef *pIplDef = ms_pPool->GetSlot(index);
  pIplDef->ignore = false;
  pIplDef->ignoreWhenDeleted = true;
}

// #6064: as many as there are static IPLs with instances, where PC had 40
// (an IPL's staticIplIndex is an int16)
int32 CIplStore::GetNewIplEntityIndexArray(int32 size) {
  if ((int32)ms_entityIndexArrays.size() > INT16_MAX) {
    PortLogWarn("ipl: more than %d IPL files with instances; their streamed "
                "IPLs' LODs are left out\n",
                INT16_MAX + 1);
    return -1;
  }
  ms_entityIndexArrays.emplace_back(size);
  return (int32)ms_entityIndexArrays.size() - 1;
}

CEntity **CIplStore::GetIplEntityIndexArray(int32 ipl) {
  return ms_entityIndexArrays[ipl].data();
}

// New (#6064): a streamed instance's LOD, the static IPL's instance lodIndex,
// or none (said in the log) for an index past the static IPL's instances: PC
// read past its array
CEntity *CIplStore::GetLodFromIndexArray(int32 ipl, int32 lodIndex,
                                         const char *pIplName) {
  const std::vector<CEntity *> &entities = ms_entityIndexArrays[ipl];
  if (lodIndex >= 0 && lodIndex < (int32)entities.size() && entities[lodIndex])
    return entities[lodIndex];
  PortLogWarn("%s: an instance's LOD %d isn't one of its IPL's %d; it has "
              "none\n",
              pIplName, lodIndex, (int32)entities.size());
  return nullptr;
}
