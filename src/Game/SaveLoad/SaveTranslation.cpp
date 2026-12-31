#include "SaveTranslation.h"

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../Buildings/Building.h"
#include "../Buildings/IplStore.h"
#include "../Control/script.h"
#include "../Core/Dummy.h"
#include "../Core/FileLoader.h"
#include "../Core/FileMgr.h"
#include "../Core/PS2Assets.h"
#include "../Core/Pools.h"
#include "../Renderer/Streaming.h"

#include <stdio.h>
#include <string.h>
#include <string>
#include <unordered_map>

// #5949: the save translation layer, the game's side (SaveTranslation.h).

bool CSaveTranslation::ms_bTablesLoaded = false;
bool CSaveTranslation::ms_bTestTables = false; // UseTestTables
bool CSaveTranslation::ms_bPcMapLoaded = false;
bool CSaveTranslation::ms_bPcMapTried = false;
SaveTranslationTables CSaveTranslation::ms_Tables;
SaveExtension CSaveTranslation::ms_Record; // what this save keeps (BeginSave)
SaveExtension
    CSaveTranslation::ms_Loaded; // what the save being loaded kept (BeginLoad)
uint32 CSaveTranslation::ms_nStamp = 0;
int32 CSaveTranslation::ms_nSkippedCount = 0;

// the running game's model names, from its own IDEs (the model infos keep only
// their names' keys): default.dat's and gta.dat's, as LoadLevel loads them
void CSaveTranslation::ReadRunModels(const char *pDatFile) {
  s_native dat = CFileMgr::OpenFile(pDatFile, "r");
  if (dat <= 0)
    return;
  std::vector<std::string> ides;
  char *pLine;
  while ((pLine = CFileLoader::LoadLine(dat)) != nullptr)
    if (!strncmp(pLine, "IDE ", 4))
      ides.push_back(pLine + 4);
  CFileMgr::CloseFile(dat);

  for (const std::string &ide : ides) {
    char name[64];
    s_native file = CFileMgr::OpenFile(
        CPS2Assets::Name(ide.c_str(), name, sizeof(name)), "rb");
    if (file <= 0)
      continue;
    bool models = false, inSection = false;
    while ((pLine = CFileLoader::LoadLine(file)) != nullptr) {
      if (LINE_IS_EMPTY_OR_COMMENT(pLine))
        continue;
      if (!inSection) {
        inSection = true;
        models = !strncmp(pLine, "objs", 4) || !strncmp(pLine, "tobj", 4) ||
                 !strncmp(pLine, "anim", 4) || !strncmp(pLine, "weap", 4) ||
                 !strncmp(pLine, "hier", 4) || !strncmp(pLine, "cars", 4) ||
                 !strncmp(pLine, "peds", 4);
        continue;
      }
      if (!strncmp(pLine, "end", 3)) {
        inSection = false;
        continue;
      }
      int id;
      char model[32];
      if (models && sscanf(pLine, "%d %31s", &id, model) == 2 &&
          ms_Tables.runModels.Name(id).empty())
        ms_Tables.runModels.Set(id, model);
    }
    CFileMgr::CloseFile(file);
  }
}

// PC's side of the tables, data\pc-map.txt, read once
void CSaveTranslation::LoadPcMap() {
  if (ms_bPcMapTried)
    return;
  ms_bPcMapTried = true;
  size_t size;
  const char *pText = CPS2Assets::PcMap(&size);
  ms_bPcMapLoaded = ms_Tables.LoadPcMap(pText, size, nullptr);
}

bool CSaveTranslation::IsPcModel(int32 index) {
  LoadPcMap();
  return !ms_bPcMapLoaded || !ms_Tables.pcModels.Name(index).empty();
}

void CSaveTranslation::LoadTables() {
  if (ms_bTablesLoaded)
    return;
  ms_bTablesLoaded = true;
  LoadPcMap();
  if (!ms_bPcMapLoaded)
    PortLogError(
        "saves: no data\\pc-map.txt in the game's folder: what a save "
        "holds of the PS2's map is kept only for a game with the PS2's "
        "files (#5949)\n");
  ReadRunModels("DATA\\DEFAULT.DAT");
  ReadRunModels("DATA\\GTA.DAT");
}

