// handy.h first: the original's layout places it. Its DESTROYATOMIC (4c54e0) is
// the original's first copy, ahead of BaseModelInfo.h's ~CBaseModelInfo;
// without this line it comes in later, through 2DEffect.h
#include "ModelInfo.h"
#include "../Collision/TempColModels.h"
#include "../Core/KeyGen.h"
#include "../Renderer/2DEffect.h"
#include "../RwStuff/handy.h"
#include "BaseModelInfo.h"
#include "PedModelInfo.h"
#include "TimeModelInfo.h"
#include "VehicleModelInfo.h"
#include "WeaponModelInfo.h"

#include <algorithm>
#include <stdio.h>

static CStore<CAtomicModelInfo, NUM_ATOMIC_MODEL_INFOS> ms_atomicModelStore;
static CStore<CDamageAtomicModelInfo, NUM_DAMAGE_ATOMIC_MODEL_INFOS>
    ms_damageAtomicModelStore;
static CStore<CLodAtomicModelInfo, NUM_LOD_ATOMIC_MODEL_INFOS> ms_lodModelStore;
static CStore<CTimeModelInfo, NUM_TIME_MODEL_INFOS> ms_timeModelStore;
static CStore<CLodTimeModelInfo, NUM_LOD_TIME_MODEL_INFOS> ms_lodTimeModelStore;
static CStore<CWeaponModelInfo, NUM_WEAPON_MODEL_INFOS> ms_weaponModelStore;
static CStore<CClumpModelInfo, NUM_CLUMP_MODEL_INFOS> ms_clumpModelStore;
static CStore<CVehicleModelInfo, NUM_VEHICLE_MODEL_INFOS> ms_vehicleModelStore;
static CStore<CPedModelInfo, NUM_PED_MODEL_INFOS> ms_pedModelStore;

// libGTASA DWARF: ModelInfo.cpp:58, a file static there (was d2fxModels, the
// label's name)
CStore<C2dEffect, NUM_2DEFFECTS> ms_2dEffectStore;

CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[NUM_MODEL_INFOS];
int32 CModelInfo::ms_lastPositionSearched = 0;
std::unordered_map<uint32, std::vector<int32>> CModelInfo::ms_idsByKey;
std::unordered_map<const CBaseModelInfo *, int32> CModelInfo::ms_idOfModel;
std::unordered_map<int32, CModelInfo::ModelName> CModelInfo::ms_nameOfId;

// New (#6064): ModelInfo.h has the name index's comment
void CModelInfo::AddToNameIndex(uint32 key, int32 index) {
  std::vector<int32> &ids = ms_idsByKey[key];
  ids.insert(std::lower_bound(ids.begin(), ids.end(), index), index);
}

void CModelInfo::RemoveFromNameIndex(uint32 key, int32 index) {
  auto found = ms_idsByKey.find(key);
  if (found == ms_idsByKey.end())
    return;
  std::vector<int32> &ids = found->second;
  auto at = std::lower_bound(ids.begin(), ids.end(), index);
  if (at != ids.end() && *at == index)
    ids.erase(at);
  if (ids.empty())
    ms_idsByKey.erase(found);
}

void CModelInfo::SetModelInfo(int32 index, CBaseModelInfo *pModelInfo) {
  CBaseModelInfo *pOld = ms_modelInfoPtrs[index];
  if (pOld) {
    RemoveFromNameIndex(pOld->GetHashKey(), index);
    ms_idOfModel.erase(pOld);
    ms_nameOfId.erase(index);
  }
  ms_modelInfoPtrs[index] = pModelInfo;
  if (pModelInfo) {
    AddToNameIndex(pModelInfo->GetHashKey(), index);
    ms_idOfModel[pModelInfo] = index;
  }
}

// a model's new name (CBaseModelInfo::SetModelName), for a model in the table
void CModelInfo::NoteModelName(CBaseModelInfo *pModelInfo, uint32 oldKey,
                               const char *pName) {
  auto found = ms_idOfModel.find(pModelInfo);
  if (found == ms_idOfModel.end())
    return;
  RemoveFromNameIndex(oldKey, found->second);
  AddToNameIndex(pModelInfo->GetHashKey(), found->second);
  ModelName name;
  snprintf(name.text, sizeof(name.text), "%s", pName ? pName : "");
  ms_nameOfId[found->second] = name;
}

const char *CModelInfo::GetModelName(int32 index) {
  auto found = ms_nameOfId.find(index);
  return found == ms_nameOfId.end() ? "" : found->second.text;
}

