#pragma once

#include "../Core/dma.h"
#include <stddef.h>

// The members are declared in libGTASA's DWARF order (Pool.h:46-97), and only
// the bodies the DWARF has in the class are in it: GetStorageSize, GetSize,
// GetIsFree, GetReference, SetCanDealWithNoMemory, SetIsFree and SetReference.
// The others are defined after the class in the DWARF's order (107-424). cl 13
// writes a unit's class-template copies at its end in batches: the members
// whose body is in the class first, then those whose body is after it, each
// class by class and in declaration order, and the members first used by those
// bodies make the next batch. That's the original's order: Pools.obj has every
// pool's GetIsFree, SetIsFree and SetReference, then every Flush
// (54fa10-54ff10), and entryexits.obj GetSize, GetIsFree,
// SetCanDealWithNoMemory, GetJustIndex, GetSlot, then GetReference, SetIsFree,
// SetReference, Flush (43edc0-43eeb0) (#3750)
// A slot's flag byte: the top bit says it's free, the low seven count its
// reuses, and a handle (GetIndex) is the slot's index above that byte. Real
// names unknown: Android's Pool.h has the literals
#define POOL_FLAG_IS_FREE 0x80    // real name unknown
#define POOL_FLAG_IS_FREE_SHIFT 7 // real name unknown: the free bit's number
#define POOL_FLAG_REFERENCE_MASK 0x7f // real name unknown
#define POOL_INDEX_SHIFT                                                       \
  8 // real name unknown: a handle's slot index is above its flag byte
#define POOL_INDEX_FLAGS_MASK 0xff // real name unknown: a handle's flag byte

template <typename T, typename S> class CPool {
public:
  using ReturnType = T;
  using StorageType = uint8[sizeof(S)];

protected:
  StorageType *m_aStorage;
  uint8 *m_aFlags;
  int32 m_nSize;
  int32 m_nFreeIndex;
  bool m_bOwnsArrays;
  bool m_bDealWithNoMemory;
  // #6062: the slots a save can name, PC's own pool size (CPools::Initialise;
  // the whole pool otherwise). The ped, vehicle and object pools are bigger
  // than PC's, and a save holds their entities' handles (POOLS, SCRIPTS,
  // CARGENERATORS, RADAR: docs/saves.md), which PC's exe and older builds can
  // only read below PC's size. So what a save names takes these slots first
  // (NewInSavedRange, CPools::IsMakingSaved), and everything else the slots
  // above first (New), each with its own search place as PC's New has
  // (m_nFreeIndex above, m_nSavedFreeIndex here)
  int32 m_nSavedSize;
  int32 m_nSavedFreeIndex;

  // The slot at an index as the T it holds, and the index of the slot a T is
  // in. Not in the DWARF: real names unknown (were casts at each use, #6074)
  T *SlotPtr(int32 index) { return reinterpret_cast<T *>(&m_aStorage[index]); }
  int32 SlotIndex(const T *pT) const {
    return (int32)(reinterpret_cast<const StorageType *>(pT) - m_aStorage);
  }

public:
  CPool(const char *pName);
  CPool(int32 nSize, const char *pName);
  CPool(int32, ReturnType *, uint8 *, const char *);
  ~CPool();
  void SavePool();
  void LoadPool();
  static int32 GetStorageSize() { return sizeof(S); }
  int32 GetSize() { return m_nSize; }
  int32 GetFreeIndex();
  int32 GetNoOfUsedSpaces();
  // #6062: whether a slot below the saved size is free
  bool HasFreeSlotInSavedRange();
  // the DWARF records GetNoOfUsedSpaces inlined in it (CEscalator::Update)
  int32 GetNoOfFreeSpaces() { return m_nSize - GetNoOfUsedSpaces(); }
  void Init(int32 nSize, ReturnType *pPool, uint8 *pFlags);
  void Flush();
  void Empty();
  T *New();
  T *New(int32 index);
  // #6062: a slot below the saved size, or NULL when they're all taken
  T *NewInSavedRange();
  void SetSavedSize(int32 nSize) {
    m_nSavedSize = nSize < m_nSize ? nSize : m_nSize;
  }
  int32 GetSavedSize() { return m_nSavedSize; }
  void Delete(T *pT);
  T *GetAt(int32 index);
  void SetNotFreeAt(int32 index);
  int32 GetIndex(T *pT);
  int32 GetJustIndex(T *pT);
  int32 GetJustIndex_NoFreeAssert(T *pT);
  void SetFlagsValue(Int32, UInt8);
  void StoreInMem(UInt8 **, UInt8 **);
  void CopyBackFromMem(UInt8 **, UInt8 **);
  void RemoveTempMem(UInt8 **, UInt8 **);
  T *GetSlot(int32 index);
  // the original has mov al, [flags + index]; shr al, 7 in every pool
  bool GetIsFree(int32 index) {
    return m_aFlags[index] >> POOL_FLAG_IS_FREE_SHIFT;
  }
  int32 GetReference(int32 index) {
    return m_aFlags[index] & POOL_FLAG_REFERENCE_MASK;
  }
  UInt8 GetFlags(int32);
  bool IsValidPtr(T *pPtr);
  void SetCanDealWithNoMemory(bool b) { m_bDealWithNoMemory = b; }

protected:
  T *NewInRange(int32 first, int32 end, int32 &cursor);
  // the search place of the saved range's slots: its own when the pool has
  // slots above them, PC's one otherwise
  int32 &GetSavedFreeIndex() {
    return m_nSavedSize < m_nSize ? m_nSavedFreeIndex : m_nFreeIndex;
  }
  void SetIsFree(int32 index, bool bIsFree) {
    if (bIsFree)
      // the flags are cleared when allocated (the external ones by their owner)
      // NOLINTNEXTLINE(clang-analyzer-core.uninitialized.Assign)
      m_aFlags[index] |= POOL_FLAG_IS_FREE;
    else
      m_aFlags[index] &= ~POOL_FLAG_IS_FREE;
  }
  void SetReference(int32 index, int32 nReference) {
    m_aFlags[index] = (m_aFlags[index] & POOL_FLAG_IS_FREE) |
                      (nReference & POOL_FLAG_REFERENCE_MASK);
  }
};

