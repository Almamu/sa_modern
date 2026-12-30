// CStore's blocks (Templates/Store.h, #6064): a store of SIZE takes every item
// past SIZE in blocks of SIZE, gives each item one place for its life (the
// model infos and 2d effects are pointed at), finds each by its number
// (operator[]) and its number by it (GetIndex), runs ForAllItemsUsed over all
// of them, and keeps its blocks for its next use after SetItemsUsed(0). Run by
// ctest.
#include "Templates/Store.h"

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
  int32 value;
  static int32 ms_numVisited;
  void Visit() { ms_numVisited++; }
};
int32 Item::ms_numVisited;

int main() {
  static CStore<Item, 7> store;
  Item *pItems[100];

  CHECK(store.GetCapacity() == 7);
  for (int32 i = 0; i < 100; i++) {
    pItems[i] = store.GetNextItem();
    pItems[i]->value = i * 3;
  }
  CHECK(store.GetItemsUsed() == 100);
  // 15 blocks of 7 hold 100
  CHECK(store.GetCapacity() == 105);

  for (int32 i = 0; i < 100; i++) {
    CHECK(&store[i] == pItems[i]);       // where it was given out
    CHECK(store[i].value == i * 3);      // with its value
    CHECK(store.GetIndex(pItems[i]) == i);
  }
  Item outside;
  CHECK(store.GetIndex(&outside) == -1);

  Item::ms_numVisited = 0;
  store.ForAllItemsUsed(&Item::Visit);
  CHECK(Item::ms_numVisited == 100);

  // used again: the same places, no new blocks
  store.SetItemsUsed(0);
  for (int32 i = 0; i < 100; i++)
    CHECK(store.GetNextItem() == pItems[i]);
  CHECK(store.GetCapacity() == 105);

  if (failures) {
    fprintf(stderr, "store: %d failures\n", failures);
    return 1;
  }
  printf("store: all passed\n");
  return 0;
}