// the running game's IPL slots and its text IPLs' buildings and dummies, as
// they are now; a swapped building by the model it had (the swap's old one)
void CSaveTranslation::ReadRunWorld() {
  if (ms_bTestTables)
    return;
  ms_Tables.runIpls.Clear();
  ms_Tables.runBuildings.Clear();
  ms_Tables.runDummies.Clear();
  for (int32 i = 0; i < CIplStore::ms_pPool->GetSize(); i++) {
    IplDef *pIplDef = CIplStore::ms_pPool->GetSlot(i);
    if (pIplDef)
      ms_Tables.runIpls.Set(i, pIplDef->name);
  }
  std::unordered_map<const CEntity *, int32> swapped;
  for (int32 i = 0; i < NUM_BUILDING_SWAPS; i++)
    if (CTheScripts::BuildingSwapArray[i].pBuilding)
      swapped[CTheScripts::BuildingSwapArray[i].pBuilding] =
          CTheScripts::BuildingSwapArray[i].OldModelIndex;
  CBuildingPool &buildings = CPools::GetBuildingPool();
  for (int32 i = 0; i < buildings.GetSize(); i++) {
    CBuilding *pBuilding = buildings.GetSlot(i);
    if (pBuilding == nullptr || pBuilding->GetIplIndex() != 0)
      continue;
    auto found = swapped.find(pBuilding);
    int32 model = found != swapped.end() ? found->second
                                         : (int32)pBuilding->GetModelIndex();
    const CVector &position = pBuilding->GetPosition();
    ms_Tables.runBuildings.Set(
        i, SaveIdentity::Make(ms_Tables.runModels.Name(model), position.x,
                              position.y, position.z));
  }
  CDummyPool &dummies = CPools::GetDummyPool();
  for (int32 i = 0; i < dummies.GetSize(); i++) {
    CDummy *pDummy = dummies.GetSlot(i);
    if (pDummy == nullptr || pDummy->GetIplIndex() != 0)
      continue;
    const CVector &position = pDummy->GetPosition();
    ms_Tables.runDummies.Set(
        i, SaveIdentity::Make(ms_Tables.runModels.Name(pDummy->GetModelIndex()),
                              position.x, position.y, position.z));
  }
}

bool CSaveTranslation::Active() {
  return ms_bTestTables || CPS2Assets::IsInUse();
}

bool CSaveTranslation::UseTestTables(const char *pPcText, size_t pcSize,
                                     const char *pRunText, size_t runSize) {
  SaveTranslationTables run;
  if (!ms_Tables.LoadPcMap(pPcText, pcSize, nullptr) ||
      !run.LoadPcMap(pRunText, runSize, nullptr))
    return false;
  ms_Tables.runModels = run.pcModels;
  ms_Tables.runIpls = run.pcIpls;
  ms_bTablesLoaded = ms_bPcMapLoaded = ms_bPcMapTried = ms_bTestTables = true;
  return true;
}

void CSaveTranslation::BeginSave() {
  ms_Record.Clear();
  ms_nStamp = 0;
  ms_nSkippedCount = 0;
  if (!Active())
    return;
  LoadTables();
  ReadRunWorld();
}

void CSaveTranslation::Stamp(const void *pSimpleVariables, size_t size) {
  ms_nStamp = SaveExtension::Crc32(pSimpleVariables, size);
}

std::vector<uint8_t> CSaveTranslation::EndSave(size_t room) {
  if (Active() && ms_nSkippedCount)
    PortLogInfo("saves: %d of the PS2 map's entries have no equal in PC's: "
                "PC's form leaves them out, the record at the save's end keeps "
                "them (#5949)\n",
                ms_nSkippedCount);
  // #6065: with nothing kept (PC's files, nothing past PC's sizes) there's no
  // record, so the save is PC's to the byte. Whole entries by priority when
  // they don't all fit
  uint32_t dropped[256];
  std::vector<uint8_t> out = ms_Record.Encode(ms_nStamp, room, dropped);
  int32 total = 0;
  for (int32 kind = 0; kind < 256; kind++)
    total += (int32)dropped[kind];
  if (total) {
    char kinds[512] = "";
    for (int32 kind = 0; kind < 256; kind++)
      if (dropped[kind])
        snprintf(kinds + strlen(kinds), sizeof(kinds) - strlen(kinds),
                 "%s%u of kind %d", kinds[0] ? ", " : "", dropped[kind],
                 (int)kind);
    PortLogWarn("saves: the record at the save's end has room for %d bytes; "
                "left out: %s (#6065)\n",
                (int)room, kinds);
  }
  return out;
}

