#include "PS2Assets.h"

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../ModelInfo/BaseModelInfo.h"
#include "../ModelInfo/ModelInfo.h"
#include "../SaveLoad/SaveTranslationCore.h"
#include "../skeleton/platform.h" // psFatalErrorMessage, psFileFindFirst
#include "FileMgr.h"
#include "PS2Disc.h"
#include "PS2DiscFiles.h"
#include "gtasamf/embed.h" // the resource packs' entries and data files

#include <stdio.h>
#include <string.h>
#include <string>
#include <unordered_map>
#include <vector>

// #5949: the PS2 asset set (PS2Assets.h).

namespace {

// the map's folder, whose files are the PS2's but for kKeptMapFiles
const char kMapFolder[] = "DATA\\MAPS\\";
// the map's files kept as PC's (their names, any folder): the occlusion, the
// tunnels and the audio zones. seabed.ipl is read as it is (the PS2's and PC's
// instances are the same) with the PS2's eight time cycle boxes left out
const char *const kKeptMapFiles[] = {
    "OCCLUSF.IPL", "OCCLUVEG.IPL", "OCCLULA.IPL",  "OCCLUINT.IPL",
    "OCCLU.IPL",   "TUNNELS.IPL",  "AUDIOZON.IPL", "SEABED.IPL",
};

} // namespace

bool CPS2Assets::ms_bDecided = false;
bool CPS2Assets::ms_bInUse = false;
bool CPS2Assets::ms_bPcMapRead = false;
bool CPS2Assets::ms_bFromPack = false;

struct CPS2Assets::Files {
  static std::string ms_PcMap;
  // the packs CheckEntry took for the PS2's map (their folders, FolderKey),
  // and the ids gtasamf uses them by this start (DecidePack)
  static std::vector<std::string> ms_PackFolders;
  static std::vector<std::string> ms_PackIds;

  static std::string Upper(const char *pText);
  static std::vector<std::string> Candidates(const char *pPath);
  static bool FindDiscFile(const PS2DiscFile &file, std::string *pTaken);
  static bool IsDiscFile(const PS2DiscFile &file,
                         const std::vector<std::string> &paths);
  static std::string FolderKey(const char *pFolder);
  static std::string List(const std::vector<std::string> &names, size_t limit);
  static void Stop(const std::string &why);
  static bool RequiresPcMap(const std::string &folder);
};

std::string CPS2Assets::Files::ms_PcMap;
std::vector<std::string> CPS2Assets::Files::ms_PackFolders;
std::vector<std::string> CPS2Assets::Files::ms_PackIds;

// a name in upper case with backslashes, without the spaces gta.dat's lines
// end with (LoadLine's)
std::string CPS2Assets::Files::Upper(const char *pText) {
  std::string text = pText;
  while (!text.empty() && text[text.size() - 1] == ' ')
    text.erase(text.size() - 1);
  for (char &c : text) {
    if (c >= 'a' && c <= 'z')
      c = (char)(c - 'a' + 'A');
    if (c == '/')
      c = '\\';
  }
  return text;
}

const char *CPS2Assets::BaseName(const char *pName) {
  const char *pBase = pName + strlen(pName);
  while (pBase > pName && pBase[-1] != '\\' && pBase[-1] != '/')
    pBase--;
  return pBase;
}

bool CPS2Assets::IsKept(const char *pName) {
  std::string base = Files::Upper(BaseName(pName));
  for (const char *pKept : kKeptMapFiles)
    if (base == pKept)
      return true;
  return false;
}

bool CPS2Assets::IsMapFile(const char *pName) {
  return Files::Upper(pName).compare(0, sizeof(kMapFolder) - 1, kMapFolder) ==
             0 &&
         !IsKept(pName);
}

