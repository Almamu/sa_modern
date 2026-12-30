#pragma once

#include "../Core/dma.h"

#include <vector>

// #6064: SIZE is the store's first block, PC's whole store. GetNextItem takes
// another block of SIZE when it's full, where PC's went on past its end, so
// the items already given out stay where they are; an item is found by its
// number (operator[], GetIndex). The blocks are kept for the store's next use
// after SetItemsUsed(0), as PC's array was
template <typename T, int SIZE> class CStore {
public:
  CStore() { m_nextItem = 0; }
  ~CStore() {
    for (T *pBlock : m_extraBlocks)
      delete[] pBlock;
  }
  void Init() { m_nextItem = 0; }
  T *GetNextItem() {
    if (m_nextItem >= GetCapacity())
      m_extraBlocks.push_back(new T[SIZE]);
    return &(*this)[m_nextItem++];
  }
  T &operator[](int32 i) {
    return i < SIZE ? m_storeArray[i] : m_extraBlocks[i / SIZE - 1][i % SIZE];
  }
  int32 GetItemsUsed() { return m_nextItem; }
  void SetItemsUsed(int32 num) { m_nextItem = num; }
  void ForAllItemsUsed(void (T::*func)());
  // new (#6064): the items it has room for now (its blocks'), and an item's
  // number (-1 for one not in the store)
  int32 GetCapacity() const { return SIZE * (1 + (int32)m_extraBlocks.size()); }
  int32 GetIndex(const T *pItem) const {
    if (pItem >= m_storeArray && pItem < m_storeArray + SIZE)
      return (int32)(pItem - m_storeArray);
    for (int32 b = 0; b < (int32)m_extraBlocks.size(); b++)
      if (pItem >= m_extraBlocks[b] && pItem < m_extraBlocks[b] + SIZE)
        return (b + 1) * SIZE + (int32)(pItem - m_extraBlocks[b]);
    return -1;
  }

private:
  int32 m_nextItem;
  T m_storeArray[SIZE];
  std::vector<T *> m_extraBlocks; // #6064: the blocks after the first
};

// Defined after the class, where libGTASA's DWARF has it (Store.h:68, declared
// at :50; every other member's body is in the class). cl 13 writes a class
// template's after-class members out after the in-class ones of every instance,
// and so does the original: ModelInfo.cpp's ten ForAllItemsUsed copies
// (4c6020-4c61d0) follow all ten stores' constructors, Init, GetNextItem and
// SetItemsUsed. It costs +3 symbol numbers in every reader: inside every
// count-fragile room but PedGroup.cpp's, which the declarations Events.h's
// queues give back pay for (#3750)
template <typename T, int SIZE>
inline void CStore<T, SIZE>::ForAllItemsUsed(void (T::*func)()) {
  for (int32 i = 0; i < m_nextItem; i++)
    ((*this)[i].*func)();
}
