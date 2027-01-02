// Not PC's (#4427, wdatA; #6217): the Windows exes' user folder, chosen among
// four, and the user files found in the other three copied into it. Real names
// unknown: none of this is PC's. UserFolder.h has the class; osw.cpp's
// InitUserDirectories (PC's) calls it once, at its first call (psInitialize).
//
// PC took the documents folder from the registry's Explorer "Shell Folders"
// key ("Personal") and made "GTA San Andreas User Files" in it; with no such
// value (or, since #5507, one too long for the user folder's paths) it gave
// "data", the game's data folder by a name relative to the current folder. It
// gave the documents' user folder even when that couldn't be made, so every
// save and the settings failed (#4427). The order now (the user's, #6217: "The
// registry takes preference, if not, the game's folder. If that is not
// writable or goes into the VirtualStore then the other two options"):
// 1. PC's: the registry's "Personal";
// 2. PC's fallback, the game's "data", by its full name from the exe's folder
// (not the current folder's), when it can be written and the write isn't
// redirected into UAC's VirtualStore;
// 3. the shell's documents folder (SHGetFolderPathA), when the registry has
// none, one too long, or another (a stale value);
// 4. the local application data folder (local, not roaming: the user tracks
// and the photos can be large).
// The first where the user folder can be made and a file written is taken.
//
// Reading looks in all four (the user's: "reading should happen on all four so
// we can consolidate all the settings into the right folder"): BringOver
// copies what the other three hold into the chosen one, never moving, deleting
// or overwriting anything, so an older build or PC 1.0 still finds its own.
#include "UserFolder.h"

#include <windows.h>

#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log (#5733)
#include "../SaveLoad/pcsave.h"                   // C_PcSave::SaveFileSlot

// PC's literal, once
static const char USER_FILES_NAME[] = "\\GTA San Andreas User Files";

std::vector<std::string> CUserFolder::ms_aRecord;
std::string CUserFolder::ms_RecordPath;

bool CUserFolder::UserFolderName(std::string *pUserFiles, const char *pFolder,
                                 const char *pName) {
  if (!pFolder[0] ||
      strlen(pFolder) + strlen(pName) + sizeof("\\User Tracks") > MAX_PATH)
    return false;

  *pUserFiles = std::string(pFolder) + pName;
  return true;
}

std::vector<CUserFolder::Candidate> CUserFolder::GetCandidates() {
  std::vector<Candidate> candidates;
  std::string name;
  char folder[MAX_PATH];
  HKEY key = nullptr;
  DWORD size;
  DWORD type;
  bool registry = false;

  // #6241: $GTASA_USER_DIR, as the ports take it (and PortCacheDirectory
  // here): the user folder, alone, for a test run that mustn't touch the
  // player's own (CONTRIBUTING.md's rule)
  const char *own = getenv("GTASA_USER_DIR");
  if (own && *own && strlen(own) < MAX_PATH - sizeof("\\User Tracks")) {
    candidates.push_back({own, false});
    return candidates;
  }

  // 1. PC's: the registry's documents folder. The value is ended here, as the
  // registry keeps a REG_SZ without its 0 if it was written so (#5507)
  if (RegOpenKeyExA(HKEY_CURRENT_USER,
                    "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\"
                    "Shell Folders",
                    0, KEY_READ, &key) == ERROR_SUCCESS) {
    size = sizeof(folder) - 1;

    if (RegQueryValueExA(key, "Personal", nullptr, &type,
                         reinterpret_cast<LPBYTE>(folder),
                         &size) == ERROR_SUCCESS) {
      folder[size] = '\0';
      if (UserFolderName(&name, folder, USER_FILES_NAME)) {
        candidates.push_back({name, true});
        registry = true;
      }
    }

    RegCloseKey(key);
  }

  // 2. PC's "data", by its full name: the exe's folder's, which is the game's
  // whatever the current folder was at start
  DWORD length = GetModuleFileNameA(nullptr, folder, sizeof(folder));
  if (length > 0 && length < sizeof(folder)) {
    while (length > 0 && folder[length - 1] != '\\' &&
           folder[length - 1] != '/')
      length--;
    folder[length] = '\0';
    if (length > 0 && UserFolderName(&name, folder, "data"))
      candidates.push_back({name, false});
  }

  // 3. the shell's documents folder, when the registry had none, one too long,
  // or another (a stale value)
  if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_PERSONAL, nullptr,
                                 SHGFP_TYPE_CURRENT, folder)) &&
      UserFolderName(&name, folder, USER_FILES_NAME) &&
      (!registry || lstrcmpiA(candidates[0].m_Path.c_str(), name.c_str()) != 0))
    candidates.push_back({name, true});

  // 4. the local application data folder
  if (SUCCEEDED(SHGetFolderPathA(nullptr,
                                 CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE,
                                 nullptr, SHGFP_TYPE_CURRENT, folder)) &&
      UserFolderName(&name, folder, USER_FILES_NAME))
    candidates.push_back({name, false});

  return candidates;
}

