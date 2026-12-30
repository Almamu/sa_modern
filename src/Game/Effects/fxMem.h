// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"

#include <vector>

// the alignment the effects ask FxMemoryPool_c::GetMem for (their 16-bit arrays
// ask for 2), and the pool's size (this build's: Android's is 512 KB). Real
// names unknown: Android has the literals
#define FX_MEM_ALIGN 4 // real name unknown
// #6063: the pool's first chunk, twice PC's 1 MB, and the size of each chunk
// GetMem adds when a request doesn't fit (a bigger request gets a chunk of its
// own size). PC's GetMem gave out memory past the pool's end. The name of the
// chunk's size is ours
#define FX_MEM_POOL_SIZE (2 * 1024 * 1024) // real name unknown
#define FX_MEM_CHUNK_SIZE (1024 * 1024)

class FxMemoryPool_c {
  uint8 *m_pMem; // the chunk GetMem gives out from (the first, as PC's)
  uint32 m_size;
  uint32 m_currByte;
  // #6063: the first chunk, the chunks added after it, and the bytes given out
  // from and the sizes of the chunks before m_pMem
  uint8 *m_pFirstMem;
  uint32 m_firstSize;
  std::vector<uint8 *> m_extraChunks;
  uint32 m_nUsedBefore;
  uint32 m_nSizeBefore;
  bool8 AddChunk(uint32 minSize);

public:
  FxMemoryPool_c();
  ~FxMemoryPool_c();
  bool8 Init();
  void Exit();
  // s_native, where Android has int32: the effects' operator news give it a
  // size_t, a 64-bit one in the port (#4471)
  uint8 *GetMem(s_native numBytes, int32 alignment);
  // GetMem for an array of count Ts. Not in the DWARF: real name unknown,
  // named after GetMem (was a cast of GetMem's bytes at each use, #6074)
  template <class T> T *GetMemArray(s_native count, int32 alignment) {
    return reinterpret_cast<T *>(GetMem(count * sizeof(T), alignment));
  }
  void Optimise();
  void Reset();
  // #6075: the bytes given out and the pool's size (the performance
  // overlay's), (#6063) every chunk's
  uint32 GetUsed() const { return m_nUsedBefore + m_currByte; }
  uint32 GetSize() const { return m_nSizeBefore + m_size; }
};
