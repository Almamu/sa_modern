// Not PC's (#6065): what a save keeps of a mod's models, by name
// (SaveModContent.h).
#include "SaveModContent.h"

#include <stdio.h>
#include <string.h>

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../FrontEnd/hud.h"
#include "../ModelInfo/ModelInfo.h"
#include "../ModelInfo/VehicleModelInfo.h"
#include "../Text/text.h"
#include "GenericGameStorage.h"
#include "SaveTranslation.h"
#include "gtasamf/embed.h" // the Mods window's missing list (gtasamf 0.7)

std::map<std::pair<uint8, int32>, CSaveModContent::ModelName>
    CSaveModContent::ms_hidden;
std::map<std::pair<uint8, int32>, CSaveModContent::Colours>
    CSaveModContent::ms_replacedColours;
std::map<std::pair<uint8, int32>, CSaveModContent::HiddenData>
    CSaveModContent::ms_hiddenData;
int32 CSaveModContent::ms_nNumMissing;

bool CSaveModContent::IsModModel(int32 model) {
  if (model >= MODEL_ID_EXTRA_START)
    return true;
  if (!CModelInfo::IsModelIndexValid(model))
    return false;
  CBaseModelInfo *pModelInfo = CModelInfo::GetModelInfo(model);
  if (pModelInfo == nullptr)
    return false;
  if (pModelInfo->GetModelType() == MI_TYPE_VEHICLE)
    return !CVehicleModelInfo::IsStockVehicleModel(model);
  return !CSaveTranslation::Active() && !CSaveTranslation::IsPcModel(model);
}

int32 CSaveModContent::SaveModel(uint8 block, int32 slot, int32 model) {
  auto hidden = ms_hidden.find(std::make_pair(block, slot));
  if (hidden != ms_hidden.end()) {
    CSaveTranslation::Keep(block, SaveExtension::MODEL_NAME, slot,
                           hidden->second.text, strlen(hidden->second.text),
                           SaveExtension::PRIORITY_NAMES);
    return model;
  }
  if (!IsModModel(model))
    return model;
  const char *pName = CModelInfo::GetModelName(model);
  if (pName[0] != '\0')
    CSaveTranslation::Keep(block, SaveExtension::MODEL_NAME, slot, pName,
                           strlen(pName), SaveExtension::PRIORITY_NAMES);
  return CVehicleModelInfo::GetStockLookAlike(model);
}

int32 CSaveModContent::LoadModel(uint8 block, int32 slot, int32 pcModel,
                                 const char *pKind) {
  const SaveExtensionEntry *pKept =
      CSaveTranslation::Kept(block, SaveExtension::MODEL_NAME, slot);
  if (pKept == nullptr || pKept->data.empty())
    return pcModel;
  ModelName name;
  size_t length = pKept->data.size() < sizeof(name.text) - 1
                      ? pKept->data.size()
                      : sizeof(name.text) - 1;
  memcpy(name.text, pKept->data.data(), length);
  name.text[length] = '\0';
  int32 model = CModelInfo::GetModelIdFromName(name.text);
  if (model >= 0) {
    PortLogInfo("saves: block %d's slot %d is the model %s (%d), PC's form's "
                "%d (#6065)\n",
                (int)block, (int)slot, name.text, (int)model, (int)pcModel);
    return model;
  }
  ms_hidden[std::make_pair(block, slot)] = name;
  ReportMissing(pKind ? pKind : GetModelKind(block, slot), name.text, block,
                slot);
  PortLogInfo("saves: block %d's slot %d is the model %s, which isn't "
              "loaded: it's hidden and kept (#6065)\n",
              (int)block, (int)slot, name.text);
  return pcModel;
}

void CSaveModContent::SaveColours(uint8 block, int32 slot, uint8 *pColours,
                                  int32 count, int32 none) {
  auto replaced = ms_replacedColours.find(std::make_pair(block, slot));
  if (replaced != ms_replacedColours.end()) {
    CSaveTranslation::Keep(block, SaveExtension::COLOURS, slot,
                           replaced->second.colours, replaced->second.count,
                           SaveExtension::PRIORITY_CORRECTS);
    return;
  }
  bool bPast = false;
  for (int32 i = 0; i < count; i++)
    if (pColours[i] != none && pColours[i] >= PC_NUM_VEHICLE_COLOURS)
      bPast = true;
  if (!bPast)
    return;
  CSaveTranslation::Keep(block, SaveExtension::COLOURS, slot, pColours, count,
                         SaveExtension::PRIORITY_CORRECTS);
  for (int32 i = 0; i < count; i++)
    if (pColours[i] != none)
      pColours[i] = (uint8)CVehicleModelInfo::GetStockColour(pColours[i]);
}

