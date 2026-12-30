#include "fxMem.h"
#include "../RwStuff/MemoryMgr.h"

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log (#5733)

#include <string.h>

FxMemoryPool_c::FxMemoryPool_c() {}

FxMemoryPool_c::~FxMemoryPool_c() {}

bool8 FxMemoryPool_c::Init() {
  // PC's pool is 1 MB, where Android's is 512 KB; this one's first chunk is
  // FX_MEM_POOL_SIZE (#6063)
  m_size = FX_MEM_POOL_SIZE;
  m_currByte = 0;
  m_nUsedBefore = 0;
  m_nSizeBefore = 0;

  m_pMem = static_cast<uint8 *>(CMemoryMgr::Malloc(m_size, 0));
  m_pFirstMem = m_pMem;
  m_firstSize = m_size;

  if (m_pMem == nullptr)
    return false;

  memset(m_pMem, 0, m_size);

  return true;
}

void FxMemoryPool_c::Exit() {
  Reset();
  if (m_pMem)
    CMemoryMgr::Free(m_pMem);
  m_pMem = m_pFirstMem = nullptr;
}

// #6063: back to the first chunk, the ones added after it freed (everything
// given out from the pool goes with the effects project it was loaded for)
void FxMemoryPool_c::Reset() {
  for (uint8 *pChunk : m_extraChunks)
    CMemoryMgr::Free(pChunk);
  m_extraChunks.clear();
  m_pMem = m_pFirstMem;
  m_size = m_firstSize;
  m_nUsedBefore = 0;
  m_nSizeBefore = 0;
  m_currByte = 0;
}

uint8 *FxMemoryPool_c::GetMem(s_native numBytes, int32 alignment) {
  int32 rem = m_currByte % alignment;
  if (rem > 0)
    m_currByte += alignment - rem;

  // #6063: a request that doesn't fit gets a new chunk, where PC gave out the
  // memory past the pool's end. What's been given out stays where it is
  if ((uint64)m_currByte + (uint64)numBytes > (uint64)m_size &&
      !AddChunk((uint32)numBytes))
    return nullptr;

  uint8 *pMem = &m_pMem[m_currByte];
  m_currByte += (uint32)numBytes;

  return pMem;
}

// New (#6063): a chunk of FX_MEM_CHUNK_SIZE, or of minSize if that's more,
// cleared as Init clears the first, to give out from next
bool8 FxMemoryPool_c::AddChunk(uint32 minSize) {
  uint32 size = minSize > FX_MEM_CHUNK_SIZE ? minSize : FX_MEM_CHUNK_SIZE;
  uint8 *pChunk = static_cast<uint8 *>(CMemoryMgr::Malloc(size, 0));
  if (pChunk == nullptr) {
    PortLogError("effects: the memory pool can't take %u bytes more\n",
                 (unsigned)size);
    return false;
  }
  memset(pChunk, 0, size);
  PortLogInfo("effects: the memory pool takes another %u KB (%u KB in all)\n",
              (unsigned)(size / 1024),
              (unsigned)((m_nSizeBefore + m_size + size) / 1024));
  m_extraChunks.push_back(pChunk);
  m_nUsedBefore += m_currByte;
  m_nSizeBefore += m_size;
  m_pMem = pChunk;
  m_size = size;
  m_currByte = 0;
  return true;
}

// Android's is empty. This build shrinks the pool to what's been used.
void FxMemoryPool_c::Optimise() {
  // The ports leave the pool as it is, as Android's empty Optimise does
  // (#4660): the blueprints loaded into it point into it, and PC's heap shrinks
  // a block in place where a C library's realloc may move it (glibc under
  // qemu-user does, as macOS's malloc can when the size drops to a smaller size
  // class), which left every pointer dangling. Fix from SilentPatch (MIT, by
  // Silent): its "heap corruption fix" removes LoadFxProject's call to this
  // (5c25d3), the only one. Nothing in the language keeps a shrinking realloc
  // in place, and if the block moves, every blueprint, key table and emitter
  // particle the effects project loaded into the pool is freed memory the game
  // goes on using; so the whole pool is kept, at the cost of its unused part
  // (#6063: and it's where the particle blocks taken later come from)
}
