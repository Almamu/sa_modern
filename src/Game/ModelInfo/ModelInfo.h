// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "../Templates/Store.h"
#include "BaseModelInfo.h" // GetColModel's and GetBoundingBox's bodies in the class need CBaseModelInfo

// not <string>: the C++ library's <cstdio> undefines the ports' fopen
// (gtasa_linux_compat.h), and this header is in many units
#include <unordered_map>
#include <vector>

class C2dEffect;
class CAtomicModelInfo;
class CBaseModelInfo;
class CClumpModelInfo;
class CBoundingBox;
class CColModel;
class CDamageAtomicModelInfo;
class CLodAtomicModelInfo;
class CLodTimeModelInfo;
class CPedModelInfo;
class CTimeModelInfo;
class CVehicleModelInfo;
class CWeaponModelInfo;

// The models CModelInfo::Initialise adds itself. Android's names, not the
// original's (unconfirmed)
#define MODELID_CAR_DOOR 374
#define MODELID_CAR_BUMPER 375
#define MODELID_CAR_PANEL 376
#define MODELID_CAR_BONNET 377
#define MODELID_CAR_BOOT 378
#define MODELID_CAR_WHEEL 379
#define MODELID_BODYPART_1 380
#define MODELID_BODYPART_2 381

// the model ids: PC's 20000, and (#6065) the ids past the stock ranges, from
// NUM_RESOURCE_IDS (Streaming.h) to the last an int16 holds, as CEntity's
// m_nModelIndex and the saved model ids do. The ids from MODEL_ID_STOCK_END to
// NUM_RESOURCE_IDS are the texture dictionaries' and the other kinds' streaming
// ids, never a model's (CModelInfo::IsModelIndexValid)
#define NUM_MODEL_INFOS 32768
#define MODEL_ID_STOCK_END 20000   // real name unknown: PC's NUM_MODEL_INFOS
#define MODEL_ID_EXTRA_START 26316 // real name unknown: NUM_RESOURCE_IDS

// the model info stores' sizes (ModelInfo.cpp). Real names unknown: Android has
// the literals. #6064: each is its store's first block, and a store takes
// another block of its size when it's full (CStore), so the .ide files' models
// are only bounded by their ids (CFileLoader::IsModelIdLoadable)
#define NUM_ATOMIC_MODEL_INFOS 14000     // real name unknown
#define NUM_DAMAGE_ATOMIC_MODEL_INFOS 70 // real name unknown
#define NUM_LOD_ATOMIC_MODEL_INFOS 1     // real name unknown
#define NUM_TIME_MODEL_INFOS 169         // real name unknown
#define NUM_LOD_TIME_MODEL_INFOS 1       // real name unknown
#define NUM_WEAPON_MODEL_INFOS 51        // real name unknown
#define NUM_CLUMP_MODEL_INFOS 92         // real name unknown
#define NUM_VEHICLE_MODEL_INFOS 212      // real name unknown
#define NUM_PED_MODEL_INFOS 278          // real name unknown
#define NUM_2DEFFECTS                                                          \
  100 // real name unknown: the 2d effects the models' own effects come from
      // (ms_2dEffectStore)

// Initialise's LOD distance for the car parts and body parts above. Real name
// unknown: Android has the literal
#define CAR_PART_LOD_DISTANCE 80.0f // real name unknown

