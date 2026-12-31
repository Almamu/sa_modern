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

std::map<std::pair<uint8, int32>, std::string> CSaveModContent::ms_hidden;
std::vector<std::string> CSaveModContent::ms_skipped;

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
    SaveTranslation::Keep(block, SaveExtension::MODEL_NAME, slot,
                          hidden->second.data(), hidden->second.size(),
                          SaveExtension::PRIORITY_NAMES);
    return model;
  }
  if (!IsModModel(model))
    return model;
  const char *pName = CModelInfo::GetModelName(model);
  if (pName[0] != '\0')
    SaveTranslation::Keep(block, SaveExtension::MODEL_NAME, slot, pName,
                          strlen(pName), SaveExtension::PRIORITY_NAMES);
  return CVehicleModelInfo::GetStockLookAlike(model);
}

int32 CSaveModContent::LoadModel(uint8 block, int32 slot, int32 pcModel) {
  const SaveExtensionEntry *pKept =
      SaveTranslation::Kept(block, SaveExtension::MODEL_NAME, slot);
  if (pKept == nullptr || pKept->data.empty())
    return pcModel;
  std::string name(pKept->data.begin(), pKept->data.end());
  int32 model = CModelInfo::GetModelIdFromName(name.c_str());
  if (model >= 0)
    return model;
  ms_hidden[std::make_pair(block, slot)] = name;
  NoteSkipped(name);
  PortLogInfo("saves: block %d's slot %d is the model %s, which isn't "
              "loaded: it's hidden and kept (#6065)\n",
              (int)block, (int)slot, name.c_str());
  return pcModel;
}

bool CSaveModContent::IsHidden(uint8 block, int32 slot) {
  return !ms_hidden.empty() && ms_hidden.count(std::make_pair(block, slot));
}

void CSaveModContent::Reuse(uint8 block, int32 slot) {
  if (!ms_hidden.empty())
    ms_hidden.erase(std::make_pair(block, slot));
}

void CSaveModContent::Clear() {
  ms_hidden.clear();
  ms_skipped.clear();
}

void CSaveModContent::NoteSkipped(const std::string &name) {
  for (const std::string &skipped : ms_skipped)
    if (skipped == name)
      return;
  ms_skipped.push_back(name);
}

void CSaveModContent::ShowNotice() {
  if (ms_skipped.empty())
    return;
  char names[SAVE_MOD_NOTICE_LENGTH] = "";
  for (const std::string &name : ms_skipped) {
    size_t used = strlen(names);
    if (used + name.size() + 6 >= sizeof(names)) {
      snprintf(names + used, sizeof(names) - used, "%s...", used ? ", " : "");
      break;
    }
    snprintf(names + used, sizeof(names) - used, "%s%s", used ? ", " : "",
             name.c_str());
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
