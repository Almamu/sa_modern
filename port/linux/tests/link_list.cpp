// CLinkList's growth (Templates/LinkList.h, #6063): a list made with
// Init(size, growBy) takes every insert past its first size (Insert,
// InsertSorted and InsertBefore), keeps its order and its links where they
// are, counts its links in use and free (the performance overlay's
// GetNumUsed and GetNumFree), and gives the links back on Clear for the next
// frame's inserts; a list made with Init(size) fails at its size, as PC's
// did. Run by ctest.
#include "Templates/LinkList.h"

#include <stdio.h>

static int failures;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);          \
      failures++;                                                              \
    }                                                                          \
  } while (0)

struct Item {
  float dist;
  bool operator>=(const Item &other) const { return dist >= other.dist; }
};

// the list's distances from the first link to the last, in order
static bool IsSorted(CLinkList<Item> &list) {
  float last = -1.0f;
  for (CLink<Item> *pLink = list.GetFirst()->GetNext();
       pLink != list.GetLast(); pLink = pLink->GetNext()) {
    if (pLink->item.dist < last)
      return false;
    last = pLink->item.dist;
  }
  return true;
}

int main() {
  // PC's: a list of 20 takes 20 and no more
  {
    CLinkList<Item> list;
    list.Init(20);
    int32 taken = 0;
    for (int32 i = 0; i < 50; i++)
      if (list.InsertSorted(Item{(float)((i * 37) % 50)}))
        taken++;
    CHECK(taken == 20);
    CHECK(list.GetNumUsed() == 20);
    CHECK(list.GetNumFree() == 0);
    CHECK(IsSorted(list));
    list.Shutdown();
  }

  // growing: 20 at first, 20 more each time it's full, for every insert
  {
    CLinkList<Item> list;
    list.Init(20, 20);
    CLink<Item> *pFirstTaken = list.InsertSorted(Item{1000.0f});
    CHECK(pFirstTaken != nullptr);
    for (int32 frame = 0; frame < 3; frame++) {
      int32 taken = 0;
      for (int32 i = 0; i < 500; i++) {
        Item item{(float)((i * 37) % 500)};
        CLink<Item> *pLink = (i % 3 == 0)   ? list.InsertSorted(item)
                             : (i % 3 == 1) ? list.Insert(item)
                                            : list.InsertBefore(
                                                  list.GetLast(), item);
        if (pLink)
          taken++;
      }
      CHECK(taken == 500);
      CHECK(list.GetNumUsed() == 501);
      // the blocks of 20 that hold 501 links, and no more: 26 of them
      CHECK(list.GetNumUsed() + list.GetNumFree() == 520);
      // the first link is where it was, with its item
      CHECK(pFirstTaken->item.dist == 1000.0f);
      // the next frame's: all but the first given back, the blocks kept
      for (CLink<Item> *pLink = list.GetFirst()->GetNext();
           pLink != list.GetLast();) {
        CLink<Item> *pNext = pLink->GetNext();
        if (pLink != pFirstTaken)
          list.Remove(pLink);
        pLink = pNext;
      }
      CHECK(list.GetNumUsed() == 1);
      CHECK(list.GetNumFree() == 519);
    }
    list.Clear();
    CHECK(list.GetNumUsed() == 0);
    CHECK(list.GetNumFree() == 520);

    // sorted inserts past the first size stay in order
    for (int32 i = 0; i < 300; i++)
      CHECK(list.InsertSorted(Item{(float)((i * 101) % 300)}) != nullptr);
    CHECK(IsSorted(list));
    list.Shutdown();

    // made again, it starts at its first size
    list.Init(20, 20);
    CHECK(list.GetNumFree() == 20);
    list.Shutdown();
  }

  if (failures) {
    fprintf(stderr, "link_list: %d failures\n", failures);
    return 1;
  }
  printf("link_list: all passed\n");
  return 0;
}
