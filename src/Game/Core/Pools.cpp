#include "Pools.h"
#include "../Collision/ColModel.h"
#include "../Control/Route.h"
#include "../Objects/CutsceneObject.h"
#include "../Peds/PedIntelligence.h"
#include "../Peds/copped.h"
#include "../Task/Task.h"
#include "../Vehicles/Heli.h"
#include "Dummy.h"
#include "EntryInfoNode.h"
#include "PtrList.h"
#include "UserSettings.h"
#include "World.h"
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../Buildings/Building.h"
#include "../Task/TaskAllocator/taskallocator.h"
#include "../Weapons/ProjectileInfo.h"

// The original's .bss (b74484-b744c8) has these in this order, Android's: cl
// lays out globals with an initialiser after the others, in definition order
// (docs/decompiling.md, "The order of a file's .bss"), where without one
// Pools.h's inlines, which read them all, would decide it. Android has none on
// them; the `= NULL`s stand for what the PC binary shows and neither binary can
// spell out.
CPtrNodeSingleLinkPool *CPools::ms_pPtrNodeSingleLinkPool = nullptr;
CPtrNodeDoubleLinkPool *CPools::ms_pPtrNodeDoubleLinkPool = nullptr;
CEntryInfoNodePool *CPools::ms_pEntryInfoNodePool = nullptr;
CPedPool *CPools::ms_pPedPool = nullptr;
CVehiclePool *CPools::ms_pVehiclePool = nullptr;
CBuildingPool *CPools::ms_pBuildingPool = nullptr;
CObjectPool *CPools::ms_pObjectPool = nullptr;
CDummyPool *CPools::ms_pDummyPool = nullptr;
CColModelPool *CPools::ms_pColModelPool = nullptr;
CTaskPool *CPools::ms_pTaskPool = nullptr;
CEventPool *CPools::ms_pEventPool = nullptr;
CPointRoutePool *CPools::ms_pPointRoutePool = nullptr;
CPatrolRoutePool *CPools::ms_pPatrolRoutePool = nullptr;
CNodeRoutePool *CPools::ms_pNodeRoutePool = nullptr;
CTaskAllocatorPool *CPools::ms_pTaskAllocatorPool = nullptr;
CPedIntelligencePool *CPools::ms_pPedIntelligencePool = nullptr;
CPedAttractorPool *CPools::ms_pPedAttractorPool = nullptr;
bool CPools::ms_bMakingSaved = false;

// #6062: a pool's size from sa.ini's [Game] key (its range checked there:
// UserSettings.cpp's NamedKeys), byDefault without one
int32 CPools::ChoosePoolSize(const char *pKey, int32 byDefault) {
  char value[16];
  if (!CUserSettings::GetNamed(pKey, value, sizeof(value)))
    return byDefault;
  return atoi(value);
}

// PC's size of a pool that follows the peds, times the ped pool over PC's,
// rounded up to POOL_PED_SCALED_STEP; PC's with PC's peds
int32 CPools::ScaleWithPeds(int32 nSaved, int32 nPeds) {
  int32 nSize = (nSaved * nPeds + NUM_PEDS_SAVED - 1) / NUM_PEDS_SAVED;
  if (nPeds == NUM_PEDS_SAVED)
    return nSaved;
  return (nSize + POOL_PED_SCALED_STEP - 1) / POOL_PED_SCALED_STEP *
         POOL_PED_SCALED_STEP;
}

// In Android's order: with Initialise first, cl writes the CPool copies class
// by class in Initialise's order, as the original's object has them
// (54f6d0-54ff10, 550180-550ef0)
// #6062: the ped, vehicle, object and entry-info-node pools' sizes are
// sa.ini's, chosen here once (PC's literals otherwise); the ped, vehicle and
// object pools keep PC's sizes as the slots a save can name (CPool::
// SetSavedSize)
void CPools::Initialise() {
  const int32 nPeds = ChoosePoolSize("PoolPeds", NUM_PEDS_DEFAULT);
  const int32 nVehicles = ChoosePoolSize("PoolVehicles", NUM_VEHICLES_DEFAULT);
  const int32 nObjects = ChoosePoolSize("PoolObjects", NUM_OBJECTS_DEFAULT);
  const int32 nEntryInfoNodes =
      ChoosePoolSize("PoolEntryInfoNodes", NUM_ENTRYINFONODES_DEFAULT);

  ms_pPtrNodeSingleLinkPool =
      new CPtrNodeSingleLinkPool(NUM_PTRNODE_SINGLES, "PtrNode Single");
  ms_pPtrNodeDoubleLinkPool =
      new CPtrNodeDoubleLinkPool(NUM_PTRNODE_DOUBLES, "PtrNode Double");
  ms_pEntryInfoNodePool =
      new CEntryInfoNodePool(nEntryInfoNodes, "EntryInfoNode");
  ms_pPedPool = new CPedPool(nPeds, "Peds");
  ms_pPedPool->SetSavedSize(NUM_PEDS_SAVED);
  ms_pVehiclePool = new CVehiclePool(nVehicles, "Vehicles");
  ms_pVehiclePool->SetSavedSize(NUM_VEHICLES_SAVED);
  ms_pBuildingPool = new CBuildingPool(NUM_BUILDINGS, "Buildings");
  ms_pObjectPool = new CObjectPool(nObjects, "Objects");
  ms_pObjectPool->SetSavedSize(NUM_OBJECTS_SAVED);
  ms_pDummyPool = new CDummyPool(NUM_DUMMIES, "Dummys");
  ms_pColModelPool = new CColModelPool(NUM_COLMODELS, "ColModel");
  ms_pTaskPool = new CTaskPool(NUM_TASKS, "Task");
  ms_pEventPool = new CEventPool(NUM_EVENTS, "Event");
  ms_pPointRoutePool =
      new CPointRoutePool(ScaleWithPeds(NUM_POINTROUTES, nPeds), "PointRoute");
  ms_pPatrolRoutePool = new CPatrolRoutePool(
      ScaleWithPeds(NUM_PATROLROUTES, nPeds), "PatrolRoute");
  ms_pNodeRoutePool =
      new CNodeRoutePool(ScaleWithPeds(NUM_NODEROUTES, nPeds), "NodeRoute");
  ms_pTaskAllocatorPool = new CTaskAllocatorPool(
      ScaleWithPeds(NUM_TASKALLOCATORS, nPeds), "TaskAllocator");
  ms_pPedIntelligencePool = new CPedIntelligencePool(nPeds, "PedIntelligence");
  ms_pPedAttractorPool = new CPedAttractorPool(
      ScaleWithPeds(NUM_PEDATTRACTORS, nPeds), "PedAttractors");
}

