#pragma once

#include "dma.h"

// CReferences::aRefs, the references to entities the game can hold at once:
// PC's count, which CReferences::Init scales with the ped pool (#6202).
// Real name unknown: Android has the literal
#define NUM_REFERENCES 3000 // real name unknown

class CReference {
public:
  CReference *pNext;
  void **ppReferenceAddress;
};

class CReferences {
public:
  static CReference *pEmptyList;
  static CReference *aRefs; // nNumRefs of them, CReferences::Init's
  static int32 nNumRefs;
  static Int32 ListSize(CReference *pListHead);
  static void Init();
  static void RemoveReferencesToPlayer();
  static void PruneAllReferencesInWorld();
};