// the files a game path may be: on a case-sensitive file system a folder can
// hold PC's LAn.IDE beside the disc's LAN.IDE, and each is a candidate
std::vector<std::string> CPS2Assets::Files::Candidates(const char *pPath) {
  char buffer[1024];
  std::string full = CPS2Disc::GamePath(pPath, buffer, sizeof(buffer));
  std::vector<std::string> found;
#ifdef _WIN32
  found.push_back(full);
#else
  for (char &c : full)
    if (c == '\\')
      c = '/';
  // each folder of the path matched in any case, then every name of the last
  // folder that's the file's in any case
  std::string folder = !full.empty() && full[0] == '/' ? "/" : "";
  size_t start = folder.size();
  std::vector<std::string> parts;
  for (size_t i = start; i <= full.size(); i++) {
    if (i == full.size() || full[i] == '/') {
      if (i > start)
        parts.push_back(full.substr(start, i - start));
      start = i + 1;
    }
  }
  // every folder of the path in any case (a copy of the disc's DATA\MAPS\LA
  // beside PC's data\maps\LA makes two), then every name in them that's the
  // file's in any case
  std::vector<std::string> folders(1, folder);
  for (size_t p = 0; p < parts.size(); p++) {
    std::string wanted = Files::Upper(parts[p].c_str());
    std::vector<std::string> next;
    for (const std::string &in : folders) {
      // the folder's every name (the platform layer's listing, in name order;
      // #6143: it was readdir's, in the file system's order)
      PsFileFound entry;
      PsFileFind *find = psFileFindFirst((in + "*").c_str(), &entry);
      if (find == nullptr)
        continue;
      do {
        if (Files::Upper(entry.name) != wanted)
          continue;
        if (p + 1 == parts.size())
          found.push_back(in + entry.name);
        else
          next.push_back(in + entry.name + "/");
      } while (psFileFindNext(find, &entry));
      psFileFindClose(find);
    }
    folders = next;
  }
#endif
  return found;
}

// whether one of a path's candidates is the disc's file; the one taken
bool CPS2Assets::Files::FindDiscFile(const PS2DiscFile &file,
                                     std::string *pTaken) {
  for (const std::string &candidate : Files::Candidates(file.pPath)) {
    uint8_t digest[20];
    if (CPS2Disc::FileSha1(candidate.c_str(), digest) &&
        memcmp(digest, file.sha1, sizeof(digest)) == 0) {
      *pTaken = candidate;
      return true;
    }
  }
  return false;
}

// whether one of these files has the disc's file's bytes
bool CPS2Assets::Files::IsDiscFile(const PS2DiscFile &file,
                                   const std::vector<std::string> &paths) {
  for (const std::string &path : paths) {
    uint8_t digest[20];
    if (CPS2Disc::FileSha1(path.c_str(), digest) &&
        memcmp(digest, file.sha1, sizeof(digest)) == 0)
      return true;
  }
  return false;
}

// a folder as gtasamf's two calls may give it: one separator, no slash at the
// end, any case
std::string CPS2Assets::Files::FolderKey(const char *pFolder) {
  std::string key = Upper(pFolder);
  while (!key.empty() && key[key.size() - 1] == '\\')
    key.erase(key.size() - 1);
  return key;
}

// names for a message: the first limit of them, then how many more
std::string CPS2Assets::Files::List(const std::vector<std::string> &names,
                                    size_t limit) {
  std::string text;
  for (size_t i = 0; i < names.size() && i < limit; i++)
    text += std::string(" ") + names[i];
  if (names.size() > limit)
    text += " and " + std::to_string(names.size() - limit) + " more";
  return text;
}

// whether the pack in folder (with its separator) needs PC's map: its pack.ini
// has `requires = pc-map` in its [sa_modern] section (sa_data_files' map
// fixes). gtasamf reads only the [pack] section
bool CPS2Assets::Files::RequiresPcMap(const std::string &folder) {
  s_native file = CFileMgr::OpenFileAsIs((folder + "pack.ini").c_str(), "rb");
  if (file <= 0)
    return false;
  std::string text;
  int32 size = CFileMgr::GetTotalSizeAsIs(file);
  if (size > 0 && size <= 16 * 1024) {
    text.resize(size);
    if (CFileMgr::Read(file, &text[0], size) != size)
      text.clear();
  }
  CFileMgr::CloseFile(file);

  bool inSection = false;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos)
      end = text.size();
    std::string line;
    for (size_t i = start; i < end; i++)
      if (text[i] != ' ' && text[i] != '\t' && text[i] != '\r')
        line += (char)(text[i] >= 'A' && text[i] <= 'Z' ? text[i] - 'A' + 'a'
                                                        : text[i]);
    start = end + 1;
    if (!line.empty() && line[0] == '[')
      inSection = line == "[sa_modern]";
    else if (inSection && line == "requires=pc-map")
      return true;
  }
  return false;
}

void CPS2Assets::Files::Stop(const std::string &why) {
  PortLogError("PS2 files: %s (#5949)\n", why.c_str());
  psFatalErrorMessage(why.c_str());
}

