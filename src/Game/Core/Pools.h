#pragma once

#include "../Templates/Pool.h"
#include "dma.h"

class CBuilding;
class CColModel;
class CCopPed;
class CCutsceneObject;
class CDummy;
class CEntryInfoNode;
class CEvent;
class CHeli;
class CPlane;
class CNodeRoute;
class CObject;
class CPatrolRoute;
class CPed;
class CPedAttractor;
class CPedIntelligence;
class CPointRoute;
class CPtrNodeDoubleLink;
class CPtrNodeSingleLink;
class CTask;
class CTaskAllocator;
class CTaskAllocatorPlayerCommandAttack;
class CVehicle;

// Types used here whose definition isn't in the DWARF: char [128], char [236],
// char [68]

// CPools::Initialise's pool sizes. Real names unknown: neither Android's text
// nor libGTASA's DWARF names them (Android has the same literals, with larger
// PtrNode, building and dummy pools); named in Android's NUM_ convention.
// #5729: the PtrNode (single), building and dummy pools are larger than PC's:
// with a Draw Distance over 1.8 or DrawDistanceToFog the map's streamed IPLs
// load further out (CIplStore::SetIplsRequired), and a full dummy pool was a
// crash (CDummyObject's new in CFileLoader::LoadObjectInstance)
#define NUM_PTRNODE_SINGLES                                                    \
  200000 // real name unknown; #5729: PC 70000 (Pools.h's comment below)
#define NUM_PTRNODE_DOUBLES 20000 // real name unknown; #5729: PC 3200
// #6062: the ped, vehicle, object and entry-info-node pools (and the ones
// that follow the peds: PedIntelligence, the routes, the task allocators and
// the attractors) are sized at the start from sa.ini's [Game] Pool* keys
// (CPools::Initialise), each between PC's size and its most, and never moved.
// PC's sizes (the _SAVED ones) are also the slots a save can name: a save holds
// the peds', vehicles' and objects' handles, so what the scripts make takes
// those slots first (CPool::NewInSavedRange, docs/saves.md). The most peds
// and vehicles are the replay's: its packets hold a ped's slot in a byte, and
// a vehicle's slot plus one (CPacketPedUpdate, CPacketVehicleUpdate)
#define NUM_ENTRYINFONODES_SAVED 500 // real name unknown: PC's
// each entity takes one per sector list it's in: 600 objects more than PC's
// at Grove Street took 976 of 1000 (lim2's stress run), and a full pool is a
// crash (CPhysical::Add's new entry made on NULL)
#define NUM_ENTRYINFONODES_DEFAULT 4000
#define NUM_ENTRYINFONODES_MOST 20000
#define NUM_PEDS_SAVED 140 // real name unknown: PC's
#define NUM_PEDS_DEFAULT 255
#define NUM_PEDS_MOST 256
#define NUM_VEHICLES_SAVED 110 // real name unknown: PC's
#define NUM_VEHICLES_DEFAULT 255
#define NUM_VEHICLES_MOST 255
#define NUM_BUILDINGS                                                          \
  32000 // real name unknown; #5729: PC 13000; under 32767, IplDef's int16
        // firstBuilding/lastBuilding
#define NUM_OBJECTS_SAVED 350 // real name unknown: PC's
#define NUM_OBJECTS_DEFAULT 1000
#define NUM_OBJECTS_MOST 4000
#define NUM_DUMMIES 16000 // real name unknown; #5729: PC 2500
// #5778: PC's 10150 held the map's collision with about 160 to spare: the
// models' CColModels (one per model with collision, made as the map's collision
// files load) took about 9990 of it, and each loaded vehicle and ped model
// takes one more. A vehicle limit above PC's let enough vehicle models in to
// fill it, a crash (new CColModel's NULL in ClumpCollisionStreamRead). With all
// 212 vehicle models loaded at Draw Distance 4 it held 10232 (vlim1's
// measurements). Each model info holds one CColModel at most, and ModelInfo.h's
// stores have 14874 model infos in all, so 15000 can't be full
#define NUM_COLMODELS 15000 // real name unknown; #5778: PC 10150
// #5824: the tasks and events more peds need (Car and Pedestrian Spawn Distance
// let the population reach about 110 of the ped pool's 140, where PC's stayed
// under 40): a full pool's New is NULL, and a task or event made on it a crash.
// Neither pool is saved. PC 500 and 200
#define NUM_TASKS 1500 // real name unknown; #5824: PC 500
#define NUM_EVENTS 600 // real name unknown; #5824: PC 200
// PC's; #6062: times the ped pool over PC's (CPools::Initialise), rounded up
// to POOL_PED_SCALED_STEP: twice PC's at 255 peds. PedIntelligence has one per
// ped, the ped pool's size
#define NUM_POINTROUTES 64    // real name unknown
#define NUM_PATROLROUTES 32   // real name unknown
#define NUM_NODEROUTES 64     // real name unknown
#define NUM_TASKALLOCATORS 16 // real name unknown
#define NUM_PEDATTRACTORS 64  // real name unknown
#define POOL_PED_SCALED_STEP 16

