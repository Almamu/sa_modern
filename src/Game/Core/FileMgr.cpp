#include "FileMgr.h"
#include "PS2Assets.h"
#include "PS2Disc.h"
#include <rwcore.h>
#include <stdio.h>
#include <string.h>

// InitUserDirectories, the PC's own, which isn't on Android
#include "../skeleton/platform.h" // psFolderGetCurrent, psFolderSetCurrent
#include "../win/osw.h"
#include "gtasamf/embed.h" // not PC's: gtasamf's resource packs (spec 008)

// The ports' handles (#4849): the FILE pointer shifted right a bit. The
// original's callers test a handle for failure with `<= 0` (LoadDecisionMaker,
// text.cpp, fxLoad, the bank loader...) or for success with `> 0`, which holds
// for any pointer below 2 GB, where PC's heap is. On 32-bit Linux a FILE can be
// above it (one from a thread's malloc arena), so the bare pointer is a
// negative s_native and a file that opened is taken as missing: every decision
// maker came out empty, so the player's group never answered the leader getting
// into a car. A FILE is at least 4-byte aligned, so the shift loses nothing,
// and any pointer becomes a positive number (NULL stays 0)
#define FILE_HANDLE(fp) ((s_native)((u_native)(fp) >> 1))
#define HANDLE_FILE(id)                                                        \
  (reinterpret_cast<FILE *>(static_cast<u_native>(id) << 1))

// Android defines ms_dualLayer and ms_layerStart after the two names: the .bss
// has them after the names, which with the precompiled header means defined
// ahead of them (b71b60, b71b64)
uint32 CFileMgr::ms_layerStart;
int32 CFileMgr::ms_dualLayer;
char CFileMgr::ms_rootDirName[FILEMGR_DIR_NAME_SIZE];
char CFileMgr::ms_dirName[FILEMGR_DIR_NAME_SIZE];

// (fix) PC built these folder names with strcpy and strcat, which ran past the
// buffers into the names after them when the user's folder, or the game's with
// a folder name appended, was longer (FILEMGR_DIR_NAME_SIZE). Here every copy
// is bounded: a name that doesn't fit is cut, and the chdir to it fails as a
// missing folder's does
void CFileMgr::AppendDirName(char *pDest, const char *pName) {
  strncat(pDest, pName, FILEMGR_DIR_NAME_SIZE - strlen(pDest) - 1);
}

void CFileMgr::CopyDirName(char *pDest, const char *pName) {
  strncpy(pDest, pName, FILEMGR_DIR_NAME_SIZE - 1);
  pDest[FILEMGR_DIR_NAME_SIZE - 1] = '\0';
}

void CFileMgr::Initialise() {
  if (!psFolderGetCurrent(ms_rootDirName, FILEMGR_DIR_NAME_SIZE))
    ms_rootDirName[0] = '\0';
  AppendDirName(ms_rootDirName, "\\");
}

void CFileMgr::ChangeDir(const char *pDirName) {
  if (*pDirName == '\\') {
    CopyDirName(ms_dirName, ms_rootDirName);
    pDirName++;
  }

  if (*pDirName != '\0') {
    AppendDirName(ms_dirName, pDirName);
    if (pDirName[strlen(pDirName) - 1] != '\\')
      AppendDirName(ms_dirName, "\\");
  }

  psFolderSetCurrent(ms_dirName);
}

void CFileMgr::SetDir(const char *pDirName) {
  CopyDirName(ms_dirName, ms_rootDirName);
  if (*pDirName != '\0') {
    AppendDirName(ms_dirName, pDirName);
    if (pDirName[strlen(pDirName) - 1] != '\\')
      AppendDirName(ms_dirName, "\\");
  }

  psFolderSetCurrent(ms_dirName);
}

// (fix) PC didn't say whether the chdir worked. When the user's folder is
// missing and can't be made (a documents folder that isn't there or can't be
// written; on the ports a user folder whose parent isn't writable, or
// $GTASA_USER_DIR on a drive that isn't mounted), the current folder stayed the
// one before, the game's own (#4427, roA), and the files its callers write by
// their bare names went there: gta_sa.set, stats.html, replay.rep and the
// gallery's photos were written into the game's data folder, and a cancelled
// user-tracks scan deleted that folder's sa-ufiles.dat and sa-utrax.dat. A
// read-only data folder (a Linux package, Flatpak, AppImage, Program Files
// without virtualization) failed them all. The writers now check this and write
// nothing; the folder is still current when it's true
bool CFileMgr::SetDirMyDocuments() {
  CopyDirName(ms_dirName, InitUserDirectories());
  return psFolderSetCurrent(ms_dirName);
}

int32 CFileMgr::LoadFile(const char *pFilename, uint8 *pBuffer,
                         int32 bufferSize, const char *pReadString) {
  // not PC's: a data file a resource pack has (the train tracks' tracks.dat
  // and the others) is read from the pack, or from gtasamf's merge, as
  // OpenFile's are (gtasamf 0.6, spec 009)
  char packPath[1024];
  FILE *fp = GetPackPath(pFilename, pReadString, packPath, sizeof(packPath))
                 ? fopen(packPath, pReadString)
                 : fopen(pFilename, pReadString);
  if (fp == nullptr)
    return -1;

  int32 total = 0;
  int32 numRead;
  do {
    numRead = (int32)fread(&pBuffer[total], 1, FILEMGR_READ_CHUNK_SIZE, fp);
    if (numRead < 0)
      return -1;
    total += numRead;
  } while (numRead == FILEMGR_READ_CHUNK_SIZE);

  pBuffer[total] = 0;
  fclose(fp);
  return total;
}

