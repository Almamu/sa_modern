#include "references.h"
#include "../Buildings/Building.h"
#include "../Objects/CutsceneObject.h"
#include "../Peds/PedGroup.h"
#include "../Peds/PlayerPed.h"
#include "../Peds/copped.h"
#include "../Vehicles/Heli.h"
#include "Entity.h"
#include "Pools.h"
#include "player.h"

CReference *CReferences::pEmptyList;
CReference *CReferences::aRefs;
int32 CReferences::nNumRefs;

void CReferences::Init() {
  int32 C;

  // #6202: PC's 3000 for PC's 140 peds, scaled with the ped pool (#6062,
  // sa.ini's PoolPeds), whose peds hold most of them (their scanners, tasks
  // and events). PC's static array was full in the Windows dumps already
  int32 nRefs =
      CPools::ScaleWithPeds(NUM_REFERENCES, CPools::GetPedPool().GetSize());
  if (nRefs < NUM_REFERENCES) // never fewer than PC's
    nRefs = NUM_REFERENCES;
  if (aRefs == nullptr || nNumRefs != nRefs) {
    delete[] aRefs;
    aRefs = new CReference[nRefs];
    nNumRefs = nRefs;
  }

  pEmptyList = &aRefs[0];

  for (C = 0; C < nNumRefs; C++) {
    aRefs[C].pNext = &aRefs[C] + 1;
    aRefs[C].ppReferenceAddress = nullptr;
  }

  aRefs[nNumRefs - 1].pNext = nullptr;
}

Int32 CReferences::ListSize(CReference *pListHead) {
  CReference *pRef = pListHead;
  Int32 Size = 0;

  while (pRef) {
    pRef = pRef->pNext;
    Size++;
  }

  return Size;
}

void CEntity::RegisterReference(CEntity **ppAddress) {
  if (GetIsTypeBuilding() && !m_nFlags.bIsTempBuilding &&
      !m_nFlags.bIsProcObject && GetIplIndex() == 0)
    return;

  CReference *pRef, *pNewRef;

  pRef = pReferences;
  while (pRef) {
    if (pRef->ppReferenceAddress == reinterpret_cast<void **>(ppAddress))
      return;
    pRef = pRef->pNext;
  }

  CEntity *pEntity;

  if (CReferences::pEmptyList == nullptr) {
    CPedPool &pedPool = CPools::GetPedPool();
    int32 i = pedPool.GetSize();
    while (i--) {
      pEntity = pedPool.GetSlot(i);
      if (pEntity) {
        pEntity->PruneReferences();
        if (CReferences::pEmptyList)
          break;
      }
    }
  }

  if (CReferences::pEmptyList == nullptr) {
    CVehiclePool &vehiclePool = CPools::GetVehiclePool();
    int32 i = vehiclePool.GetSize();
    while (i--) {
      pEntity = vehiclePool.GetSlot(i);
      if (pEntity) {
        pEntity->PruneReferences();
        if (CReferences::pEmptyList)
          break;
      }
    }
  }

  if (CReferences::pEmptyList == nullptr) {
    CObjectPool &objectPool = CPools::GetObjectPool();
    int32 i = objectPool.GetSize();
    while (i--) {
      pEntity = objectPool.GetSlot(i);
      if (pEntity) {
        pEntity->PruneReferences();
        if (CReferences::pEmptyList)
          break;
      }
    }
  }

  // A fix of PC's own bug (#6202): PC stopped at the objects, so a
  // reference a building still had to a pointer that had moved on (to another
  // ground under a ped, another plant entry) was only freed when the building
  // streamed out, and once those filled the list, REGREF did nothing: the
  // pointer wasn't cleared when its entity was deleted. In the Windows dumps a
  // homie's hold task kept its bottle after the object was deleted, then held
  // whatever object took the slot next (a pole, a fence) or crashed. As a last
  // resort every building is pruned, which frees them all at once
  if (CReferences::pEmptyList == nullptr) {
    CBuildingPool &buildingPool = CPools::GetBuildingPool();
    int32 i = buildingPool.GetSize();
    while (i--) {
      pEntity = buildingPool.GetSlot(i);
      if (pEntity && pEntity->pReferences)
        pEntity->PruneReferences();
    }
  }

  // the list's head copied before the test: with Android's test of pEmptyList
  // itself, the optimiser knows it's set after each loop's break and threads
  // the breaks past the test into the block (`retarget known` to line 114 in
  // the logging compiler's blocks lines), so cl saves ebx, esi and edi before
  // the first jne; the original's breaks go to the test, so its test wasn't the
  // global the breaks test
  pNewRef = CReferences::pEmptyList;
  if (pNewRef) {
    CReferences::pEmptyList = pNewRef->pNext;
    pNewRef->pNext = pReferences;
    pReferences = pNewRef;
    pNewRef->ppReferenceAddress = reinterpret_cast<void **>(ppAddress);
  }
}