// The slots sized by hand, in bytes: each is its pool's largest class's size
// (Pools.cpp checks them under GTA_PORT). Real names unknown: libGTASA's DWARF
// has only the char arrays
#if !defined(__aarch64__) && !defined(_WIN64) && !defined(__LP64__)
#define TASK_POOL_SLOT_SIZE 128 // real name unknown
#define EVENT_POOL_SLOT_SIZE 68 // real name unknown
#else
#define TASK_POOL_SLOT_SIZE 168 // real name unknown
#define EVENT_POOL_SLOT_SIZE 88 // real name unknown
#endif
#if !defined(_WIN64) && !defined(__LP64__)
#define PEDATTRACTOR_POOL_SLOT_SIZE 196 // real name unknown
#else
// the 64-bit port's (#4421): CPedScriptedAttractor and
// CPedTriggerScriptAttractor, the largest, are 256 bytes on x86-64 (Android has
// 236 on both its builds, for its own CPedAttractor)
#define PEDATTRACTOR_POOL_SLOT_SIZE 256 // real name unknown
#endif
// the 64-bit port's vehicle slot (#4421): CPlane's size on x86-64
#define VEHICLE_POOL_SLOT_SIZE_64 3136 // real name unknown

using CPtrNodeSingleLinkPool = CPool<CPtrNodeSingleLink, CPtrNodeSingleLink>;

using CPtrNodeDoubleLinkPool = CPool<CPtrNodeDoubleLink, CPtrNodeDoubleLink>;

using CEntryInfoNodePool = CPool<CEntryInfoNode, CEntryInfoNode>;

using CPedPool = CPool<CPed, CCopPed>;

// Each pool's second argument is its largest class, which the arm64 build's
// 8-byte pointers change. The original has these typedefs on the same lines in
// both builds (57, 91 and 92), so it chose them elsewhere, by a macro or an
// earlier conditional; which one, and the macro it tested, is unconfirmed (here
// __aarch64__). The 64-bit port's
// (#4421) take arm64's sizes, which x86-64's largest classes fit as well
// (Pools.cpp checks it under GTA_PORT), but the vehicle pool's slot is sized by
// hand: CPlane as its argument would need CPlane.h in every unit that reads the
// pool, where PC's units include Heli.h. CPlane is 3,136 bytes on x86-64
#if !defined(__aarch64__) && !defined(_WIN64) && !defined(__LP64__)
typedef class CPool<CVehicle, CHeli> CVehiclePool;
#else
using CVehiclePool = CPool<CVehicle, char[VEHICLE_POOL_SLOT_SIZE_64]>;
#endif

using CBuildingPool = CPool<CBuilding, CBuilding>;

using CObjectPool = CPool<CObject, CCutsceneObject>;

using CDummyPool = CPool<CDummy, CDummy>;

using CColModelPool = CPool<CColModel, CColModel>;

using CTaskPool = CPool<CTask, char[TASK_POOL_SLOT_SIZE]>;

using CEventPool = CPool<CEvent, char[EVENT_POOL_SLOT_SIZE]>;

using CPointRoutePool = CPool<CPointRoute, CPointRoute>;

using CPatrolRoutePool = CPool<CPatrolRoute, CPatrolRoute>;

using CNodeRoutePool = CPool<CNodeRoute, CNodeRoute>;

using CTaskAllocatorPool =
    CPool<CTaskAllocator, CTaskAllocatorPlayerCommandAttack>;

using CPedIntelligencePool = CPool<CPedIntelligence, CPedIntelligence>;

using CPedAttractorPool =
    CPool<CPedAttractor, char[PEDATTRACTOR_POOL_SLOT_SIZE]>;