// UAC's file virtualisation (Vista and later) sends a write that a standard
// user can't make under Program Files, Windows or ProgramData into
// %LOCALAPPDATA%\VirtualStore\<the path without its drive>, for a 32-bit
// process whose manifest gives no execution level. Our exes are never
// virtualised as they ship: link embeds a manifest with asInvoker
// (tools/windows.py's /MANIFEST:EMBED, Visual Studio's default), and a 64-bit
// process never is. A stripped manifest, or a compatibility setting, can turn
// it on, and then `data` in Program Files looks writable while its files are
// somewhere else, which other programs and the next build in another folder
// don't see. So the token is asked first (TokenVirtualizationEnabled, which is
// off for every exe of ours), and only when it's on, the write test's file is
// looked for in the VirtualStore while it's open. That is Windows' documented
// rule for where a redirected file goes; listing the folder instead
// (FindFirstFile) would not tell, since a virtualised process sees the
// VirtualStore's files merged into the real folder's
bool CUserFolder::IsVirtualised() {
  HANDLE token;
  DWORD enabled = 0;
  DWORD size = sizeof(enabled);

  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
    return false;
  if (!GetTokenInformation(token, TokenVirtualizationEnabled, &enabled,
                           sizeof(enabled), &size))
    enabled = 0;
  CloseHandle(token);
  return enabled != 0;
}

