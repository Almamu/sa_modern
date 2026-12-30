#pragma once

#include "../Core/dma.h"

class ListItem_c {
  ListItem_c *m_prev;
  ListItem_c *m_next;

public:
  ListItem_c();
  ~ListItem_c();

  // List_c's inline accessors read m_next
  friend class List_c;
};

class List_c {
  ListItem_c *m_head;
  ListItem_c *m_tail;
  int32 m_numItems;

public:
  List_c();
  ~List_c();
  int32 AddItem(ListItem_c *item);
  int32 RemoveItem(ListItem_c *item);
  ListItem_c *RemoveHead();
  int32 RemoveAll();
  int32 GetNumItems();
  ListItem_c *GetHead() { return m_head; }
  ListItem_c *GetNext(ListItem_c *item) { return item->m_next; }
  int32 AppendItem(ListItem_c *item);
  int32 InsertAfterItem(ListItem_c *item, ListItem_c *here);
  int32 InsertBeforeItem(ListItem_c *item, ListItem_c *here);
  ListItem_c *RemoveTail();
  ListItem_c *GetTail();
  ListItem_c *GetPrev(ListItem_c *item);
  ListItem_c *GetItemOffset(bool8 head, int32 offset);
};

// A List_c of one kind of item, T, which derives from ListItem_c: the same
// list (no member of its own), with its items handed out as the T they are.
// Not in the DWARF: real name unknown, named after List_c (was a cast of each
// item at its use, #6074)
template <class T> class TList_c : public List_c {
public:
  T *GetHead() { return static_cast<T *>(List_c::GetHead()); }
  T *GetNext(ListItem_c *item) {
    return static_cast<T *>(List_c::GetNext(item));
  }
  T *GetTail() { return static_cast<T *>(List_c::GetTail()); }
  T *GetPrev(ListItem_c *item) {
    return static_cast<T *>(List_c::GetPrev(item));
  }
  T *RemoveHead() { return static_cast<T *>(List_c::RemoveHead()); }
  T *RemoveTail() { return static_cast<T *>(List_c::RemoveTail()); }
  T *GetItemOffset(bool8 head, int32 offset) {
    return static_cast<T *>(List_c::GetItemOffset(head, offset));
  }
};