void CPS2Assets::Decide() {
  if (ms_bDecided)
    return;
  ms_bDecided = true;

  char buffer[1024];
  bool gtaIntIsPs2 = CPS2Disc::ImageIs(
      CPS2Disc::GamePath("MODELS\\GTA_INT.IMG", buffer, sizeof(buffer)),
      PS2DISC_GTA_INT_SIZE, PS2DISC_GTA_INT_ENTRIES, kPS2DiscGtaIntSha1);

  if (!CPS2Disc::IsReady()) {
    // PC's map: none of its files may be the disc's alone, whose ids would
    // name other models in PC's gta3.img
    std::string ps2Files;
    if (gtaIntIsPs2)
      ps2Files += " models\\gta_int.img";
    for (const PS2DiscFile &file : kPS2DiscFiles) {
      std::string taken;
      if (file.differsFromPc && !file.keptAsPc &&
          Files::Candidates(file.pPath).size() == 1 &&
          Files::FindDiscFile(file, &taken))
        ps2Files += std::string(" ") + file.pPath;
    }
    if (!ps2Files.empty())
      Files::Stop(
          "models\\gta3.img is PC's, but these are the PS2 disc's:" + ps2Files +
          ". Copy the PS2's gta3.img too, or put PC's files back "
          "(docs/ps2-files.md)");
    // the game's own files are PC's: the set may be a resource pack's
    DecidePack();
    return;
  }

  // the PS2's map: all of it
  std::string missing;
  int count = 0;
  if (!gtaIntIsPs2) {
    missing += " models\\gta_int.img";
    count++;
  }
  for (const PS2DiscFile &file : kPS2DiscFiles) {
    std::string taken;
    if (Files::FindDiscFile(file, &taken)) {
      if (file.keptAsPc && file.differsFromPc)
        PortLogWarn("PS2 files: %s is the PS2 disc's, where the PS2 asset "
                    "set keeps PC's (docs/ps2-files.md, #5949)\n",
                    file.pPath);
      else if (!file.keptAsPc)
        CPS2Disc::Choose(file.pPath, taken.c_str());
    } else if (!file.keptAsPc) {
      if (count++ < 8)
        missing += std::string(" ") + file.pPath;
    }
  }
  if (count != 0) {
    char more[64] = "";
    if (count > 8)
      snprintf(more, sizeof(more), " and %d more", count - 8);
    Files::Stop("models\\gta3.img is the PS2 disc's, but these aren't:" +
                missing + more +
                ". Copy them from your disc too, or put PC's gta3.img back "
                "(docs/ps2-files.md)");
    return;
  }
  ms_bInUse = true;
  PortLogInfo("PS2 assets: the PS2 disc's map, models and textures, PC's "
              "script and texts (#5949)\n");
}

bool CPS2Assets::IsServedByPack(const char *pName, bool bAlone) {
  const char *ids[16];
  uint32_t count = 0;
  // by its file name, without the spaces gta.dat's lines end with
  std::string name = Files::Upper(BaseName(pName));
  gtasamf_i32 from = gtasamf_embed_data_source(name.c_str(), ids, 16, &count);
  if (from != 1 && (bAlone || from != 2))
    return false;
  for (uint32_t i = 0; i < count && i < 16; i++)
    for (const std::string &id : Files::ms_PackIds)
      if (id == ids[i])
        return true;
  return false;
}

// Not PC's (gtasamf 0.7): with the game's own map PC's, the set is a pack's
// when CheckEntry took one (its whole map the disc's) and gtasamf uses it, and
// the map's data files in effect are that pack's: its own, or a merge with a
// pack above it (gtasamf_embed_data_source: 1 an entry's, 2 merged). A pack
// above it that replaces them all, or a pack turned off, leaves PC's map
void CPS2Assets::DecidePack() {
  if (Files::ms_PackFolders.empty())
    return;
  gtasamf_embed_entry entries[64];
  for (gtasamf_embed_entry &entry : entries) {
    memset(&entry, 0, sizeof(entry));
    entry.struct_size = sizeof(entry);
  }
  uint32_t count = gtasamf_embed_entries(entries, 64);
  for (uint32_t i = 0; i < count && i < 64; i++) {
    std::string key = Files::FolderKey(entries[i].folder);
    for (const std::string &folder : Files::ms_PackFolders)
      if (folder == key)
        Files::ms_PackIds.push_back(entries[i].id);
  }
  if (Files::ms_PackIds.empty())
    return;

  std::vector<std::string> others;
  int served = 0;
  for (const PS2DiscFile &file : kPS2DiscFiles) {
    // PC's own copy of the ones with the same bytes does as well
    if (file.keptAsPc || !file.differsFromPc)
      continue;
    if (IsServedByPack(file.pPath, false))
      served++;
    else
      others.push_back(BaseName(file.pPath));
  }
  const char *ids[4];
  uint32_t datCount = 0;
  gtasamf_i32 datFrom =
      gtasamf_embed_data_source("DATA\\GTA.DAT", ids, 4, &datCount);
  const char *pDatFrom = datFrom == 1   ? ids[0]
                         : datFrom == 2 ? "a merge"
                                        : "the game's";
  if (served == 0) {
    PortLogInfo("PS2 files: the resource pack \"%s\" has the PS2 disc's map, "
                "but packs above it replace it: PC's map (#5949)\n",
                Files::ms_PackIds[0].c_str());
    return;
  }
  if (!others.empty())
    Files::Stop("The resource pack \"" + Files::ms_PackIds[0] +
                "\" has the PS2 disc's map, but these of the map in effect "
                "aren't its:" +
                Files::List(others, 8) +
                ". Turn off the packs that replace them (docs/ps2-files.md)");
  ms_bInUse = true;
  ms_bFromPack = true;
  PortLogInfo("PS2 assets: the PS2 disc's map, models and textures from the "
              "resource pack \"%s\" (gta.dat: %s), PC's script and texts "
              "(#5949)\n",
              Files::ms_PackIds[0].c_str(), pDatFrom);
}