int32 CModelInfo::GetModelIdFromName(const char *pName) {
  int32 index = -1;
  if (pName == nullptr || pName[0] == '\0' ||
      GetModelInfo(pName, &index) == nullptr)
    return -1;
  return index;
}

// Android's
void CModelInfo::Initialise() {
  int32 i;

  for (i = 0; i < NUM_MODEL_INFOS; i++)
    ms_modelInfoPtrs[i] = nullptr;
  ms_idsByKey.clear(); // #6064
  ms_idOfModel.clear();
  ms_nameOfId.clear(); // #6065

  ms_atomicModelStore.Init();
  ms_damageAtomicModelStore.Init();
  ms_lodModelStore.Init();
  ms_timeModelStore.Init();
  ms_lodTimeModelStore.Init();
  ms_weaponModelStore.Init();
  ms_clumpModelStore.Init();
  ms_vehicleModelStore.Init();
  ms_pedModelStore.Init();
  ms_2dEffectStore.Init();

  CAtomicModelInfo *pModelInfo1 = AddAtomicModel(MODELID_CAR_DOOR);
  pModelInfo1->SetColModel(&CTempColModels::ms_colModelDoor1, false);
  pModelInfo1->SetTexDictionary("generic");
  pModelInfo1->SetLodDistance(CAR_PART_LOD_DISTANCE);

  CAtomicModelInfo *pModelInfo2 = AddAtomicModel(MODELID_CAR_BUMPER);
  pModelInfo2->SetColModel(&CTempColModels::ms_colModelBumper1, false);
  pModelInfo2->SetTexDictionary("generic");
  pModelInfo2->SetLodDistance(CAR_PART_LOD_DISTANCE);

  CAtomicModelInfo *pModelInfo3 = AddAtomicModel(MODELID_CAR_PANEL);
  pModelInfo3->SetColModel(&CTempColModels::ms_colModelPanel1, false);
  pModelInfo3->SetTexDictionary("generic");
  pModelInfo3->SetLodDistance(CAR_PART_LOD_DISTANCE);

  CAtomicModelInfo *pModelInfo4 = AddAtomicModel(MODELID_CAR_BONNET);
  pModelInfo4->SetColModel(&CTempColModels::ms_colModelBonnet1, false);
  pModelInfo4->SetTexDictionary("generic");
  pModelInfo4->SetLodDistance(CAR_PART_LOD_DISTANCE);

  CAtomicModelInfo *pModelInfo5 = AddAtomicModel(MODELID_CAR_BOOT);
  pModelInfo5->SetColModel(&CTempColModels::ms_colModelBoot1, false);
  pModelInfo5->SetTexDictionary("generic");
  pModelInfo5->SetLodDistance(CAR_PART_LOD_DISTANCE);

  CAtomicModelInfo *pModelInfo6 = AddAtomicModel(MODELID_CAR_WHEEL);
  pModelInfo6->SetColModel(&CTempColModels::ms_colModelWheel1, false);
  pModelInfo6->SetTexDictionary("generic");
  pModelInfo6->SetLodDistance(CAR_PART_LOD_DISTANCE);

  CAtomicModelInfo *pModelInfo7 = AddAtomicModel(MODELID_BODYPART_1);
  pModelInfo7->SetColModel(&CTempColModels::ms_colModelBodyPart1, false);
  pModelInfo7->SetTexDictionary("generic");
  pModelInfo7->SetLodDistance(CAR_PART_LOD_DISTANCE);

  CAtomicModelInfo *pModelInfo8 = AddAtomicModel(MODELID_BODYPART_2);
  pModelInfo8->SetColModel(&CTempColModels::ms_colModelBodyPart2, false);
  pModelInfo8->SetTexDictionary("generic");
  pModelInfo8->SetLodDistance(CAR_PART_LOD_DISTANCE);
}

void CModelInfo::ReInit2dEffects() {
  ms_2dEffectStore.Init();

  for (int32 i = 0; i < NUM_MODEL_INFOS; i++) {
    if (ms_modelInfoPtrs[i])
      ms_modelInfoPtrs[i]->Init2dEffects();
  }
}