void CPools::ShutDown() {
  printf("Shutdown pool started\n");

  delete ms_pPtrNodeSingleLinkPool;
  delete ms_pPtrNodeDoubleLinkPool;
  delete ms_pEntryInfoNodePool;
  delete ms_pPedPool;
  delete ms_pVehiclePool;
  delete ms_pBuildingPool;
  delete ms_pObjectPool;
  delete ms_pDummyPool;
  delete ms_pColModelPool;
  delete ms_pTaskPool;
  delete ms_pEventPool;
  delete ms_pPointRoutePool;
  delete ms_pPatrolRoutePool;
  delete ms_pNodeRoutePool;
  delete ms_pTaskAllocatorPool;
  delete ms_pPedIntelligencePool;
  delete ms_pPedAttractorPool;

  printf("Shutdown pool done\n");
}

void CPools::CheckPoolsEmpty() {
  CObjectPool &pool = GetObjectPool();
  CObject *pObject;
  int32 i = pool.GetSize();

  while (i--) {
    pObject = pool.GetSlot(i);
    if (pObject && pObject->ObjectCreatedBy == GAME_OBJECT) {
      printf("Offending object: MI:%d Coors:%f %f %f\n",
             pObject->GetModelIndex(), pObject->GetPosition().x,
             pObject->GetPosition().y, pObject->GetPosition().z);
    }
  }

  printf("pools have been cleared \n");
}

int32 CPools::GetPedRef(CPed *pPed) { return ms_pPedPool->GetIndex(pPed); }

CPed *CPools::GetPed(int32 nRef) { return ms_pPedPool->GetAt(nRef); }

int32 CPools::GetVehicleRef(CVehicle *pVehicle) {
  return ms_pVehiclePool->GetIndex(pVehicle);
}

CVehicle *CPools::GetVehicle(int32 nRef) {
  return ms_pVehiclePool->GetAt(nRef);
}

int32 CPools::GetObjectRef(CObject *pObject) {
  return ms_pObjectPool->GetIndex(pObject);
}

CObject *CPools::GetObject(int32 nRef) { return ms_pObjectPool->GetAt(nRef); }

void CPools::MakeSureSlotInObjectPoolIsEmpty(Int32 Slot) {
  if (!GetObjectPool().GetIsFree(Slot)) {
    CObject *pOldObject = GetObjectPool().GetSlot(Slot);
    if (pOldObject->ObjectCreatedBy == TEMP_OBJECT) {
      CWorld::Remove(pOldObject);
      delete pOldObject;
    } else if (!CProjectileInfo::RemoveIfThisIsAProjectile(pOldObject)) {
      CObject *pNewObject = new CObject(pOldObject->GetModelIndex(), false);
      CWorld::Remove(pOldObject);
      // a whole pool slot (CCutsceneObject's size): the original's object has
      // GetStorageSize's copy (54f690, mov eax, 19Ch) first in the object
      // pool's run, so the size is read through it
      memcpy(static_cast<void *>(pNewObject), static_cast<void *>(pOldObject),
             CObjectPool::GetStorageSize());
      CWorld::Add(pNewObject);
      pOldObject->m_pRwObject = nullptr;
      delete pOldObject;
      pNewObject->pReferences = nullptr;
    }
  }
}

Int32 CPools::CheckBuildingAtomics() {
  // PC walks the building pool here and checks nothing
  return -1;
}

// The pools sized by hand in Pools.h hold their largest classes, as measured
// for x86-64 (#4421): a class that outgrew its pool's slot would be written
// past it
#include "../Event/Events.h"
#include "../Peds/PedAttractor.h"
#include "../Task/TaskGoTo.h"
#include "../Vehicles/Planes.h"
static_assert(sizeof(CTaskSimpleSlideToCoord) <= sizeof(CTaskPool::StorageType),
              "CTaskPool's slot is too small");
static_assert(sizeof(CEventDamage) <= sizeof(CEventPool::StorageType),
              "CEventPool's slot is too small");
static_assert(sizeof(CPedScriptedAttractor) <=
                  sizeof(CPedAttractorPool::StorageType),
              "CPedAttractorPool's slot is too small");
static_assert(sizeof(CPedTriggerScriptAttractor) <=
                  sizeof(CPedAttractorPool::StorageType),
              "CPedAttractorPool's slot is too small");
static_assert(sizeof(CPlane) <= sizeof(CVehiclePool::StorageType),
              "CVehiclePool's slot is too small");
static_assert(sizeof(CHeli) <= sizeof(CVehiclePool::StorageType),
              "CVehiclePool's slot is too small");
