#include "Directory.h"
#include "FileMgr.h"
#include "KeyGen.h"
#include <stdio.h>
#include <string.h>

CDirectory::CDirectory() {
  m_number = 0;
  m_size = 0;
  m_pDirInfo = nullptr;
  m_bOwnBuffer = false; // #6064: Grow reads it
}

CDirectory::CDirectory(int32 size) {
  m_size = size;
  m_number = 0;
  m_pDirInfo = new DirectoryInfo[size];
  m_bOwnBuffer = true;
}

CDirectory::~CDirectory() {
  if (m_pDirInfo && m_bOwnBuffer)
    delete[] m_pDirInfo;
}

void CDirectory::Init(int32 size, void *pBuffer) {
  m_number = 0;
  m_size = size;
  m_pDirInfo = static_cast<DirectoryInfo *>(pBuffer);
  m_bOwnBuffer = false;
}

void CDirectory::AddItem(const CDirectory::DirectoryInfo &dirInfo) {
  // #6064: a full directory takes a buffer of its own twice the size (the
  // entries copied over), where PC's said "Too many objects without modelinfo
  // structures" and left the entry out: the extra objects', cutscene's and
  // player.img's directories are sized by their archives
  // the count starts at 0 (the constructors, Init and Empty set it); a count
  // gone wrong starts the directory again rather than writing ahead of it
  if (m_number < 0)
    m_number = 0;
  if (m_number >= m_size || m_pDirInfo == nullptr)
    Grow();
  m_pDirInfo[m_number++] = dirInfo;
}

// New (#6064): AddItem's room, the buffer twice as big and the directory's own
void CDirectory::Grow() {
  int32 newSize = m_size > 0 ? m_size * 2 : 64;
  while (newSize <= m_number) // room for the entry AddItem adds
    newSize *= 2;
  DirectoryInfo *pNew = new DirectoryInfo[newSize];
  if (m_number > 0 && m_pDirInfo)
    memcpy(pNew, m_pDirInfo, m_number * sizeof(DirectoryInfo));
  if (m_pDirInfo && m_bOwnBuffer)
    delete[] m_pDirInfo;
  m_pDirInfo = pNew;
  m_size = newSize;
  m_bOwnBuffer = true;
}

// A .dir/.img directory: a 4-byte tag, the entry count, then the entries
void CDirectory::ReadDirFile(const char *pFilename) {
  s_native fid;
  DirectoryInfo info;

  fid = CFileMgr::OpenFile(pFilename, "rb");

  char tag[5] = ""; // #4452: the 4-byte tag and a terminator
  int32 numEntries;
  CFileMgr::Read(fid, tag, 4);
  CFileMgr::Read(fid, reinterpret_cast<char *>(&numEntries),
                 sizeof(numEntries));
  while (numEntries--) {
    CFileMgr::Read(fid, reinterpret_cast<char *>(&info), sizeof(info));
    AddItem(info);
  }
  CFileMgr::CloseFile(fid);
}

bool CDirectory::WriteDirFile(const char *pFilename) {
  s_native fid;
  int32 size;

  fid = CFileMgr::OpenFileForWriting(pFilename);
  size = CFileMgr::Write(fid, reinterpret_cast<char *>(m_pDirInfo),
                         sizeof(DirectoryInfo) * m_number);
  CFileMgr::CloseFile(fid);
  if ((size_t)size == sizeof(DirectoryInfo) * m_number)
    return true;
  return false;
}

CDirectory::DirectoryInfo *CDirectory::FindItem(const char *pFilename) {
  int32 i;
  for (i = 0; i < m_number; i++) {
    if (!_stricmp(m_pDirInfo[i].name, pFilename))
      return &m_pDirInfo[i];
  }
  return nullptr;
}

bool CDirectory::FindItem(const char *pFilename, uint32 &posn, uint32 &size) {
  DirectoryInfo *pDirInfo = FindItem(pFilename);
  if (pDirInfo) {
    size = pDirInfo->size;
    posn = pDirInfo->posn;
    return true;
  }
  return false;
}

bool CDirectory::FindItem(uint32 key, uint32 &posn, uint32 &size) {
  int32 i;
  for (i = 0; i < m_number; i++) {
    uint32 key2 = CKeyGen::GetUppercaseKey(m_pDirInfo[i].name);
    if (key == key2) {
      size = m_pDirInfo[i].size;
      posn = m_pDirInfo[i].posn;
      return true;
    }
  }
  return false;
}