void CModelInfo::ShutDown() {
  ms_atomicModelStore.ForAllItemsUsed(&CAtomicModelInfo::Shutdown);
  ms_damageAtomicModelStore.ForAllItemsUsed(&CDamageAtomicModelInfo::Shutdown);
  ms_lodModelStore.ForAllItemsUsed(&CLodAtomicModelInfo::Shutdown);
  ms_timeModelStore.ForAllItemsUsed(&CTimeModelInfo::Shutdown);
  ms_lodTimeModelStore.ForAllItemsUsed(&CLodTimeModelInfo::Shutdown);
  ms_weaponModelStore.ForAllItemsUsed(&CWeaponModelInfo::Shutdown);
  ms_clumpModelStore.ForAllItemsUsed(&CClumpModelInfo::Shutdown);
  ms_vehicleModelStore.ForAllItemsUsed(&CVehicleModelInfo::Shutdown);
  ms_pedModelStore.ForAllItemsUsed(&CPedModelInfo::Shutdown);
  ms_2dEffectStore.ForAllItemsUsed(&C2dEffect::Shutdown);

  ms_atomicModelStore.SetItemsUsed(0);
  ms_damageAtomicModelStore.SetItemsUsed(0);
  ms_lodModelStore.SetItemsUsed(0);
  ms_timeModelStore.SetItemsUsed(0);
  ms_lodTimeModelStore.SetItemsUsed(0);
  ms_weaponModelStore.SetItemsUsed(0);
  ms_clumpModelStore.SetItemsUsed(0);
  ms_vehicleModelStore.SetItemsUsed(0);
  ms_pedModelStore.SetItemsUsed(0);
  ms_2dEffectStore.SetItemsUsed(0);
}

// #6064: PC walked ms_modelInfoPtrs from the last id found to the end, then
// back from it to 0: the first id at or after it with the name, or else the
// last before it. The name index's ids are in order, so the same id is found
// there
CBaseModelInfo *CModelInfo::GetModelInfo(const char *pName, int32 *pIndex) {
  uint32 hashKey = CKeyGen::GetUppercaseKey(pName);

  auto found = ms_idsByKey.find(hashKey);
  if (found == ms_idsByKey.end())
    return nullptr;

  const std::vector<int32> &ids = found->second;
  auto at = std::lower_bound(ids.begin(), ids.end(), ms_lastPositionSearched);
  int32 i = at != ids.end() ? *at : ids.back();
  if (pIndex)
    *pIndex = i;

  ms_lastPositionSearched = i;
  return ms_modelInfoPtrs[i];
}

// #6064: the first id with the key, as PC's walk from 0 found
CBaseModelInfo *CModelInfo::GetModelInfoFromHashKey(uint32 key, int32 *pIndex) {
  auto found = ms_idsByKey.find(key);
  if (found == ms_idsByKey.end())
    return nullptr;

  int32 i = found->second.front();
  if (pIndex)
    *pIndex = i;

  return ms_modelInfoPtrs[i];
}

CBaseModelInfo *CModelInfo::GetModelInfoUInt16(const char *pName,
                                               UInt16 *pIndex) {
  int32 val = 0;
  CBaseModelInfo *pData = GetModelInfo(pName, &val);

  if (pIndex)
    *pIndex = val;

  return pData;
}

CBaseModelInfo *CModelInfo::GetModelInfo(const char *pName, int32 start,
                                         int32 end) {
  uint32 hashKey = CKeyGen::GetUppercaseKey(pName);

  // #6064: the first id from start with the name, as PC's walk found
  auto found = ms_idsByKey.find(hashKey);
  if (found == ms_idsByKey.end())
    return nullptr;

  const std::vector<int32> &ids = found->second;
  auto at = std::lower_bound(ids.begin(), ids.end(), start);
  if (at == ids.end() || *at > end)
    return nullptr;

  return ms_modelInfoPtrs[*at];
}

CStore<C2dEffect, NUM_2DEFFECTS> &CModelInfo::Get2dEffectStore() {
  return ms_2dEffectStore;
}

Bool8 CModelInfo::IsBoatModel(int32 index) {
  CVehicleModelInfo *pVehicleInfo;
  CBaseModelInfo *pBaseInfo = GetModelInfo(index);

  if (pBaseInfo == nullptr)
    return false;

  if (pBaseInfo->GetModelType() == MI_TYPE_VEHICLE) {
    pVehicleInfo = AsVehicleModelInfo(GetModelInfo(index));
    if (pVehicleInfo->GetVehicleClass() == VEHICLE_TYPE_BOAT)
      return true;
  }

  return false;
}

