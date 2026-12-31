// Not PC's (#6065): what a save keeps of a mod's models, by name
// (SaveModContent.h).
#include "SaveModContent.h"

#include <stdio.h>
#include <string.h>

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../FrontEnd/hud.h"
#include "../ModelInfo/ModelInfo.h"
#include "../ModelInfo/VehicleModelInfo.h"
#include "../Renderer/font.h"
#include "../Text/text.h"
#include "SaveTranslation.h"

// the help box's text: the notice's start, then the names, at most this many
// characters in all. Real name unknown
#define SAVE_MOD_NOTICE_LENGTH 400

std::map<std::pair<uint8, int32>, CSaveModContent::ModelName>
    CSaveModContent::ms_hidden;
std::map<std::pair<uint8, int32>, CSaveModContent::Colours>
    CSaveModContent::ms_hiddenColours;
std::vector<CSaveModContent::ModelName> CSaveModContent::ms_skipped;

bool CSaveModContent::IsModModel(int32 model) {
  if (model >= MODEL_ID_EXTRA_START)
    return true;
  if (!CModelInfo::IsModelIndexValid(model))
    return false;
  CBaseModelInfo *pModelInfo = CModelInfo::GetModelInfo(model);
  return pModelInfo && pModelInfo->GetModelType() == MI_TYPE_VEHICLE &&
         !CVehicleModelInfo::IsStockVehicleModel(model);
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

int32 CSaveModContent::LoadModel(uint8 block, int32 slot, int32 pcModel) {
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
  NoteSkipped(name);
  PortLogInfo("saves: block %d's slot %d is the model %s, which isn't "
              "loaded: it's hidden and kept (#6065)\n",
              (int)block, (int)slot, name.text);
  return pcModel;
}

void CSaveModContent::SaveColours(uint8 block, int32 slot, uint8 *pColours,
                                  int32 count, int32 none) {
  auto hidden = ms_hiddenColours.find(std::make_pair(block, slot));
  if (hidden != ms_hiddenColours.end()) {
    CSaveTranslation::Keep(block, SaveExtension::COLOURS, slot,
                           hidden->second.colours, hidden->second.count,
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
  Colours hidden;
  memcpy(hidden.colours, pKept->data.data(), count);
  hidden.count = count;
  ms_hiddenColours[std::make_pair(block, slot)] = hidden;
  ModelName name;
  snprintf(name.text, sizeof(name.text), "colour %d", (int)missing);
  NoteSkipped(name);
  PortLogInfo("saves: block %d's slot %d has the colour %d, which carcols.dat "
              "hasn't: it's hidden and kept (#6065)\n",
              (int)block, (int)slot, (int)missing);
}

bool CSaveModContent::IsHidden(uint8 block, int32 slot) {
  return (!ms_hidden.empty() && ms_hidden.count(std::make_pair(block, slot))) ||
         (!ms_hiddenColours.empty() &&
          ms_hiddenColours.count(std::make_pair(block, slot)));
}

void CSaveModContent::Reuse(uint8 block, int32 slot) {
  if (!ms_hidden.empty())
    ms_hidden.erase(std::make_pair(block, slot));
  if (!ms_hiddenColours.empty())
    ms_hiddenColours.erase(std::make_pair(block, slot));
}

void CSaveModContent::Clear() {
  ms_hidden.clear();
  ms_hiddenColours.clear();
  ms_skipped.clear();
}

void CSaveModContent::NoteSkipped(const ModelName &name) {
  for (const ModelName &skipped : ms_skipped)
    if (!strcmp(skipped.text, name.text))
      return;
  ms_skipped.push_back(name);
}

void CSaveModContent::ShowNotice() {
  if (ms_skipped.empty())
    return;
  char names[SAVE_MOD_NOTICE_LENGTH] = "";
  for (const ModelName &name : ms_skipped) {
    size_t used = strlen(names);
    if (used + strlen(name.text) + 6 >= sizeof(names)) {
      snprintf(names + used, sizeof(names) - used, "%s...", used ? ", " : "");
      break;
    }
    snprintf(names + used, sizeof(names) - used, "%s%s", used ? ", " : "",
             name.text);
  }
  char gxtNames[SAVE_MOD_NOTICE_LENGTH];
  AsciiToGxtChar(names, gxtNames);
  char text[SAVE_MOD_NOTICE_LENGTH + 200];
  snprintf(text, sizeof(text), "%s %s", TheText.Get("FES_MMS"), gxtNames);
  CHud::SetHelpMessage(text, false, false, false);
  PortLogInfo("saves: the load hid %d models a mod had (#6065): %s\n",
              (int)ms_skipped.size(), names);
  ms_skipped.clear();
}
