// The effects' memory pool's chunks (Effects/fxMem.cpp as it is, #6063): what
// fits is given out from the first chunk, aligned; a request that doesn't fit
// gets a new chunk (of FX_MEM_CHUNK_SIZE, or its own size if that's more)
// where PC gave out memory past the pool's end; nothing given out moves or
// overlaps; the used and size counts (the performance overlay's) take in every
// chunk; and Reset goes back to the first chunk with the others freed. The
// game's allocator and log are stood in for. Run by ctest.
#include "Effects/fxMem.h"
#include "RwStuff/MemoryMgr.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
static int numAllocated;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);          \
      failures++;                                                              \
    }                                                                          \
  } while (0)

void *CMemoryMgr::Malloc(size_t size, uint32) {
  numAllocated++;
  return malloc(size);
}
void CMemoryMgr::Free(void *pMem) {
  numAllocated--;
  free(pMem);
}
extern "C" void PortLogInfo(const char *, ...) {}
extern "C" void PortLogError(const char *, ...) {}

int main() {
  FxMemoryPool_c pool;
  CHECK(pool.Init());
  CHECK(pool.GetUsed() == 0);
  CHECK(pool.GetSize() == FX_MEM_POOL_SIZE);

  // the first chunk, filled with blocks that each keep their bytes
  const int32 numBlocks = 64;
  uint8 *pBlocks[numBlocks * 2];
  const uint32 blockSize = FX_MEM_POOL_SIZE / numBlocks - 3; // misaligned
  for (int32 i = 0; i < numBlocks; i++) {
    pBlocks[i] = pool.GetMem(blockSize, FX_MEM_ALIGN);
    CHECK(((uintptr_t)pBlocks[i] % FX_MEM_ALIGN) == 0);
    memset(pBlocks[i], i, blockSize);
  }
  CHECK(numAllocated == 1);
  // more than the first chunk holds: new chunks, none overlapping
  for (int32 i = numBlocks; i < numBlocks * 2; i++) {
    pBlocks[i] = pool.GetMem(blockSize, FX_MEM_ALIGN);
    CHECK(pBlocks[i] != nullptr);
    memset(pBlocks[i], i, blockSize);
  }
  CHECK(numAllocated > 1);
  for (int32 i = 0; i < numBlocks * 2; i++)
    for (uint32 b = 0; b < blockSize; b += 997)
      CHECK(pBlocks[i][b] == (uint8)i);
  // a request bigger than a chunk gets one of its own size
  uint8 *pBig = pool.GetMem(3 * FX_MEM_CHUNK_SIZE, FX_MEM_ALIGN);
  CHECK(pBig != nullptr);
  memset(pBig, 0xab, 3 * FX_MEM_CHUNK_SIZE);
  CHECK(pool.GetUsed() >= (uint32)(numBlocks * 2) * blockSize +
                              3 * FX_MEM_CHUNK_SIZE);
  CHECK(pool.GetSize() >= pool.GetUsed());
  CHECK(pool.GetSize() >= FX_MEM_POOL_SIZE + 4 * FX_MEM_CHUNK_SIZE);

  // the effects project unloaded: back to the first chunk
  pool.Reset();
  CHECK(numAllocated == 1);
  CHECK(pool.GetUsed() == 0);
  CHECK(pool.GetSize() == FX_MEM_POOL_SIZE);
  CHECK(pool.GetMem(16, FX_MEM_ALIGN) == pBlocks[0]);

  pool.Exit();
  CHECK(numAllocated == 0);

  if (failures) {
    fprintf(stderr, "fx_mem: %d failures\n", failures);
    return 1;
  }
  printf("fx_mem: all passed\n");
  return 0;
}
