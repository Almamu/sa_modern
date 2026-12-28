// From the DWARF; the inline bodies are from their users in
// EmuImmRendering.cpp.
#pragma once

#include "../rq/RQEnums.h"
#include <stdlib.h>
#include <string.h>

// a growing buffer of vertex attribute values; num and the sizes are in bytes
struct EmuTypeBuffer {
  char *data;
  int allocated;
  int num;
  int elementsPerType;
  int typeSize;
  RQVertexAttributeFormat type;
  void Reset() {
    num = 0;
    typeSize = 0;
    type = VAF_Float;
  }
  void Clear() {
    Reset();
    if (data) {
      free(data);
      data = nullptr;
    }
  }
  int GetNum() const { return typeSize ? num / typeSize : 0; }
  RQVertexAttributeFormat GetType() const { return type; }
  int GetTypeSize() const { return typeSize; }
  bool ShouldNormalize() const { return type == VAF_Byte || type == VAF_UByte; }
  void *GetData() const { return data; }
  int GetSize() const { return num; }
  int GetValuesPerConstant() const { return elementsPerType; }
  char *Increment() {
    int newNum = num + typeSize;
    if (allocated < newNum) {
      allocated = newNum * 3 / 2;
      char *newAlloc = (char *)malloc(allocated);
      if (data) {
        memcpy(newAlloc, data, num);
        free(data);
      }
      data = newAlloc;
    }
    char *ret = data + num;
    num = newNum;
    return ret;
  }
  // PC (perf1): room for count more values of N Ts at once, as count calls of
  // AddN would make it (the type taken from the first, the same growth when
  // it's short), returned for the caller to fill: an Im3D draw's vertices go
  // in with one call per array instead of one per vertex
  template <typename T, RQVertexAttributeFormat F, int N>
  T *Reserve(int count) {
    if (typeSize == 0) {
      typeSize = sizeof(T) * N;
      type = F;
      elementsPerType = N;
    }
    int newNum = num + typeSize * count;
    if (allocated < newNum) {
      allocated = newNum * 3 / 2;
      char *newAlloc = (char *)malloc(allocated);
      if (data) {
        memcpy(newAlloc, data, num);
        free(data);
      }
      data = newAlloc;
    }
    T *ret = (T *)(data + num);
    num = newNum;
    return ret;
  }
  template <typename T, RQVertexAttributeFormat F> void Add1(T x) {
    if (typeSize == 0) {
      typeSize = sizeof(T);
      type = F;
      elementsPerType = 1;
    }
    T *ptr = (T *)Increment();
    ptr[0] = x;
  }
  template <typename T, RQVertexAttributeFormat F> void Add2(T x, T y) {
    if (typeSize == 0) {
      typeSize = sizeof(T) * 2;
      type = F;
      elementsPerType = 2;
    }
    T *ptr = (T *)Increment();
    ptr[0] = x;
    ptr[1] = y;
  }
  template <typename T, RQVertexAttributeFormat F> void Add3(T x, T y, T z) {
    if (typeSize == 0) {
      typeSize = sizeof(T) * 3;
      type = F;
      elementsPerType = 3;
    }
    T *ptr = (T *)Increment();
    ptr[0] = x;
    ptr[1] = y;
    ptr[2] = z;
  }
  template <typename T, RQVertexAttributeFormat F>
  void Add4(T x, T y, T z, T w) {
    if (typeSize == 0) {
      typeSize = sizeof(T) * 4;
      type = F;
      elementsPerType = 4;
    }
    T *ptr = (T *)Increment();
    ptr[0] = x;
    ptr[1] = y;
    ptr[2] = z;
    ptr[3] = w;
  }
};