class CModelInfo {
  static CBaseModelInfo *ms_modelInfoPtrs[NUM_MODEL_INFOS];
  static int32 ms_lastPositionSearched;
  // new (#6064): the name index, each name's hash key to the ids that have it
  // (in order), and each model info's id, kept by SetModelInfo and
  // SetModelName (NoteModelName). The lookups by name find in it the id PC's
  // walks through ms_modelInfoPtrs found
  static std::unordered_map<uint32, std::vector<int32>> ms_idsByKey;
  static std::unordered_map<const CBaseModelInfo *, int32> ms_idOfModel;
  // new (#6065): each model's name, as its .ide line gave it (the model infos
  // keep only its key), for what a save keeps of a mod's models by name
  struct ModelName {
    char text[24]; // the .ide loaders' 24-character buffers
  };
  static std::unordered_map<int32, ModelName> ms_nameOfId;
  static void AddToNameIndex(uint32 key, int32 index);
  static void RemoveFromNameIndex(uint32 key, int32 index);

public:
  static void Initialise();
  static CBaseModelInfo *
  GetModelInfo(int32 nModelIndex); // defined after the class
  static void ResetModelInfoSearch() { ms_lastPositionSearched = 0; }
  static CBaseModelInfo *GetModelInfoUInt16(const char *pName, UInt16 *pIndex);
  static CBaseModelInfo *GetModelInfo(const char *pName, int32 *pIndex);
  static CBaseModelInfo *GetModelInfo(const char *pName, int32 start,
                                      int32 end);
  static CBaseModelInfo *GetModelInfoFromHashKey(uint32 key, int32 *pIndex);
  static CStore<C2dEffect, NUM_2DEFFECTS> &Get2dEffectStore();
  static CAtomicModelInfo *AddAtomicModel(int32 index);
  static CDamageAtomicModelInfo *AddDamageAtomicModel(int32 index);
  static CLodAtomicModelInfo *AddLodAtomicModel(int32 index);
  static CTimeModelInfo *AddTimeModel(int32 index);
  static CLodTimeModelInfo *AddLodTimeModel(int32 index);
  static CWeaponModelInfo *AddWeaponModel(int32 index);
  static CClumpModelInfo *AddClumpModel(int32 index);
  static CVehicleModelInfo *AddVehicleModel(int32 index);
  static CPedModelInfo *AddPedModel(int32 index);
  // libGTASA's DWARF declares this (ModelInfo.h:75); no libGTASA unit defines
  // it
  static void ConstructMloClumps();
  // #6064: out of line, as it keeps the name index (ModelInfo.cpp)
  static void SetModelInfo(int32 index, CBaseModelInfo *pModelInfo);
  static void NoteModelName(CBaseModelInfo *pModelInfo, uint32 oldKey,
                            const char *pName);
  // #6065: a model's name (ms_nameOfId), "" for none; and the id of a name,
  // -1 for none
  static const char *GetModelName(int32 index);
  static int32 GetModelIdFromName(const char *pName);
  // libGTASA's DWARF declares this (ModelInfo.h:103 private); no libGTASA unit
  // defines it
private:
  static void RemoveModelInfo(int32);

public:
  // Whether a script's model id names one of ms_modelInfoPtrs' entries
  // (#6173): the model commands that take one ignore one that doesn't
  static bool IsModelIndexValid(int32 index);
  static Bool8 IsCarModel(int32 index);
  static Bool8 IsHeliModel(int32 index);
  static Bool8 IsPlaneModel(int32 index);
  static Bool8 IsBoatModel(int32 index);
  static Bool8 IsTrainModel(int32 index);
  static Bool8 IsBikeModel(int32 index);
  static Bool8 IsFakePlaneModel(int32 index);
  static Bool8 IsMonsterTruckModel(int32 index);
  static Bool8 IsQuadBikeModel(int32 index);
  static Bool8 IsBmxModel(int32 index);
  static Bool8 IsTrailerModel(int32 index);
  static int32 IsVehicleModelType(int32 index);
  static void ReInit2dEffects();
  static void ShutDown();
  static CColModel &GetColModel(int32 i) {
    return GetModelInfo(i)->GetColModel();
  }
  static CBoundingBox &GetBoundingBox(int32 i) {
    return GetModelInfo(i)->GetBoundingBox();
  }
};

// after the class, where libGTASA's DWARF has it (ModelInfo.h:110), so
// GetColModel(int) and GetBoundingBox(int) in the class (82 and 83) call it
// before its body: cl 13 compiles them, and every caller, at the end of the
// unit (#3750)
inline CBaseModelInfo *CModelInfo::GetModelInfo(int32 nModelIndex) {
  // #6065: an id outside the table is no model. PC read whatever was before or
  // past ms_modelInfoPtrs; the ids a save or a script gives (uint16s and
  // int32s) go past the 32768 ids now as they went past PC's 20000
  if (nModelIndex < 0 || nModelIndex >= NUM_MODEL_INFOS)
    return nullptr;
  return ms_modelInfoPtrs[nModelIndex];
}