// gta.dat's lines end with the spaces LoadLine makes of their CR LF
// ("DATA\MAPS\LA\LAn.IDE "), which Windows' fopen and the ports' drop; the
// name gtasamf matches is the file's without them. Its answer may be a path
// outside the game's folder (a pack in the user's folder, gtasamf's cache), in
// UTF-8: Windows' fopen takes it as the manifest's code page is UTF-8, the
// ports' as it's absolute
bool CFileMgr::GetPackPath(const char *pFilename, const char *pReadString,
                           char *pOut, int32 size) {
  if (pFilename == nullptr)
    return false;
  size_t length = strlen(pFilename);
  if (length == 0 || pFilename[length - 1] != ' ')
    return gtasamf_embed_open_path(pFilename, pReadString, pOut, size) != 0;
  char name[1024];
  while (length > 0 && pFilename[length - 1] == ' ')
    length--;
  if (length >= sizeof(name))
    return false;
  memcpy(name, pFilename, length);
  name[length] = '\0';
  return gtasamf_embed_open_path(name, pReadString, pOut, size) != 0;
}

s_native CFileMgr::OpenFile(const char *pFilename, const char *pReadString) {
  char path[1024];
  // #5949: the PS2 asset set as a resource pack: a map file of the disc's that
  // the game's ps2 folder has fixed (PS2Assets.h)
  const char *pFixed = CPS2Assets::GetFixedCopy(pFilename, path, sizeof(path));
  if (pFixed != nullptr)
    return FILE_HANDLE(fopen(pFixed, pReadString));

  // not PC's: a loose file a resource pack has by name opens the pack's, and
  // a data file the pack's or gtasamf's merge (gtasamf, specs 008 and 009; its
  // retail hook: the game's fopen, which this calls, before)
  char packPath[1024];
  if (GetPackPath(pFilename, pReadString, packPath, sizeof(packPath)))
    return FILE_HANDLE(fopen(packPath, pReadString));

  // #5949: a file of the player's PS2 disc ("PS2:" names, PS2Disc.h)
  return FILE_HANDLE(
      fopen(CPS2Disc::Path(pFilename, path, sizeof(path)), pReadString));
}

s_native CFileMgr::OpenFileAsIs(const char *pFilename,
                                const char *pReadString) {
  return FILE_HANDLE(fopen(pFilename, pReadString));
}

s_native CFileMgr::OpenFileForWriting(const char *pFilename) {
  return OpenFile(pFilename, "wb");
}

s_native CFileMgr::OpenFileForAppending(const char *pFilename) {
  return OpenFile(pFilename, "a");
}

int32 CFileMgr::Read(s_native id, char *pData, int32 size) {
  return (int32)fread(pData, 1, size, HANDLE_FILE(id));
}

int32 CFileMgr::Write(s_native id, const char *pData, int32 size) {
  return (int32)fwrite(pData, 1, size, HANDLE_FILE(id));
}

bool CFileMgr::Seek(s_native id, int32 offset, int32 origin) {
  return fseek(HANDLE_FILE(id), offset, origin);
}

bool CFileMgr::ReadLine(s_native id, char *pLine, int32 maxLen) {
  return fgets(pLine, maxLen, HANDLE_FILE(id));
}

int32 CFileMgr::CloseFile(s_native id) { return fclose(HANDLE_FILE(id)); }

int32 CFileMgr::GetTotalSize(s_native id) {
  int32 pos = RwOsGetFileInterface()->rwftell(HANDLE_FILE(id));
  RwOsGetFileInterface()->rwfseek(HANDLE_FILE(id), 0, SEEK_END);
  int32 size = RwOsGetFileInterface()->rwftell(HANDLE_FILE(id));
  RwOsGetFileInterface()->rwfseek(HANDLE_FILE(id), pos, SEEK_SET);
  return size;
}

int32 CFileMgr::GetTotalSizeAsIs(s_native id) {
  long pos = ftell(HANDLE_FILE(id));
  fseek(HANDLE_FILE(id), 0, SEEK_END);
  long size = ftell(HANDLE_FILE(id));
  fseek(HANDLE_FILE(id), pos, SEEK_SET);
  return (int32)size;
}

int32 CFileMgr::Tell(s_native id) {
  return RwOsGetFileInterface()->rwftell(HANDLE_FILE(id));
}

int CFileMgr::GetErrorReadWrite(s_native FileHandle) {
  return ferror(HANDLE_FILE(FileHandle));
}

int32 CFileMgr::GetCdError() { return 0; }

const char *CFileMgr::GetCdErrorString(int32 err) { return nullptr; }

bool CFileMgr::GetCdFile(const char *pFilename, uint32 &posn, uint32 &size) {
  return false;
}

int32 CFileMgr::ReadCd(uint32 sector, char *pData, uint32 size) { return 0; }

bool CFileMgr::SyncCd() { return false; }
