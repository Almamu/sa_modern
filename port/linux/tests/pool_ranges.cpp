// CPool's two ranges (Pool.h, #6062): a pool with no saved size of its own
// hands out its slots as PC's New did, slot for slot; a pool bigger than its
// saved range gives New's slots above that range first and NewInSavedRange's
// only within it, each range searched on from its own place; Delete and New
// at an index keep both working; and GetAt takes no handle past the pool. Run
// by ctest.
#include "Templates/Pool.h"

#include <stdio.h>
#include <vector>

struct CThing {
  int32 value;
};

using CThingPool = CPool<CThing, CThing>;

static int failures;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);          \
      failures++;                                                              \
    }                                                                          \
  } while (0)

// PC's New and Delete, as the original has them, over flags alone
struct PcPool {
  std::vector<uint8> flags;
  int32 freeIndex = -1;
  explicit PcPool(int32 size) : flags(size, POOL_FLAG_IS_FREE) {}
  int32 New() {
    bool wrap = false;
    int32 size = (int32)flags.size();
    do {
      if (++freeIndex == size) {
        freeIndex = 0;
        if (wrap)
          return -1;
        wrap = true;
      }
    } while (!(flags[freeIndex] & POOL_FLAG_IS_FREE));
    flags[freeIndex] =
        (uint8)((flags[freeIndex] + 1) & POOL_FLAG_REFERENCE_MASK);
    return freeIndex;
  }
  void Delete(int32 index) {
    flags[index] |= POOL_FLAG_IS_FREE;
    if (index < freeIndex)
      freeIndex = index;
  }
};

static uint32 seed = 6062;
static uint32 Random() {
  seed = seed * 1664525u + 1013904223u;
  return seed >> 8;
}

static int32 IndexOf(CThingPool &pool, CThing *pThing) {
  return pThing ? pool.GetJustIndex(pThing) : -1;
}

// with no saved range of its own, New is PC's, slot for slot
static void CheckPcOrder() {
  CThingPool pool(140, "Peds");
  PcPool pc(140);
  std::vector<CThing *> live;
  for (int step = 0; step < 20000; step++) {
    if (live.empty() || Random() % 3 != 0) {
      CThing *pThing = pool.New();
      int32 expected = pc.New();
      CHECK(IndexOf(pool, pThing) == expected);
      if (pThing)
        live.push_back(pThing);
    } else {
      size_t which = Random() % live.size();
      int32 index = pool.GetJustIndex(live[which]);
      pool.Delete(live[which]);
      pc.Delete(index);
      live.erase(live.begin() + which);
    }
  }
}

static void CheckRanges() {
  CThingPool pool(255, "Peds");
  pool.SetSavedSize(140);
  CHECK(pool.GetSize() == 255);
  CHECK(pool.GetSavedSize() == 140);

  // New: above the saved range first, from its start
  CThing *pFirst = pool.New();
  CHECK(IndexOf(pool, pFirst) == 140);
  // NewInSavedRange: within it, from its start
  CThing *pScript = pool.NewInSavedRange();
  CHECK(IndexOf(pool, pScript) == 0);

  // fill the slots above: New then goes on into the saved range
  std::vector<CThing *> above;
  for (int32 i = 141; i < 255; i++) {
    CThing *pThing = pool.New();
    CHECK(IndexOf(pool, pThing) == i);
    above.push_back(pThing);
  }
  CThing *pSpill = pool.New();
  int32 spill = IndexOf(pool, pSpill);
  CHECK(spill > 0 && spill < 140);

  // a slot freed above is New's again, not the saved range's
  pool.Delete(above[10]);
  CThing *pAgain = pool.New();
  CHECK(IndexOf(pool, pAgain) == 151);
  CHECK(pool.GetReference(151) == 2);

  // NewInSavedRange never leaves the saved range: full, it's NULL
  int32 made = 0;
  while (CThing *pThing = pool.NewInSavedRange()) {
    CHECK(IndexOf(pool, pThing) < 140);
    made++;
  }
  CHECK(made == 140 - 2);
  CHECK(!pool.HasFreeSlotInSavedRange());
  CHECK(pool.New() == nullptr);

  // a freed saved slot is NewInSavedRange's again
  pool.Delete(pScript);
  CHECK(pool.HasFreeSlotInSavedRange());
  CHECK(IndexOf(pool, pool.NewInSavedRange()) == 0);

  // New at an index (a save's slot) takes that slot, and both go on
  pool.Delete(pFirst);
  pool.Delete(pSpill);
  int32 handle = (140 << POOL_INDEX_SHIFT) | 5;
  CThing *pLoaded = pool.New(handle);
  CHECK(IndexOf(pool, pLoaded) == 140);
  CHECK(pool.GetIndex(pLoaded) == handle);
  CHECK(pool.GetAt(handle) == pLoaded);
  CHECK(IndexOf(pool, pool.NewInSavedRange()) == spill);
  CHECK(pool.New() == nullptr);

  // a handle past the pool (a bigger pool's, read by a smaller one) is none,
  // and so is -1, the scripts' handle of no entity
  CHECK(pool.GetAt(255 << POOL_INDEX_SHIFT) == nullptr);
  CHECK(pool.GetAt(0x7fffff00) == nullptr);
  CHECK(pool.GetAt(-1) == nullptr);

  // the saved size never goes past the pool
  CThingPool small(110, "Vehicles");
  small.SetSavedSize(200);
  CHECK(small.GetSavedSize() == 110);
}

int main() {
  CheckPcOrder();
  CheckRanges();
  if (failures) {
    fprintf(stderr, "pool_ranges: %d failures\n", failures);
    return 1;
  }
  printf("pool_ranges: ok\n");
  return 0;
}