// PC's script commands took a model id from the script with no test against
// the NUM_MODEL_INFOS models, so a wrong one read the memory past
// ms_modelInfoPtrs (or before it) as a model info, or past the streaming's
// table as a model's streaming info (#6173). Those commands do nothing now for
// an id outside the table: a test fails, a value read is 0, a handle -1. Not a
// function of PC's: real name unknown, named from its use in the script
// commands
bool CModelInfo::IsModelIndexValid(int32 index) {
  // #6065: the ids past the stock ranges too, but not the ones between, which
  // are the other kinds' streaming ids (ModelInfo.h)
  return index >= 0 && index < NUM_MODEL_INFOS &&
         (index < MODEL_ID_STOCK_END || index >= MODEL_ID_EXTRA_START);
}

Bool8 CModelInfo::IsCarModel(int32 index) {
  CVehicleModelInfo *pVehicleInfo;
  CBaseModelInfo *pBaseInfo = GetModelInfo(index);

  if (pBaseInfo == nullptr)
    return false;

  if (pBaseInfo->GetModelType() == MI_TYPE_VEHICLE) {
    pVehicleInfo = AsVehicleModelInfo(GetModelInfo(index));
    if (pVehicleInfo->GetVehicleClass() == VEHICLE_TYPE_CAR)
      return true;
  }

  return false;
}

Bool8 CModelInfo::IsTrainModel(int32 index) {
  CVehicleModelInfo *pVehicleInfo;
  CBaseModelInfo *pBaseInfo = GetModelInfo(index);

  if (pBaseInfo == nullptr)
    return false;

  if (pBaseInfo->GetModelType() == MI_TYPE_VEHICLE) {
    pVehicleInfo = AsVehicleModelInfo(GetModelInfo(index));
    if (pVehicleInfo->GetVehicleClass() == VEHICLE_TYPE_TRAIN)
      return true;
  }

  return false;
}

Bool8 CModelInfo::IsHeliModel(int32 index) {
  CVehicleModelInfo *pVehicleInfo;
  CBaseModelInfo *pBaseInfo = GetModelInfo(index);

  if (pBaseInfo == nullptr)
    return false;

  if (pBaseInfo->GetModelType() == MI_TYPE_VEHICLE) {
    pVehicleInfo = AsVehicleModelInfo(GetModelInfo(index));
    if (pVehicleInfo->GetVehicleClass() == VEHICLE_TYPE_HELI)
      return true;
  }

  return false;
}

Bool8 CModelInfo::IsPlaneModel(int32 index) {
  CVehicleModelInfo *pVehicleInfo;
  CBaseModelInfo *pBaseInfo = GetModelInfo(index);

  if (pBaseInfo == nullptr)
    return false;

  if (pBaseInfo->GetModelType() == MI_TYPE_VEHICLE) {
    pVehicleInfo = AsVehicleModelInfo(GetModelInfo(index));
    if (pVehicleInfo->GetVehicleClass() == VEHICLE_TYPE_PLANE)
      return true;
  }

  return false;
}

Bool8 CModelInfo::IsBikeModel(int32 index) {
  CVehicleModelInfo *pVehicleInfo;
  CBaseModelInfo *pBaseInfo = GetModelInfo(index);

  if (pBaseInfo == nullptr)
    return false;

  if (pBaseInfo->GetModelType() == MI_TYPE_VEHICLE) {
    pVehicleInfo = AsVehicleModelInfo(GetModelInfo(index));
    if (pVehicleInfo->GetVehicleClass() == VEHICLE_TYPE_BIKE)
      return true;
  }

  return false;
}

Bool8 CModelInfo::IsFakePlaneModel(int32 index) {
  CVehicleModelInfo *pVehicleInfo;
  CBaseModelInfo *pBaseInfo = GetModelInfo(index);

  if (pBaseInfo == nullptr)
    return false;

  if (pBaseInfo->GetModelType() == MI_TYPE_VEHICLE) {
    pVehicleInfo = AsVehicleModelInfo(GetModelInfo(index));
    if (pVehicleInfo->GetVehicleClass() == VEHICLE_TYPE_FAKE_PLANE)
      return true;
  }

  return false;
}

Bool8 CModelInfo::IsMonsterTruckModel(int32 index) {
  CVehicleModelInfo *pVehicleInfo;
  CBaseModelInfo *pBaseInfo = GetModelInfo(index);

  if (pBaseInfo == nullptr)
    return false;

  if (pBaseInfo->GetModelType() == MI_TYPE_VEHICLE) {
    pVehicleInfo = AsVehicleModelInfo(GetModelInfo(index));
    if (pVehicleInfo->GetVehicleClass() == VEHICLE_TYPE_MONSTERTRUCK)
      return true;
  }

  return false;
}

