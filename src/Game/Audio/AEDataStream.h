#pragma once

#include <stddef.h>

#include "../skeleton/platform.h" // PsFile

// PC's was an IStream (COM's, with its IUnknown: QueryInterface, AddRef and
// Release on an interlocked count, Read, Seek and Stat, the rest E_NOTIMPL), so
// the user track player's DirectShow and Windows Media decoders could read it,
// on a Win32 file: 0x28 bytes, with what Android has at m_pHeader not here.
// Every sa_modern build decodes those tracks with FFmpeg through FillBuffer and
// Seek (port/linux/audio/usertracks_ffmpeg.cpp), so that COM form was dead code
// and is gone (#6143); the file is the platform layer's PsFile
// final: deleted as itself (its destructor isn't virtual)
class CAEDataStream final {
  PsFile *m_File;       // 0x04
  char *m_pFileName;    // 0x08
  bool m_bInitialised;  // 0x0c
  unsigned int m_cur;   // 0x10
  unsigned int m_start; // 0x14
  unsigned int m_size;  // 0x18

public:
  // public, which Android's isn't: the decoders' GetStreamID read it
  // themselves, as the original has no copy of GetID (each call would leave
  // one)
  int m_ID; // 0x1c

private:
  bool m_bEncrypted; // 0x20

public:
  CAEDataStream(int ID, char *pFileName, int start, int size, bool bEncrypted);
  ~CAEDataStream();
  size_t FillBuffer(void *dest, size_t destSize);
  long GetCurrentPosition();
  int Seek(long pos, int whence);
  void Close();
  bool Initialise();
  int GetID() { return m_ID; }
  // libGTASA's DWARF declares this (AEDataStream.h:43); no libGTASA unit
  // defines it
  void SetStartOffset(unsigned long);
};