bool CUserFolder::IsInVirtualStore(const char *pPath) {
  char local[MAX_PATH];

  // only a path on a drive (C:\...) is virtualised
  if (!(pPath[0] && pPath[1] == ':' && pPath[2] == '\\') ||
      FAILED(SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA, nullptr,
                              SHGFP_TYPE_CURRENT, local)))
    return false;

  std::string stored = std::string(local) + "\\VirtualStore\\" + (pPath + 3);
  return GetFileAttributesA(stored.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool CUserFolder::CanWriteInFolder(const char *pFolder,
                                   bool bRefuseVirtualised) {
  char path[MAX_PATH];

  if (snprintf(path, sizeof(path), "%s\\gta_sa.wtest", pFolder) >=
      static_cast<int>(sizeof(path)))
    return false;

  HANDLE file = CreateFileA(
      path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
      FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);

  if (file == INVALID_HANDLE_VALUE)
    return false;

  // looked for while it's open: the close deletes it, wherever it is
  bool redirected =
      bRefuseVirtualised && IsVirtualised() && IsInVirtualStore(path);
  CloseHandle(file);
  if (redirected)
    PortLogInfo("user folder: %s is redirected into the VirtualStore; not "
                "used\n",
                pFolder);
  return !redirected;
}

int32 CUserFolder::Choose(const std::vector<Candidate> &candidates) {
  for (size_t i = 0; i < candidates.size(); i++) {
    // made if missing; "data" is the game's, there already
    CreateDirectoryA(candidates[i].m_Path.c_str(), nullptr);

    if (CanWriteInFolder(candidates[i].m_Path.c_str(), true))
      return static_cast<int32>(i);
  }
  return -1;
}

// ---- BringOver ----
//
// The user files a start finds in the other three candidates (the user folder
// in each, or `data` itself) are copied into the chosen one, once:
// - the settings: when the chosen folder has no sa.ini, the first one found,
// in the candidates' order; with none anywhere and no gta_sa.set in the chosen
// folder, the first gta_sa.set, which the sa.ini import then reads (#5664);
// - the saves, GTASAsf<n>.b: one the chosen folder doesn't have keeps its
// name; one whose name is taken by another save there is copied to the lowest
// number no file has (#5738's saves have no limit, so none is lost); the same
// bytes under the same name are the same save;
// - replay.rep, when the chosen folder has none;
// - the files of Gallery, Screenshots, User Tracks (its folders, as deep as
// the scan reads them) and vector (the player's own art, VectorArt.cpp): by
// name, a clash with other bytes renamed "<name> (2).<ext>".
// Nothing is overwritten, moved or deleted. imported.txt in the chosen folder
// records each file copied (or found there already) by its path, size and last
// write: a later start skips them, so a save copied in and then saved over, or
// a photo copied in and deleted, isn't brought again, while one the old folder
// got since (PC 1.0 or an older build writing there) is. stats.html, made anew
// by the Stats screen, sa-ufiles.dat and sa-utrax.dat, made by the scan, and
// the logs and reports aren't copied.

bool CUserFolder::FileExists(const std::string &path) {
  DWORD attributes = GetFileAttributesA(path.c_str());
  return attributes != INVALID_FILE_ATTRIBUTES &&
         !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool CUserFolder::FolderExists(const std::string &path) {
  DWORD attributes = GetFileAttributesA(path.c_str());
  return attributes != INVALID_FILE_ATTRIBUTES &&
         (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool CUserFolder::GetFileStamp(const std::string &path, uint64 *pSize,
                               uint64 *pTime) {
  WIN32_FILE_ATTRIBUTE_DATA data;

  if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &data))
    return false;
  *pSize = (static_cast<uint64>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
  *pTime = (static_cast<uint64>(data.ftLastWriteTime.dwHighDateTime) << 32) |
           data.ftLastWriteTime.dwLowDateTime;
  return true;
}

// the sizes first, then the bytes
bool CUserFolder::SameBytes(const std::string &a, const std::string &b) {
  uint64 sizeA, sizeB, time;

  if (!GetFileStamp(a, &sizeA, &time) || !GetFileStamp(b, &sizeB, &time) ||
      sizeA != sizeB)
    return false;

  FILE *fileA = fopen(a.c_str(), "rb");
  FILE *fileB = fileA ? fopen(b.c_str(), "rb") : nullptr;
  bool same = fileA && fileB;
  std::vector<char> bufferA(65536), bufferB(65536);

  while (same) {
    size_t readA = fread(&bufferA[0], 1, bufferA.size(), fileA);
    size_t readB = fread(&bufferB[0], 1, bufferB.size(), fileB);

    same = readA == readB && memcmp(&bufferA[0], &bufferB[0], readA) == 0;
    if (readA < bufferA.size())
      break;
  }
  if (fileA)
    fclose(fileA);
  if (fileB)
    fclose(fileB);
  return same;
}

// a copy that fails if `to` is there: nothing is overwritten
bool CUserFolder::CopyNew(const std::string &from, const std::string &to) {
  if (CopyFileA(from.c_str(), to.c_str(), TRUE))
    return true;
  PortLogWarn("user folder: %s couldn't be copied to %s (error %lu)\n",
              from.c_str(), to.c_str(),
              static_cast<unsigned long>(GetLastError()));
  return false;
}

std::string CUserFolder::RecordLine(const std::string &path) {
  uint64 size = 0, time = 0;
  char stamp[48];

  GetFileStamp(path, &size, &time);
  snprintf(stamp, sizeof(stamp), "%llu %llu ",
           static_cast<unsigned long long>(size),
           static_cast<unsigned long long>(time));
  return stamp + path;
}

bool CUserFolder::IsRecorded(const std::string &line) {
  for (size_t i = 0; i < ms_aRecord.size(); i++) {
    if (lstrcmpiA(ms_aRecord[i].c_str(), line.c_str()) == 0)
      return true;
  }
  return false;
}

void CUserFolder::Record(const std::string &line) {
  if (IsRecorded(line))
    return;
  ms_aRecord.push_back(line);

  // made at the first file brought, with a header saying what it is
  bool made = !FileExists(ms_RecordPath);
  FILE *file = fopen(ms_RecordPath.c_str(), "ab");
  if (!file)
    return;
  if (made)
    fprintf(file, "; the user files copied into this folder from the other "
                  "folders the game looks in\r\n; (each original's size, "
                  "last write and path): they aren't copied again\r\n");
  fprintf(file, "%s\r\n", line.c_str());
  fclose(file);
}

// the lowest save number (0 for GTASAsf1.b) no file in pFolder has, as
// CGenericGameStorage::GetFreeSaveSlot takes
int32 CUserFolder::FreeSaveNumber(const std::string &folder) {
  std::vector<int32> found;
  WIN32_FIND_DATAA data;
  HANDLE find = FindFirstFileA((folder + "\\GTASAsf*.b").c_str(), &data);

  if (find != INVALID_HANDLE_VALUE) {
    do {
      int32 slot = C_PcSave::SaveFileSlot(data.cFileName);
      if (slot >= 0)
        found.push_back(slot);
    } while (FindNextFileA(find, &data));
    FindClose(find);
  }

  for (int32 slot = 0;; slot++) {
    bool taken = false;
    for (size_t i = 0; i < found.size() && !taken; i++)
      taken = found[i] == slot;
    if (!taken)
      return slot;
  }
}

// `from` brought into `folder` as `name` (or, on a clash, as kind says); true
// if it was copied
bool CUserFolder::BringFile(const std::string &from, const std::string &folder,
                            const std::string &name, eUserFileKind kind) {
  std::string line = RecordLine(from);
  if (IsRecorded(line))
    return false;

  std::string to = folder + "\\" + name;
  if (!FileExists(to)) {
    if (!CopyNew(from, to))
      return false;
    Record(line);
    return true;
  }
  if (SameBytes(from, to)) {
    Record(line);
    return false;
  }

  switch (kind) {
  case USER_FILE_SAVE: {
    char newName[32];
    snprintf(newName, sizeof(newName), "GTASAsf%d.b",
             static_cast<int>(FreeSaveNumber(folder)) + 1);
    to = folder + "\\" + newName;
    if (!CopyNew(from, to))
      return false;
    PortLogInfo("user folder: %s is another save than %s's; copied as %s\n",
                from.c_str(), name.c_str(), newName);
    Record(line);
    return true;
  }
  case USER_FILE_FOLDER: {
    size_t dot = name.find_last_of('.');
    std::string stem = dot == std::string::npos ? name : name.substr(0, dot);
    std::string extension = dot == std::string::npos ? "" : name.substr(dot);

    for (int32 n = 2; n < 1000; n++) {
      char suffix[16];
      snprintf(suffix, sizeof(suffix), " (%d)", static_cast<int>(n));
      to = folder + "\\" + stem + suffix + extension;
      if (FileExists(to)) {
        if (SameBytes(from, to)) {
          Record(line);
          return false;
        }
        continue;
      }
      if (!CopyNew(from, to))
        return false;
      Record(line);
      return true;
    }
    return false;
  }
  default:
    // another replay.rep: the chosen folder's is kept
    PortLogInfo("user folder: %s is left where it is: %s has its own\n",
                from.c_str(), name.c_str());
    Record(line);
    return false;
  }
}

// the number of files copied from `from`'s tree into `to`'s, made as needed;
// as deep as the user-tracks scan reads (AEUserRadioTrackManager.cpp's 15)
int32 CUserFolder::BringFolder(const std::string &from, const std::string &to,
                               int32 depth) {
  WIN32_FIND_DATAA data;
  int32 copied = 0;

  if (depth >= 15)
    return 0;

  // made before the user folder's own (InitUserDirectories makes those after
  // this), and so that a folder of empty ones comes over as it is
  CreateDirectoryA(to.c_str(), nullptr);
  HANDLE find = FindFirstFileA((from + "\\*").c_str(), &data);
  if (find == INVALID_HANDLE_VALUE)
    return 0;
  do {
    if (data.cFileName[0] == '.')
      continue;
    if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      copied += BringFolder(from + "\\" + data.cFileName,
                            to + "\\" + data.cFileName, depth + 1);
    } else {
      if (BringFile(from + "\\" + data.cFileName, to, data.cFileName,
                    USER_FILE_FOLDER))
        copied++;
    }
  } while (FindNextFileA(find, &data));
  FindClose(find);
  return copied;
}

// the first pName of the candidates but the chosen one, copied into the
// chosen one: its index; -1 if none has one, -2 if the first one found was
// brought once already (and has since been removed or replaced here)
int32 CUserFolder::BringSettings(const std::vector<Candidate> &candidates,
                                 int32 chosen, const char *pName) {
  for (size_t i = 0; i < candidates.size(); i++) {
    std::string from = candidates[i].m_Path + "\\" + pName;
    if (static_cast<int32>(i) == chosen || !FileExists(from))
      continue;
    std::string line = RecordLine(from);
    if (IsRecorded(line))
      return -2;
    if (!CopyNew(from, candidates[chosen].m_Path + "\\" + pName))
      return -2;
    Record(line);
    return static_cast<int32>(i);
  }
  return -1;
}

void CUserFolder::BringOver(const std::vector<Candidate> &candidates,
                            int32 chosen) {
  if (chosen < 0)
    return;
  const std::string &folder = candidates[chosen].m_Path;

  // the record, its lines as written
  ms_RecordPath = folder + "\\imported.txt";
  ms_aRecord.clear();
  if (FILE *file = fopen(ms_RecordPath.c_str(), "rb")) {
    char line[MAX_PATH + 64];
    while (fgets(line, sizeof(line), file)) {
      line[strcspn(line, "\r\n")] = '\0';
      if (line[0] && line[0] != ';')
        ms_aRecord.push_back(line);
    }
    fclose(file);
  }

  // the settings: one sa.ini, else one gta_sa.set
  const char *pSettings = "sa.ini";
  int32 settingsFrom = -1;
  if (!FileExists(folder + "\\sa.ini")) {
    settingsFrom = BringSettings(candidates, chosen, pSettings);
    if (settingsFrom == -1 && !FileExists(folder + "\\gta_sa.set")) {
      pSettings = "gta_sa.set";
      settingsFrom = BringSettings(candidates, chosen, pSettings);
    }
  }

  for (size_t i = 0; i < candidates.size(); i++) {
    const std::string &from = candidates[i].m_Path;
    if (static_cast<int32>(i) == chosen || !FolderExists(from))
      continue;

    int32 saves = 0;
    int32 files = 0;
    WIN32_FIND_DATAA data;
    HANDLE find = FindFirstFileA((from + "\\GTASAsf*.b").c_str(), &data);
    if (find != INVALID_HANDLE_VALUE) {
      do {
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
            C_PcSave::SaveFileSlot(data.cFileName) >= 0 &&
            BringFile(from + "\\" + data.cFileName, folder, data.cFileName,
                      USER_FILE_SAVE))
          saves++;
      } while (FindNextFileA(find, &data));
      FindClose(find);
    }
    if (FileExists(from + "\\replay.rep") &&
        BringFile(from + "\\replay.rep", folder, "replay.rep",
                  USER_FILE_SINGLE))
      files++;

    const char *const folders[] = {"Gallery", "Screenshots", "User Tracks",
                                   "vector"};
    for (size_t f = 0; f < sizeof(folders) / sizeof(folders[0]); f++) {
      if (FolderExists(from + "\\" + folders[f]))
        files += BringFolder(from + "\\" + folders[f],
                             folder + "\\" + folders[f], 0);
    }

    // e.g. "brought over 2 saves, the settings (sa.ini) and 3 other files"
    std::vector<std::string> parts;
    char part[64];
    if (saves) {
      snprintf(part, sizeof(part), "%d save%s", static_cast<int>(saves),
               saves == 1 ? "" : "s");
      parts.push_back(part);
    }
    if (settingsFrom == static_cast<int32>(i))
      parts.push_back(std::string("the settings (") + pSettings + ")");
    if (files) {
      snprintf(part, sizeof(part), "%d other file%s", static_cast<int>(files),
               files == 1 ? "" : "s");
      parts.push_back(part);
    }
    std::string what;
    for (size_t p = 0; p < parts.size(); p++)
      what += (p == 0 ? "" : p + 1 == parts.size() ? " and " : ", ") + parts[p];
    if (!what.empty())
      PortLogInfo("user folder: brought over %s from %s; the originals are "
                  "left where they are\n",
                  what.c_str(), from.c_str());
  }
}