void CSaveTranslation::BeginLoad(const char *pFilename,
                                 size_t simpleVariablesSize) {
  ms_Loaded.Clear();
  ms_nSkippedCount = 0;
  // #6065: the record is read in any build now (the limits' kinds); the PS2
  // asset set's tables only with it
  if (Active()) {
    LoadTables();
    ReadRunWorld();
  }
  // the whole file: its SIMPLE_VARIABLES structure (after the first tag) for
  // the stamp, its end for the record
  s_native file = CFileMgr::OpenFile(pFilename, "rb");
  if (file <= 0)
    return;
  std::vector<uint8_t> data((size_t)CFileMgr::GetTotalSize(file));
  bool read = !data.empty() &&
              CFileMgr::Read(file, (char *)data.data(), (int32)data.size()) ==
                  (int32)data.size();
  CFileMgr::CloseFile(file);
  const size_t tag = 5; // "BLOCK"
  if (!read || data.size() < tag + simpleVariablesSize)
    return;
  uint32_t fileStamp =
      SaveExtension::Crc32(data.data() + tag, simpleVariablesSize);
  if (ms_Loaded.Decode(data.data(), data.size(), fileStamp))
    PortLogInfo("saves: the save's record has %d entries (#5949, #6065)\n",
                (int)ms_Loaded.Entries().size());
}

void CSaveTranslation::EndLoad() {
  if (Active() && ms_nSkippedCount)
    PortLogInfo("saves: %d of the save's entries have no equal in the PS2's "
                "map and were skipped (#5949)\n",
                ms_nSkippedCount);
  ms_Loaded.Clear();
}

int32 CSaveTranslation::ModelToPc(int32 index) {
  return Active() ? ms_Tables.ModelToPc(index) : index;
}
int32 CSaveTranslation::ModelFromPc(int32 index) {
  return Active() ? ms_Tables.ModelFromPc(index) : index;
}
int32 CSaveTranslation::IplToPc(int32 index) {
  return Active() ? ms_Tables.IplToPc(index) : index;
}
int32 CSaveTranslation::IplFromPc(int32 index) {
  return Active() ? ms_Tables.IplFromPc(index) : index;
}
int32 CSaveTranslation::BuildingToPc(int32 index) {
  return Active() ? ms_Tables.BuildingToPc(index) : index;
}
int32 CSaveTranslation::BuildingFromPc(int32 index) {
  return Active() ? ms_Tables.BuildingFromPc(index) : index;
}
int32 CSaveTranslation::DummyToPc(int32 index) {
  return Active() ? ms_Tables.DummyToPc(index) : index;
}
int32 CSaveTranslation::DummyFromPc(int32 index) {
  return Active() ? ms_Tables.DummyFromPc(index) : index;
}

int32 CSaveTranslation::Resource(int32 index, bool toPc) {
  if (!Active())
    return index;
  if (index >= 0 && index < RESOURCE_ID_TXD) {
    int32 model =
        toPc ? ms_Tables.ModelToPc(index) : ms_Tables.ModelFromPc(index);
    return model < 0 ? -1 : model;
  }
  if (index >= RESOURCE_ID_IPL && index < RESOURCE_ID_DAT) {
    int32 slot = toPc ? ms_Tables.IplToPc(index - RESOURCE_ID_IPL)
                      : ms_Tables.IplFromPc(index - RESOURCE_ID_IPL);
    return slot < 0 || slot >= RESOURCE_ID_DAT - RESOURCE_ID_IPL
               ? -1
               : RESOURCE_ID_IPL + slot;
  }
  if ((index >= RESOURCE_ID_TXD && index < RESOURCE_ID_IPL) ||
      (index >= RESOURCE_ID_IFP && index < RESOURCE_ID_RRR))
    return -1;
  return index;
}

int32 CSaveTranslation::ResourceToPc(int32 index) {
  return Resource(index, true);
}
int32 CSaveTranslation::ResourceFromPc(int32 index) {
  return Resource(index, false);
}

void CSaveTranslation::Keep(uint8 block, uint8 kind, int32 slot,
                            const void *pData, size_t size, uint8 priority) {
  ms_Record.Add(block, kind, slot, pData, size, priority);
}

const SaveExtensionEntry *CSaveTranslation::Kept(uint8 block, uint8 kind,
                                                 int32 slot) {
  return ms_Loaded.Find(block, kind, slot);
}

const std::vector<SaveExtensionEntry> &CSaveTranslation::AllKept() {
  return ms_Loaded.Entries();
}

void CSaveTranslation::Skipped(const char *pWhat, int32 value) {
  if (ms_nSkippedCount++ < 20)
    PortLogInfo("saves: %s %d has no equal in the other set's map, left out "
                "(#5949)\n",
                pWhat, (int)value);
}