void CEntity::CleanUpOldReference(CEntity **ppAddress) {
  if (pReferences) {
    CReference *pRef, **ppOldRef;

    ppOldRef = &pReferences;
    pRef = pReferences;
    while (pRef) {
      if (pRef->ppReferenceAddress == reinterpret_cast<void **>(ppAddress)) {
        *ppOldRef = pRef->pNext;
        pRef->pNext = CReferences::pEmptyList;
        CReferences::pEmptyList = pRef;
        pRef->ppReferenceAddress = nullptr;
        return;
      }
      ppOldRef = &pRef->pNext;
      pRef = pRef->pNext;
    }
  }
}

void CEntity::ResolveReferences() {
  CReference *pRef, *pLastRef;

  for (pRef = pReferences; pRef; pRef = pRef->pNext) {
    if (*pRef->ppReferenceAddress == this)
      *pRef->ppReferenceAddress = nullptr;
  }

  pRef = pReferences;
  if (pRef) {
    pLastRef = pRef;
    pLastRef->ppReferenceAddress = nullptr;
    while (pLastRef->pNext) {
      pLastRef = pLastRef->pNext;
      pLastRef->ppReferenceAddress = nullptr;
    }
    pLastRef->pNext = CReferences::pEmptyList;
    CReferences::pEmptyList = pReferences;
    pReferences = nullptr;
  }
}

void CEntity::PruneReferences() {
  CReference *pRef, **ppRef, *pNextRef;

  pRef = pReferences;
  ppRef = &pReferences;
  while (pRef) {
    if (*pRef->ppReferenceAddress != this) {
      pNextRef = pRef->pNext;
      *ppRef = pNextRef;
      pRef->pNext = CReferences::pEmptyList;
      CReferences::pEmptyList = pRef;
      pRef->ppReferenceAddress = nullptr;
      pRef = pNextRef;
    } else {
      ppRef = &pRef->pNext;
      pRef = pRef->pNext;
    }
  }
}

void CReferences::RemoveReferencesToPlayer() {
  if (FindPlayerVehicle())
    FindPlayerVehicle()->ResolveReferences();

  if (FindPlayerPed()) {
    FindPlayerPed()->ResolveReferences();
    CPedGroups::ms_groups[FindPlayerPed()->GetPlayerData()->m_PlayerGroup]
        .GetGroupMembership()
        ->SetLeader(FindPlayerPed());
    CPedGroups::ms_groups[FindPlayerPed()->GetPlayerData()->m_PlayerGroup]
        .Process();
  }
}

void CReferences::PruneAllReferencesInWorld() {
  CPedPool &PedPool = CPools::GetPedPool();
  CPed *pPed;
  int32 i = PedPool.GetSize();
  while (i--) {
    pPed = PedPool.GetSlot(i);
    if (pPed)
      pPed->PruneReferences();
  }

  CVehiclePool &VehiclePool = CPools::GetVehiclePool();
  CVehicle *pVeh;
  i = VehiclePool.GetSize();
  while (i--) {
    pVeh = VehiclePool.GetSlot(i);
    if (pVeh)
      pVeh->PruneReferences();
  }

  CObjectPool &ObjectPool = CPools::GetObjectPool();
  CObject *pObj;
  i = ObjectPool.GetSize();
  while (i--) {
    pObj = ObjectPool.GetSlot(i);
    if (pObj)
      pObj->PruneReferences();
  }
}