Bool8 CModelInfo::IsQuadBikeModel(int32 index) {
  CVehicleModelInfo *pVehicleInfo;
  CBaseModelInfo *pBaseInfo = GetModelInfo(index);

  if (pBaseInfo == nullptr)
    return false;

  if (pBaseInfo->GetModelType() == MI_TYPE_VEHICLE) {
    pVehicleInfo = AsVehicleModelInfo(GetModelInfo(index));
    if (pVehicleInfo->GetVehicleClass() == VEHICLE_TYPE_QUADBIKE)
      return true;
  }

  return false;
}

Bool8 CModelInfo::IsBmxModel(int32 index) {
  CVehicleModelInfo *pVehicleInfo;
  CBaseModelInfo *pBaseInfo = GetModelInfo(index);

  if (pBaseInfo == nullptr)
    return false;

  if (pBaseInfo->GetModelType() == MI_TYPE_VEHICLE) {
    pVehicleInfo = AsVehicleModelInfo(GetModelInfo(index));
    if (pVehicleInfo->GetVehicleClass() == VEHICLE_TYPE_BMX)
      return true;
  }

  return false;
}

Bool8 CModelInfo::IsTrailerModel(int32 index) {
  CVehicleModelInfo *pVehicleInfo;
  CBaseModelInfo *pBaseInfo = GetModelInfo(index);

  if (pBaseInfo == nullptr)
    return false;

  if (pBaseInfo->GetModelType() == MI_TYPE_VEHICLE) {
    pVehicleInfo = AsVehicleModelInfo(GetModelInfo(index));
    if (pVehicleInfo->GetVehicleClass() == VEHICLE_TYPE_TRAILER)
      return true;
  }

  return false;
}

int32 CModelInfo::IsVehicleModelType(int32 index) {
  if (index >= NUM_MODEL_INFOS)
    return -1;

  CBaseModelInfo *pBaseInfo = GetModelInfo(index);

  if (pBaseInfo == nullptr)
    return -1;

  if (pBaseInfo->GetModelType() == MI_TYPE_VEHICLE)
    return static_cast<CVehicleModelInfo *>(pBaseInfo)->GetVehicleClass();

  return -1;
}

CAtomicModelInfo *CModelInfo::AddAtomicModel(int32 index) {
  CAtomicModelInfo *pModel = ms_atomicModelStore.GetNextItem();

  pModel->Init();
  SetModelInfo(index, pModel);

  return pModel;
}

CDamageAtomicModelInfo *CModelInfo::AddDamageAtomicModel(int32 index) {
  CDamageAtomicModelInfo *pModel = ms_damageAtomicModelStore.GetNextItem();

  pModel->Init();
  SetModelInfo(index, pModel);

  return pModel;
}

CLodAtomicModelInfo *CModelInfo::AddLodAtomicModel(int32 index) {
  CLodAtomicModelInfo *pModel = ms_lodModelStore.GetNextItem();

  pModel->Init();
  SetModelInfo(index, pModel);

  return pModel;
}

CTimeModelInfo *CModelInfo::AddTimeModel(int32 index) {
  CTimeModelInfo *pModel = ms_timeModelStore.GetNextItem();

  pModel->Init();
  SetModelInfo(index, pModel);

  return pModel;
}

CLodTimeModelInfo *CModelInfo::AddLodTimeModel(int32 index) {
  CLodTimeModelInfo *pModel = ms_lodTimeModelStore.GetNextItem();

  pModel->Init();
  SetModelInfo(index, pModel);

  return pModel;
}

CWeaponModelInfo *CModelInfo::AddWeaponModel(int32 index) {
  CWeaponModelInfo *pModel = ms_weaponModelStore.GetNextItem();

  pModel->Init();
  SetModelInfo(index, pModel);

  return pModel;
}

CClumpModelInfo *CModelInfo::AddClumpModel(int32 index) {
  CClumpModelInfo *pModel = ms_clumpModelStore.GetNextItem();

  pModel->Init();
  SetModelInfo(index, pModel);

  return pModel;
}

CVehicleModelInfo *CModelInfo::AddVehicleModel(int32 index) {
  CVehicleModelInfo *pModel = ms_vehicleModelStore.GetNextItem();

  pModel->Init();
  SetModelInfo(index, pModel);

  return pModel;
}

CPedModelInfo *CModelInfo::AddPedModel(int32 index) {
  CPedModelInfo *pModel = ms_pedModelStore.GetNextItem();

  pModel->Init();
  SetModelInfo(index, pModel);

  return pModel;
}