void CSaveModContent::LoadColours(uint8 block, int32 slot, uint8 *pColours,
                                  int32 count, int32 none) {
  const SaveExtensionEntry *pKept =
      CSaveTranslation::Kept(block, SaveExtension::COLOURS, slot);
  if (pKept == nullptr || (int32)pKept->data.size() != count || count > 8)
    return;
  int32 missing = -1;
  for (int32 i = 0; i < count; i++)
    if (pKept->data[i] != none &&
        pKept->data[i] >= CVehicleModelInfo::GetNumVehicleColours())
      missing = pKept->data[i];
  if (missing < 0) {
    for (int32 i = 0; i < count; i++)
      pColours[i] = pKept->data[i];
    return;
  }
  Colours replaced;
  memcpy(replaced.colours, pKept->data.data(), count);
  replaced.count = count;
  ms_replacedColours[std::make_pair(block, slot)] = replaced;
  ModelName name;
  snprintf(name.text, sizeof(name.text), "%d (replaced)", (int)missing);
  ReportMissing("colour", name.text, block, slot);
  PortLogInfo("saves: block %d's slot %d has the colour %d, which carcols.dat "
              "hasn't: PC's form's nearest stock colours stand in, and the "
              "real ones are kept (#6065)\n",
              (int)block, (int)slot, (int)missing);
}

void CSaveModContent::HideData(uint8 block, int32 slot, uint8 kind,
                               const void *pData, size_t size) {
  HiddenData &hidden = ms_hiddenData[std::make_pair(block, slot)];
  hidden.kind = kind;
  hidden.data.assign(static_cast<const uint8 *>(pData),
                     static_cast<const uint8 *>(pData) + size);
}

void CSaveModContent::HideName(uint8 block, int32 slot, const char *pName) {
  ModelName name;
  snprintf(name.text, sizeof(name.text), "%s", pName);
  ms_hidden[std::make_pair(block, slot)] = name;
}

std::vector<int32> CSaveModContent::GetHiddenSlots(uint8 block, uint8 kind) {
  std::vector<int32> slots;
  for (const auto &hidden : ms_hiddenData)
    if (hidden.first.first == block && hidden.second.kind == kind)
      slots.push_back(hidden.first.second);
  return slots;
}

const std::vector<uint8> *CSaveModContent::GetHiddenData(uint8 block,
                                                         int32 slot) {
  auto found = ms_hiddenData.find(std::make_pair(block, slot));
  return found != ms_hiddenData.end() ? &found->second.data : nullptr;
}

bool CSaveModContent::IsHidden(uint8 block, int32 slot) {
  return !ms_hidden.empty() && ms_hidden.count(std::make_pair(block, slot));
}

void CSaveModContent::Reuse(uint8 block, int32 slot) {
  if (!ms_hidden.empty())
    ms_hidden.erase(std::make_pair(block, slot));
  if (!ms_replacedColours.empty())
    ms_replacedColours.erase(std::make_pair(block, slot));
  if (!ms_hiddenData.empty())
    ms_hiddenData.erase(std::make_pair(block, slot));
}

void CSaveModContent::Clear() {
  ms_hidden.clear();
  ms_replacedColours.clear();
  ms_hiddenData.clear();
  ms_nNumMissing = 0;
}

const char *CSaveModContent::GetWhere(uint8 block, int32 slot) {
  switch (block) {
  case CGenericGameStorage::BLOCK_GARAGES:
    return "garage";
  case CGenericGameStorage::BLOCK_CARGENERATORS:
    return "car generator";
  case CGenericGameStorage::BLOCK_PICKUPS:
    return "pickup";
  case CGenericGameStorage::BLOCK_POOLS:
    return "mission object";
  case CGenericGameStorage::BLOCK_SCRIPTS:
    if (slot >= SAVE_MOD_SLOT_BLOCKED)
      return "vehicle the scripts block";
    if (slot >= SAVE_MOD_SLOT_ANIM_GROUP)
      return "animation group";
    if (slot >= SAVE_MOD_SLOT_SWAP)
      return "building swap";
    return "script brain";
  default:
    return "save";
  }
}

const char *CSaveModContent::GetModelKind(uint8 block, int32 slot) {
  switch (block) {
  case CGenericGameStorage::BLOCK_GARAGES:
  case CGenericGameStorage::BLOCK_CARGENERATORS:
    return "vehicle";
  case CGenericGameStorage::BLOCK_PICKUPS:
    return "pickup";
  case CGenericGameStorage::BLOCK_POOLS:
    return "object";
  case CGenericGameStorage::BLOCK_SCRIPTS:
    if (slot >= SAVE_MOD_SLOT_BLOCKED)
      return "vehicle";
    if (slot >= SAVE_MOD_SLOT_ANIM_GROUP)
      return "ped";
    return "object";
  default:
    return "object";
  }
}

void CSaveModContent::BeginLoad() {
  ms_nNumMissing = 0;
  gtasamf_embed_missing_begin(); // the Mods window's list (gtasamf 0.7)
}

// gtasamf logs each (SAVE_MISSING, with the pack that last had the name)
void CSaveModContent::ReportMissing(const char *pKind, const char *pName,
                                    uint8 block, int32 slot) {
  ms_nNumMissing++;
  gtasamf_embed_missing_report(pKind, pName, GetWhere(block, slot));
}

void CSaveModContent::ShowNotice() {
  if (ms_nNumMissing == 0)
    return;
  // a short pointer to the Mods window, which has the list
  CHud::SetHelpMessage(TheText.Get("FES_MMS"), false, false, false);
  PortLogInfo("saves: the load hid or replaced %d items of a mod's (#6065)\n",
              (int)ms_nNumMissing);
  ms_nNumMissing = 0;
}
