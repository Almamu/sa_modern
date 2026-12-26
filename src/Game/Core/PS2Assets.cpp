#include "PS2Assets.h"

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../ModelInfo/BaseModelInfo.h"
#include "../ModelInfo/ModelInfo.h"
#include "FileLoader.h"
#include "FileMgr.h"
#include "PS2Disc.h"
#include "UserSettings.h"

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

// #5949: the PS2 asset set (PS2Assets.h).

namespace {

bool decided = false;
bool inUse = false;
// the IDEs of PC's the set read from the disc instead (PC's names)
std::vector<std::string> pcObjectTypes;

// the images taken from the disc
const char *const kImages[] = {
    "MODELS\\GTA3.IMG",
    "MODELS\\GTA_INT.IMG",
    "MODELS\\CUTSCENE.IMG",
    "MODELS\\PLAYER.IMG",
};
// the other files taken from the disc, outside DATA\MAPS
const char *const kFiles[] = {
    "DATA\\PLANTS.DAT",
};
// the map's folder, whose files are the disc's but for kKeptMapFiles
const char kMapFolder[] = "DATA\\MAPS\\";
// the map's files kept as PC's (their names, any folder): the occlusion, the
// tunnels and the audio zones; and seabed.ipl, whose instances are the PS2's
// byte for byte but without the PS2's eight time cycle boxes (its shorter draw
// distances over the sea bed, which the user chose not to take)
const char *const kKeptMapFiles[] = {
    "OCCLUSF.IPL", "OCCLUVEG.IPL", "OCCLULA.IPL", "OCCLUINT.IPL",
    "OCCLU.IPL",   "TUNNELS.IPL",  "AUDIOZON.IPL", "SEABED.IPL",
};

// a name compared as the game's file names are: any case, either separator
bool SameName(const char *pA, const char *pB, size_t length) {
  for (size_t i = 0; i < length; i++) {
    char a = pA[i], b = pB[i];
    if (a == '/')
      a = '\\';
    if (b == '/')
      b = '\\';
    if (a >= 'a' && a <= 'z')
      a -= 'a' - 'A';
    if (b >= 'a' && b <= 'z')
      b -= 'a' - 'A';
    if (a != b)
      return false;
    if (a == '\0')
      return true;
  }
  return true;
}

bool IsName(const char *pName, const char *pWanted) {
  return SameName(pName, pWanted, strlen(pWanted) + 1);
}

bool TakenFromDisc(const char *pName) {
  for (const char *pImage : kImages)
    if (IsName(pName, pImage))
      return true;
  for (const char *pFile : kFiles)
    if (IsName(pName, pFile))
      return true;
  if (!SameName(pName, kMapFolder, sizeof(kMapFolder) - 1))
    return false;
  const char *pBase = pName + strlen(pName);
  while (pBase > pName && pBase[-1] != '\\' && pBase[-1] != '/')
    pBase--;
  for (const char *pKept : kKeptMapFiles)
    if (IsName(pBase, pKept))
      return false;
  return true;
}

void Decide() {
  if (decided)
    return;
  decided = true;
  char value[16] = {0};
  bool wanted = UserSettingsGetNamed("PS2Assets", value, sizeof(value)) &&
                value[0] == '1';
  if (!wanted)
    return;
  if (!PS2DiscIsReady()) {
    PortLogWarn("PS2 assets: wanted (sa.ini's PS2Assets), but there's no "
                "disc to read them from: %s; PC's are used (#5949)\n",
                PS2DiscStatus());
    return;
  }
  inUse = true;
  PortLogInfo("PS2 assets: the disc's map and images (%s), PC's script and "
              "texts (#5949)\n",
              PS2DiscRoot());
}

// one objs, tobj or anim line of an IDE (LoadLine's: commas as spaces), as
// CFileLoader's LoadObject, LoadTimeObject and LoadAnimatedClumpObject read
// it: the model's name and draw distance
bool ReadDrawDistance(const char *pLine, bool animated, char *pName,
                      float *pDistance) {
  int id, count, flags;
  char txd[24], anim[24];
  float distance;
  if (animated)
    return sscanf(pLine, "%d %20s %20s %20s %f %d", &id, pName, txd, anim,
                  pDistance, &flags) == 6;
  // the short form (id, name, txd, distance, flags), else the old one with the
  // number of distances first
  if (sscanf(pLine, "%d %20s %20s %f %d", &id, pName, txd, &distance,
             &flags) == 5 &&
      distance >= 4.0f) {
    *pDistance = distance;
    return true;
  }
  if (sscanf(pLine, "%d %20s %20s %d %f", &id, pName, txd, &count,
             &distance) != 5)
    return false;
  *pDistance = distance;
  return true;
}

} // namespace

bool PS2AssetsInUse() {
  Decide();
  return inUse;
}

const char *PS2AssetsName(const char *pName, char *pBuffer, size_t size) {
  if (pName == nullptr || !PS2AssetsInUse() || !TakenFromDisc(pName))
    return pName;
  size_t length = strlen(pName);
  if (PS2DISC_PREFIX_LENGTH + length + 1 > size)
    return pName;
  memcpy(pBuffer, PS2DISC_PREFIX, PS2DISC_PREFIX_LENGTH);
  memcpy(pBuffer + PS2DISC_PREFIX_LENGTH, pName, length + 1);
  return pBuffer;
}

void PS2AssetsAddPcObjectTypes(const char *pPcName) {
  pcObjectTypes.push_back(pPcName);
}

void PS2AssetsApplyPcDrawDistances() {
  if (!PS2AssetsInUse())
    return;
  int raised = 0;
  for (const std::string &file : pcObjectTypes) {
    s_native fd = CFileMgr::OpenFile(file.c_str(), "rb");
    if (fd <= 0)
      continue;
    enum { OTHER, OBJECTS, ANIMATED } section = OTHER;
    bool inSection = false;
    char *pLine;
    while ((pLine = CFileLoader::LoadLine(fd)) != nullptr) {
      if (LINE_IS_EMPTY_OR_COMMENT(pLine))
        continue;
      if (!inSection) {
        inSection = true;
        section = !strncmp(pLine, "objs", 4) || !strncmp(pLine, "tobj", 4)
                      ? OBJECTS
                  : !strncmp(pLine, "anim", 4) ? ANIMATED
                                               : OTHER;
        continue;
      }
      if (!strncmp(pLine, "end", 3)) {
        inSection = false;
        continue;
      }
      char name[24];
      float distance;
      if (section == OTHER ||
          !ReadDrawDistance(pLine, section == ANIMATED, name, &distance))
        continue;
      int32 index;
      CBaseModelInfo *pModelInfo = CModelInfo::GetModelInfo(name, &index);
      if (pModelInfo != nullptr &&
          pModelInfo->GetLodDistanceUnscaled() < distance) {
        pModelInfo->SetLodDistance(distance);
        raised++;
      }
    }
    CFileMgr::CloseFile(fd);
  }
  PortLogInfo("PS2 assets: %d of the PS2's models take PC's longer draw "
              "distance (#5949)\n",
              raised);
  pcObjectTypes.clear();
}