template <typename T, typename S> inline CPool<T, S>::CPool(const char *pName) {
  m_aStorage = nullptr;
  m_aFlags = nullptr;
  m_nSize = 0;
  m_nFreeIndex = 0;
  m_nSavedSize = 0;
  m_nSavedFreeIndex = -1;
}

template <typename T, typename S>
inline CPool<T, S>::CPool(int32 nSize, const char *pName) {
  m_aStorage = new StorageType[nSize];
  m_aFlags = new uint8[nSize](); // (cleared: SetIsFree ORs a bit in)
  m_bOwnsArrays = true;
  m_nSize = nSize;
  m_nFreeIndex = -1;
  m_nSavedSize = nSize;
  m_nSavedFreeIndex = -1;
  for (int32 i = 0; i < nSize; i++) {
    SetIsFree(i, true);
    SetReference(i, 0);
  }
}

template <typename T, typename S> inline CPool<T, S>::~CPool() { Flush(); }

template <typename T, typename S>
inline int32 CPool<T, S>::GetNoOfUsedSpaces() {
  int32 nNoOfUsedSpaces = 0;
  for (int32 i = 0; i < m_nSize; i++) {
    if (!GetIsFree(i))
      nNoOfUsedSpaces++;
  }
  return nNoOfUsedSpaces;
}

template <typename T, typename S>
inline bool CPool<T, S>::HasFreeSlotInSavedRange() {
  for (int32 i = 0; i < m_nSavedSize; i++) {
    if (GetIsFree(i))
      return true;
  }
  return false;
}

template <typename T, typename S>
inline void CPool<T, S>::Init(int32 nSize, ReturnType *pPool, uint8 *pFlags) {
  m_aStorage = reinterpret_cast<StorageType *>(pPool);
  m_aFlags = pFlags;
  m_bOwnsArrays = false;
  m_nSize = nSize;
  m_nFreeIndex = -1;
  m_nSavedSize = nSize;
  m_nSavedFreeIndex = -1;
  for (int32 i = 0; i < nSize; i++) {
    SetIsFree(i, true);
    SetReference(i, 0);
  }
}

template <typename T, typename S> inline void CPool<T, S>::Flush() {
  if (m_nSize > 0) {
    if (m_bOwnsArrays) {
      delete[] m_aStorage;
      delete[] m_aFlags;
    }
    m_aStorage = nullptr;
    m_aFlags = nullptr;
    m_nSize = 0;
    m_nFreeIndex = 0;
  }
}

template <typename T, typename S> inline void CPool<T, S>::Empty() {
  for (Int32 C = 0; C < m_nSize; C++) {
    SetIsFree(C, true);
    SetReference(C, 0);
  }
}

// PC's New, in a range of the slots [first, end) with its own search place:
// the search goes on from the place, wraps once to the range's start, and
// gives NULL when every slot of the range is taken. With the whole pool and
// m_nFreeIndex it's PC's
template <typename T, typename S>
inline T *CPool<T, S>::NewInRange(int32 first, int32 end, int32 &cursor) {
  bool wrap = false;
  if (first >= end)
    return nullptr;
  if (cursor < first - 1 || cursor >= end)
    cursor = first - 1;
  do {
    if (++cursor == end) {
      cursor = first;
      if (wrap)
        return nullptr;
      wrap = true;
    }
  } while (!GetIsFree(cursor));
  SetIsFree(cursor, false);
  SetReference(cursor, GetReference(cursor) + 1);
  return SlotPtr(cursor);
}

