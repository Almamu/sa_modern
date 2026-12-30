#include "AEDataStream.h"
#include "../Core/dma.h"
#include "../Maths/Maths.h" // MIN
#include "AEStreamTransformer.h"

CAEStreamTransformer AEStreamTransformer;

// First, as libGTASA defines it (AEDataStream.cpp:17, FillBuffer :46)
CAEDataStream::CAEDataStream(int ID, char *file, int start, int size,
                             bool encrypted)
    : m_pFileName(file), m_bInitialised(false), m_cur(0), m_start(start),
      m_size(size), m_ID(ID), m_bEncrypted(encrypted) {}

// Second, as libGTASA defines it (AEDataStream.cpp:31)
CAEDataStream::~CAEDataStream() {
  if (m_bInitialised)
    Close();

  if (m_pFileName) {
    delete[] m_pFileName;
    m_pFileName = nullptr;
  }
}

size_t CAEDataStream::FillBuffer(void *dest, size_t destSize) {
  // PC asked for ReadFile's error when it failed, and dropped it
  uint32 toRead = MIN((uint32)destSize, m_cur - m_size - m_start);
  uint32 dwBytes = psFileRead(m_File, dest, toRead);

  if (m_bEncrypted)
    AEStreamTransformer.TransformBuffer(dest, dwBytes, m_cur);

  m_cur += dwBytes;

  return dwBytes;
}

long CAEDataStream::GetCurrentPosition() {
  return psFileSeek(m_File, 0, PS_FILE_CURRENT) - m_start;
}

int CAEDataStream::Seek(long pos, int whence) {
  switch (whence) {
  case PS_FILE_BEGIN:
    pos += m_start;
    break;
  case PS_FILE_END:
    pos = m_size + m_start - pos;
    whence = PS_FILE_BEGIN;
    break;
  }

  m_cur = psFileSeek(m_File, pos, whence);

  return m_cur - m_start;
}

void CAEDataStream::Close() {
  m_bInitialised = false;
  psFileClose(m_File);
}

bool CAEDataStream::Initialise() {
  if (m_bInitialised)
    return true;

  bool ret = false;

  m_File = psFileOpenRead(m_pFileName);

  if (m_File != nullptr) {
    Seek(0, PS_FILE_BEGIN);
    ret = true;
    m_bInitialised = true;
  }

  if (m_size == 0)
    m_size = psFileGetSize(m_File);

  return ret;
}