bool CPS2Assets::IsInUse() {
  Decide();
  return ms_bInUse;
}

bool CPS2Assets::IsFromPack() { return IsInUse() && ms_bFromPack; }

const char *CPS2Assets::Name(const char *pName, char *pBuffer, size_t size) {
  // a pack's set is served by gtasamf in the game's names: none to rename
  if (pName == nullptr || !IsInUse() || ms_bFromPack || !IsMapFile(pName))
    return pName;
  snprintf(pBuffer, size, "%s%s", PS2DISC_PREFIX, pName);
  return pBuffer;
}

const char *CPS2Assets::GetFixedCopy(const char *pName, char *pBuffer,
                                     size_t size) {
  // decided by then: LoadLevel names each map file (Name) before it opens it
  if (!ms_bDecided || !ms_bFromPack || pName == nullptr || !IsMapFile(pName) ||
      !IsServedByPack(pName, true))
    return nullptr;
  return CPS2Disc::FixedPath(pName, pBuffer, size);
}

bool CPS2Assets::CheckEntry(const char *pFolder, const char *const *ppFiles,
                            uint32_t count, char *pReason, size_t size) {
  // the pack's files by their names, as gtasamf matches them: anywhere in the
  // pack, any case
  std::unordered_map<std::string, std::vector<std::string>> byName;
  std::string folder = pFolder;
  if (!folder.empty() && folder[folder.size() - 1] != '/' &&
      folder[folder.size() - 1] != '\\')
    folder += '/';
  for (uint32_t i = 0; i < count; i++)
    byName[Files::Upper(BaseName(ppFiles[i]))].push_back(folder + ppFiles[i]);

  // Not PC's (sa_modern#PRNUM): a pack of fixes to PC's map (sa_data_files'
  // "sa_modern map fixes", `requires = pc-map` in its pack.ini) is refused
  // while the PS2 disc's map is in use: copied over the game's files, or a
  // pack taken for it this start. gtasamf checks the entries highest first,
  // so a PS2 pack above it has been checked by then; one below it is reported
  // by DecidePack, as any pack that replaces its map files
  if (Files::RequiresPcMap(folder) &&
      (CPS2Disc::IsReady() || !Files::ms_PackFolders.empty())) {
    const char *pWhy = "it fixes PC's map, and the PS2 disc's map is in use "
                       "(docs/ps2-files.md)";
    PortLogInfo("PS2 files: the resource pack %s refused: %s (#5949)\n",
                pFolder, pWhy);
    snprintf(pReason, size, "%s", pWhy);
    return false;
  }
  auto paths = [&byName](const char *pName) {
    auto found = byName.find(pName);
    return found != byName.end() ? found->second : std::vector<std::string>();
  };

  bool gta3IsPs2 = false;
  for (const std::string &path : paths("GTA3.IMG"))
    gta3IsPs2 = gta3IsPs2 || CPS2Disc::IsGta3Img(path.c_str());
  bool gtaIntIsPs2 = false;
  for (const std::string &path : paths("GTA_INT.IMG"))
    gtaIntIsPs2 =
        gtaIntIsPs2 ||
        CPS2Disc::ImageIs(path.c_str(), PS2DISC_GTA_INT_SIZE,
                          PS2DISC_GTA_INT_ENTRIES, kPS2DiscGtaIntSha1);

  // the disc's map files the pack has where PC's differ, and the map files it
  // lacks or has otherwise
  std::vector<std::string> discs, missing, kept;
  if (gtaIntIsPs2)
    discs.push_back("models\\gta_int.img");
  else
    missing.push_back("models\\gta_int.img");
  for (const PS2DiscFile &file : kPS2DiscFiles) {
    std::vector<std::string> candidates =
        paths(Files::Upper(BaseName(file.pPath)).c_str());
    bool isDisc = !candidates.empty() && Files::IsDiscFile(file, candidates);
    if (isDisc && file.differsFromPc && file.keptAsPc)
      kept.push_back(BaseName(file.pPath));
    else if (isDisc && file.differsFromPc)
      discs.push_back(file.pPath);
    // one PC's has the same bytes of may be left out: the game's serves
    else if (!isDisc && !file.keptAsPc &&
             (file.differsFromPc || !candidates.empty()))
      missing.push_back(file.pPath);
  }
  if (!gta3IsPs2 && discs.empty())
    return true; // not the PS2's map: any other pack

  std::string why;
  if (!gta3IsPs2)
    why = "models\\gta3.img is PC's, but these are the PS2 disc's:" +
          Files::List(discs, 3) +
          ". Put the PS2's gta3.img in the pack too, or take them out "
          "(docs/ps2-files.md)";
  else if (!missing.empty())
    why = "models\\gta3.img is the PS2 disc's, but these aren't:" +
          Files::List(missing, 3) +
          ". Copy them from your disc into the pack too (docs/ps2-files.md)";
  if (!why.empty()) {
    PortLogWarn("PS2 files: the resource pack %s refused: %s; in all:%s "
                "(#5949)\n",
                pFolder, why.c_str(),
                Files::List(gta3IsPs2 ? missing : discs, 1000).c_str());
    snprintf(pReason, size, "%s", why.c_str());
    return false;
  }
  for (const std::string &name : kept)
    PortLogWarn("PS2 files: the resource pack %s has the PS2 disc's %s, where "
                "the PS2 asset set keeps PC's (docs/ps2-files.md, #5949)\n",
                pFolder, name.c_str());
  Files::ms_PackFolders.push_back(Files::FolderKey(pFolder));
  PortLogInfo("PS2 files: the resource pack %s is the PS2 disc's map (PAL "
              "v1.03, #5949)\n",
              pFolder);
  return true;
}