class CPools {
public:
  static CPtrNodeSingleLinkPool *ms_pPtrNodeSingleLinkPool;
  static CPtrNodeDoubleLinkPool *ms_pPtrNodeDoubleLinkPool;
  static CEntryInfoNodePool *ms_pEntryInfoNodePool;
  static CPedPool *ms_pPedPool;
  static CVehiclePool *ms_pVehiclePool;
  static CBuildingPool *ms_pBuildingPool;
  static CObjectPool *ms_pObjectPool;
  static CDummyPool *ms_pDummyPool;
  static CColModelPool *ms_pColModelPool;
  static CTaskPool *ms_pTaskPool;
  static CEventPool *ms_pEventPool;
  static CPointRoutePool *ms_pPointRoutePool;
  static CPatrolRoutePool *ms_pPatrolRoutePool;
  static CNodeRoutePool *ms_pNodeRoutePool;
  static CTaskAllocatorPool *ms_pTaskAllocatorPool;
  static CPedIntelligencePool *ms_pPedIntelligencePool;
  static CPedAttractorPool *ms_pPedAttractorPool;
  // #6062: true while what's made is named by its handle in a save: the
  // scripts' peds, vehicles and objects (CTheScripts::Process) and the car
  // generators' cars (CCarGenerator::DoInternalProcessing, CARGENERATORS'
  // LatestCarID). They take the slots a save can name first (CPool::
  // NewInSavedRange)
  static bool ms_bMakingSaved;
  // PC saves only the ped and object pools here, and stops if the peds fail.
  // Inline: the original has their copies among
  // GenericGameStorage_overlap.cpp's (5d0880, 5d0890), its one caller's (#3751)
  static bool Save() {
    if (!SavePedPool())
      return false;
    return SaveObjectPool();
  }
  static bool Load() {
    if (!LoadPedPool())
      return false;
    return LoadObjectPool();
  }
  static bool SavePedPool();
  static bool LoadPedPool();
  static bool SaveVehiclePool();
  static bool LoadVehiclePool();
  static bool SaveObjectPool();
  static bool LoadObjectPool();
  static bool SavePedTasks();
  static bool LoadPedTasks();
  static void MakeSureSlotInObjectPoolIsEmpty(Int32 Slot);
  static Int32 CheckBuildingAtomics();
  static void Initialise();
  static void ShutDown();
  static void CheckPoolsEmpty();
  static CPtrNodeSingleLinkPool &GetPtrNodeSingleLinkPool() {
    return *ms_pPtrNodeSingleLinkPool;
  }
  static CPtrNodeDoubleLinkPool &GetPtrNodeDoubleLinkPool() {
    return *ms_pPtrNodeDoubleLinkPool;
  }
  static CEntryInfoNodePool &GetEntryInfoNodePool() {
    return *ms_pEntryInfoNodePool;
  }
  static CPedPool &GetPedPool() { return *ms_pPedPool; }
  static CVehiclePool &GetVehiclePool() { return *ms_pVehiclePool; }
  static CBuildingPool &GetBuildingPool() { return *ms_pBuildingPool; }
  static CObjectPool &GetObjectPool() { return *ms_pObjectPool; }
  static CDummyPool &GetDummyPool() { return *ms_pDummyPool; }
  static CColModelPool &GetColModelPool() { return *ms_pColModelPool; }
  static CTaskPool &GetTaskPool() { return *ms_pTaskPool; }
  static CEventPool &GetEventPool() { return *ms_pEventPool; }
  static CPointRoutePool &GetPointRoutePool() { return *ms_pPointRoutePool; }
  static CPatrolRoutePool &GetPatrolRoutePool() { return *ms_pPatrolRoutePool; }
  static CNodeRoutePool &GetNodeRoutePool() { return *ms_pNodeRoutePool; }
  static CTaskAllocatorPool &GetTaskAllocatorPool() {
    return *ms_pTaskAllocatorPool;
  }
  static CPedIntelligencePool &GetPedIntelligencePool() {
    return *ms_pPedIntelligencePool;
  }
  static CPedAttractorPool &GetPedAttractorPool() {
    return *ms_pPedAttractorPool;
  }
  static bool IsMakingSaved() { return ms_bMakingSaved; }
  static void SetMakingSaved(bool b) { ms_bMakingSaved = b; }
  static int32 GetPedRef(CPed *pPed);
  static CPed *GetPed(int32 nRef);
  static int32 GetVehicleRef(CVehicle *pVehicle);
  static CVehicle *GetVehicle(int32 nRef);
  static int32 GetObjectRef(CObject *pObject);
  static CObject *GetObject(int32 nRef);

  // sa_modern's (#6062), not PC's: a pool that follows the peds scaled with
  // them (Pools.cpp; CReferences::Init's references too)
  static int32 ScaleWithPeds(int32 nSaved, int32 nPeds);

private:
  // sa_modern's (#6062), not PC's: a pool's size from sa.ini (Pools.cpp)
  static int32 ChoosePoolSize(const char *pKey, int32 byDefault);
};