// #6062: everything but what a save names takes the slots above the saved
// range first, then those in it; with no slots above them, PC's New
template <typename T, typename S> inline T *CPool<T, S>::New() {
  if (m_nSavedSize < m_nSize) {
    T *pT = NewInRange(m_nSavedSize, m_nSize, m_nFreeIndex);
    if (pT)
      return pT;
  }
  return NewInRange(0, m_nSavedSize, GetSavedFreeIndex());
}

template <typename T, typename S> inline T *CPool<T, S>::NewInSavedRange() {
  return NewInRange(0, m_nSavedSize, GetSavedFreeIndex());
}

template <typename T, typename S> inline T *CPool<T, S>::New(int32 index) {
  T *pT = SlotPtr(index >> POOL_INDEX_SHIFT);
  SetNotFreeAt(index);
  return pT;
}

template <typename T, typename S> inline void CPool<T, S>::Delete(T *pT) {
  int32 index = SlotIndex(pT);
  SetIsFree(index, true);
  // each range's search place, as PC's (#6062)
  int32 &cursor = index >= m_nSavedSize ? m_nFreeIndex : GetSavedFreeIndex();
  if (index < cursor)
    cursor = index;
}

// The original's GetSlot is an if/return (libGTASA's rows Pool.h:349 col 5 and
// 352, no inlined call in it), which CPedAttractorManager::RestoreStuffFromMem
// needs; the ternary's NULL was jump-threaded
template <typename T, typename S> inline T *CPool<T, S>::GetSlot(int32 index) {
  if (m_aFlags[index] & POOL_FLAG_IS_FREE)
    return nullptr;
  return SlotPtr(index);
}

// No test of the index for being negative, which Android's has:
// CPools::GetVehicle and CCarGenerator::Process go straight to the flags
template <typename T, typename S> inline T *CPool<T, S>::GetAt(int32 index) {
  // A memory-safety fix of PC's own code (#4427, found by the sanitizer run):
  // the scripts pass -1, their handle of no entity (a car or ped that was never
  // made or is gone; CUpsideDownCarCheck::UpdateTimers, the 400-499 commands),
  // and PC reads the byte before the flags' block. If that byte happens to be
  // 0xff (the allocator's, or whatever lies before the block), it returns the
  // slot before the storage as an entity, which the caller reads and writes.
  // Android tests for it, as here. #6062: and a slot past the pool, which
  // neither tests: a handle a bigger pool gave (an older save's variable, read
  // by a build with smaller pools) read past the flags' block
  if (index >= 0 && (index >> POOL_INDEX_SHIFT) < m_nSize &&
      m_aFlags[index >> POOL_INDEX_SHIFT] == (index & POOL_INDEX_FLAGS_MASK))
    return SlotPtr(index >> POOL_INDEX_SHIFT);
  return nullptr;
}

// the DWARF's SetNotFreeAt has no slot local, and a FreeIndexSet that nothing
// reads (always false)
template <typename T, typename S>
inline void CPool<T, S>::SetNotFreeAt(int32 index) {
  SetIsFree(index >> POOL_INDEX_SHIFT, false);
  SetReference(index >> POOL_INDEX_SHIFT, index & POOL_FLAG_REFERENCE_MASK);

  for (m_nFreeIndex = 0; !GetIsFree(m_nFreeIndex); m_nFreeIndex++)
    ;
}

// `+` where Android has `|`: every inlined copy of the vehicle pool's adds
// (`add eax, edx`), and CPools::GetVehicleRef matches with it. The out-of-line
// copy (424160) and CRemote's have the flags' address as [index + flags], which
// nothing here gives yet
template <typename T, typename S> inline int32 CPool<T, S>::GetIndex(T *pT) {
  int32 index = SlotIndex(pT);
  return (index << POOL_INDEX_SHIFT) + m_aFlags[index];
}

template <typename T, typename S>
inline int32 CPool<T, S>::GetJustIndex(T *pT) {
  int32 index = SlotIndex(pT);
  return index;
}

template <typename T, typename S>
inline int32 CPool<T, S>::GetJustIndex_NoFreeAssert(T *pT) {
  int32 index = SlotIndex(pT);
  return index;
}

// an if, where Android returns !GetIsFree(index): CPool<CBuilding>'s copy
// (404050) is shr al, 7; not al; and al, 1, which only this gives (the ! folds
// into (~flags) >> 7), and IsBuildingPointerValid's test is then a js on the
// flags
template <typename T, typename S> inline bool CPool<T, S>::IsValidPtr(T *pPtr) {
  int32 index = SlotIndex(pPtr);
  if (index < 0 || index >= m_nSize)
    return false;
  if (GetIsFree(index))
    return false;
  return true;
}