bool CPS2Assets::SkipTimeCycleBoxes(const char *pFilename) {
  return IsInUse() && Files::Upper(BaseName(pFilename)) == "SEABED.IPL";
}

const char *CPS2Assets::PcMap(size_t *pSize) {
  if (!ms_bPcMapRead) {
    ms_bPcMapRead = true;
    char buffer[1024];
    // through CFileMgr, whose fopen is the port's (PS2Disc.cpp)
    s_native file = CFileMgr::OpenFile(
        CPS2Disc::GamePath("DATA\\PC-MAP.TXT", buffer, sizeof(buffer)), "rb");
    if (file > 0) {
      static char block[16384];
      for (;;) {
        int32 got = CFileMgr::Read(file, block, sizeof(block));
        if (got <= 0)
          break;
        Files::ms_PcMap.append(block, (size_t)got);
        if (got < (int32)sizeof(block))
          break;
      }
      CFileMgr::CloseFile(file);
    }
  }
  *pSize = Files::ms_PcMap.size();
  return Files::ms_PcMap.c_str();
}

void CPS2Assets::ApplyPcDrawDistances() {
  if (!IsInUse())
    return;
  size_t size;
  const char *pText = PcMap(&size);
  SaveTranslationTables tables;
  std::unordered_map<std::string, float> distances;
  if (!tables.LoadPcMap(pText, size, &distances)) {
    PortLogWarn("PS2 assets: no data\\pc-map.txt in the game's folder: the "
                "PS2's draw distances are kept (#5949)\n");
    return;
  }
  int raised = 0;
  for (const auto &entry : distances) {
    int32 index;
    CBaseModelInfo *pModelInfo =
        CModelInfo::GetModelInfo(entry.first.c_str(), &index);
    if (pModelInfo != nullptr &&
        pModelInfo->GetLodDistanceUnscaled() < entry.second) {
      pModelInfo->SetLodDistance(entry.second);
      raised++;
    }
  }
  PortLogInfo("PS2 assets: %d of the PS2's models take PC's longer draw "
              "distance (#5949)\n",
              raised);
}
