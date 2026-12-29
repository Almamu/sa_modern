#include "../rq/RQBuffer.h"
#include "../rq/RQEnums.h"
#include "../rq/RQMatrix.h"
#include "emuinternal.h"
#include "emushader.h"
#include "stubbedgl.h"
#include <stdlib.h>
#include <string.h>

#define GL_UNSIGNED_INT 0x1405
#define GL_LINE_LOOP 0x0002
#define GL_QUADS 0x0007

// defined in rq/RQDraw.cpp (no header of its own is known)
void RQDrawIndexed(RQShader *withShader, RQDrawMode mode, unsigned int count,
                   void *indexOffset);
void RQDrawNonIndexed(RQShader *withShader, RQDrawMode mode,
                      unsigned int offset, unsigned int count);
// perf1 (#6005): rq/RQDraw.cpp's instancing
void RQInstanceData(const float *matrices, unsigned int count);
void RQDrawIndexedInstanced(RQShader *withShader, RQDrawMode mode,
                            unsigned int count, void *indexOffset);

struct ArrayState;

// GPU buffers created 16 at a time and handed out one vertex and one index
// buffer per SharedGPUResource; all 16 are deleted once every handed-out one is
// released
struct PreallocatedBuffers {
  RQIndexBuffer *indexBuffers[16];
  RQVertexBuffer *vertexBuffers[16];
  int curVHandout;
  int curIHandout;
  int numDeallocated;

  PreallocatedBuffers() {
    for (unsigned int i = 0; i < 16; i++) {
      indexBuffers[i] = RQIndexBuffer::Create(IBF_16bit, nullptr, 0);
      vertexBuffers[i] = RQVertexBuffer::Create(nullptr, 0);
    }
    curVHandout = 0;
    curIHandout = 0;
    numDeallocated = 0;
  }

  RQVertexBuffer *VAllocate() { return vertexBuffers[curVHandout++]; }

  RQIndexBuffer *IAllocate() { return indexBuffers[curIHandout++]; }

  bool Full() { return curVHandout == 16 || curIHandout == 16; }

  bool Deallocate() {
    numDeallocated++;
    if (numDeallocated == curVHandout) {
      for (unsigned int i = 0; i < 16; i++) {
        if (indexBuffers[i]) {
          RQIndexBuffer::Delete(indexBuffers[i]);
          indexBuffers[i] = nullptr;
        }
        if (vertexBuffers[i]) {
          RQVertexBuffer::Delete(vertexBuffers[i]);
          vertexBuffers[i] = nullptr;
        }
      }
      return true;
    }
    return false;
  }

  bool ForceDeallocate(RQIndexBuffer *iBuffer, RQVertexBuffer *vBuffer) {
    if (Deallocate())
      return true;
    for (unsigned int i = 0; i < 16; i++) {
      if (indexBuffers[i] == iBuffer) {
        RQIndexBuffer::Delete(iBuffer);
        indexBuffers[i] = nullptr;
      }
      if (vertexBuffers[i] == vBuffer) {
        RQVertexBuffer::Delete(vBuffer);
        vertexBuffers[i] = nullptr;
      }
    }
    return false;
  }
};

PreallocatedBuffers *curPreallocSource;

// One vertex and one index buffer that several stored arrays share (while
// emu_ArraysShareResource is on): the arrays are chained from firstArray until
// Construct uploads them all, each at its own offset
struct SharedGPUResource {
  int referenceCount;
  PreallocatedBuffers *bufferSource;
  RQVertexBuffer *vertexGPU;
  RQIndexBuffer *indexGPU;
  ArrayState *firstArray;

  SharedGPUResource() {
    if (!curPreallocSource)
      curPreallocSource = new PreallocatedBuffers();
    bufferSource = curPreallocSource;
    vertexGPU = bufferSource->VAllocate();
    indexGPU = bufferSource->IAllocate();
    if (bufferSource->Full())
      curPreallocSource = nullptr;
  }

  void DecRefCount() {
    referenceCount--;
    if (referenceCount == 0) {
      bool result = bufferSource->ForceDeallocate(indexGPU, vertexGPU);
      if (result) {
        delete bufferSource;
        if (bufferSource == curPreallocSource)
          curPreallocSource = nullptr;
      }
      delete this;
    }
  }

  void Construct();
  int GetCurrentSize();
};

SharedGPUResource *curGPUResource;

struct ArrayState {
  void *indexPtr;
  GLenum indexType;
  GLuint indexCount;
  GLuint indexSize;
  void *vertexPtr;
  GLuint vertexBuffSize;
  GLuint vertexCount;
  GLuint vertexStride;
  GLboolean isCopy;
  SharedGPUResource *GPUresource;
  ArrayState *nextGPUArray;
  u_native indexGPUOffset;
  RQVertexBufferDescription desc;
  RQVertexState *state;

  ArrayState() { Reset(); }
  ~ArrayState();
  ArrayState(const ArrayState &other, GLboolean isCPU, GLboolean claimCPUPtr);
  void Reset() { memset((void *)this, 0, sizeof(ArrayState)); }
  bool SetupVertexState(ArrayState *indexRef, bool separateIndices);
  void SetupDrawState(bool instanced = false);
  void Draw(GLenum mode, bool stored = false);
  void DrawWithIndex(ArrayState *indexRef, GLenum mode, GLuint indexOffset,
                     GLuint withIndexCount);
  void DrawIndexed(GLenum mode, GLuint count, u_native offset, bool instanced);
  void DrawEachInstance(GLenum mode);
};

ArrayState staticState;

RQDrawMode GLDrawModeToRQ(GLenum mode) {
  switch (mode) {
  case GL_LINES:
    return RDM_Lines;
  case GL_LINE_STRIP:
    return RDM_LineStrip;
  case GL_TRIANGLE_STRIP:
    return RDM_TriStrip;
  case GL_TRIANGLE_FAN:
    return RDM_TriFan;
  case GL_QUADS:
    return RDM_Quads;
  }
  return RDM_Tris;
}

void emu_ArraysProcessQueue(GLboolean flush) {}

int SharedGPUResource::GetCurrentSize() {
  int totalVertexDataSize = 0;
  int totalIndexCount = 0;
  ArrayState *curArray = firstArray;
  while (curArray) {
    totalVertexDataSize += (curArray->vertexBuffSize + 15) & ~15;
    totalIndexCount += curArray->indexCount;
    curArray = curArray->nextGPUArray;
  }
  return totalVertexDataSize + totalIndexCount * sizeof(GLushort);
}

void SharedGPUResource::Construct() {
  ArrayState *baseArray = firstArray;
  ArrayState *curArray = baseArray;

  int totalVertexDataSize = 0;
  int totalIndexCount = 0;
  while (curArray) {
    totalVertexDataSize += (curArray->vertexBuffSize + 15) & ~15;
    totalIndexCount += curArray->indexCount;
    curArray = curArray->nextGPUArray;
  }

  // each array's vertices 16-byte aligned, the index count rounded up to an
  // even one; filled from the end
  char *vertexToCreate = (char *)malloc(totalVertexDataSize);
  GLushort *indexToCreate =
      (GLushort *)malloc((totalIndexCount + (totalIndexCount & 1)) * 2);

  int curVertexSize = totalVertexDataSize;
  int curIndexSize = totalIndexCount;
  curArray = baseArray;
  while (curArray) {
    curIndexSize -= curArray->indexCount;

    if (curArray->vertexCount) {
      curVertexSize -= (curArray->vertexBuffSize + 15) & ~15;
      memcpy(vertexToCreate + curVertexSize, curArray->vertexPtr,
             curArray->vertexBuffSize);

      for (unsigned int i = 0; i < VAT_MAX; i++)
        curArray->desc.attributes[i].offset += curVertexSize;
    }

    if (curArray->indexPtr) {
      memcpy(indexToCreate + curIndexSize, curArray->indexPtr,
             curArray->indexCount * 2);
      curArray->indexGPUOffset = curIndexSize * 2;
    }

    if (curArray->desc.attributes[VAT_Position].stride == 0) {
      for (int i = 0; i < VAT_MAX; i++)
        curArray->desc.attributes[i].stride = curArray->vertexStride;
    }

    curArray->GPUresource = this;

    if (curArray->isCopy) {
      if (curArray->indexPtr) {
        free(curArray->indexPtr);
        curArray->indexPtr = nullptr;
      }
      if (curArray->vertexPtr) {
        free(curArray->vertexPtr);
        curArray->vertexPtr = nullptr;
      }
    }

    curArray = curArray->nextGPUArray;
  }

  indexGPU->Update(indexToCreate, totalIndexCount * sizeof(GLushort));
  vertexGPU->Update(vertexToCreate, totalVertexDataSize);

  free(vertexToCreate);
  free(indexToCreate);

  firstArray = nullptr;
}

void emu_ArraysReset() { staticState.Reset(); }

void emu_ArraysIndices(GLvoid *indexData, GLenum type, GLuint count) {
  staticState.indexPtr = indexData;
  staticState.indexType = type;
  staticState.indexCount = count;
  switch (type) {
  case GL_UNSIGNED_SHORT:
    staticState.indexSize = count * 2;
    break;
  case GL_UNSIGNED_INT:
    staticState.indexSize = count * 4;
    break;
  case GL_UNSIGNED_BYTE:
    staticState.indexSize = count;
    break;
  }
}

void emu_ArraysVertex(GLvoid *vertexData, GLuint bufferSize, GLuint vertexCount,
                      GLuint vertexStride) {
  // a stored array being edited (emu_ArraysLock copied it here) gets the new
  // vertices in its own copy
  if (staticState.isCopy)
    memcpy(staticState.vertexPtr, vertexData, bufferSize);
  else {
    staticState.vertexPtr = vertexData;
    staticState.vertexBuffSize = bufferSize;
    staticState.vertexCount = vertexCount;
    staticState.vertexStride = vertexStride;
  }
}

void emu_ArraysVertexAttrib(GLuint attributeIndex, GLint numComponents,
                            GLenum type, GLboolean normalize, GLsizei offset) {
  // One SetAttribute call (inlined at line 374), its arguments a line each
  // (GLTypeToRQ at 376, normalize at 377)
  staticState.desc.SetAttribute((RQVertexAttributeType)attributeIndex,
                                numComponents, GLTypeToRQ(type), normalize, 0,
                                offset);
}

u_native emu_ArraysStore(GLboolean cpuSide, GLboolean claimCPUPtr) {
  ArrayState *newState = new ArrayState(staticState, cpuSide, claimCPUPtr);
  return (u_native)newState;
}

// PC: matfx's second texture coordinates (plugin/matfx/mbr/effectPipesMBR.cpp):
// an attribute added to an array already stored, with its stride
// (emu_ArraysVertexAttrib's 0 is filled in only at the array's first draw)
void emu_ArraysStoredAttrib(u_native arrayRef, GLuint attributeIndex,
                            GLint numComponents, GLenum type,
                            GLboolean normalize, GLsizei offset) {
  ArrayState *array = (ArrayState *)arrayRef;
  array->desc.SetAttribute((RQVertexAttributeType)attributeIndex, numComponents,
                           GLTypeToRQ(type), normalize, array->vertexStride,
                           offset);
}

void *emu_ArraysLock(u_native arrayRef) {
  memcpy((void *)&staticState, (void *)arrayRef, sizeof(ArrayState));
  return staticState.vertexPtr;
}

void emu_ArraysUnlock(u_native arrayRef) {
  // ArrayState is plain data (its destructor only frees what it points to),
  // copied whole as Android does
  // NOLINTNEXTLINE(bugprone-undefined-memory-manipulation)
  memcpy((void *)arrayRef, &staticState, sizeof(ArrayState));
}

void emu_ArraysDrawStored(u_native arrayRef, GLenum mode) {
  ((ArrayState *)arrayRef)->Draw(mode, true);
}

void emu_ArraysDrawStoredSeparate(u_native indexRef, u_native vertexRef,
                                  GLenum mode, GLuint indexOffset,
                                  GLuint indexCount) {
  ArrayState *indexArray = (ArrayState *)indexRef;
  ArrayState *vertexArray = (ArrayState *)vertexRef;
  vertexArray->DrawWithIndex(indexArray, mode, indexOffset, indexCount);
}

void emu_ArraysDrawCurrent(GLenum mode) { staticState.Draw(mode); }

void emu_ArraysDelete(u_native arrayRef) { delete (ArrayState *)arrayRef; }

u_native emu_ArraysGetID(u_native vertexRef) {
  return (u_native)((ArrayState *)vertexRef)->GPUresource;
}

GLboolean useGPUForArrays;

void emu_ArraysSetUseGPU(GLboolean with) { useGPUForArrays = with; }

GLboolean sharingGPUResource;

void emu_ArraysShareResource(GLboolean start) {
  sharingGPUResource = start;
  if (!start && curGPUResource && curGPUResource->firstArray &&
      curGPUResource->GetCurrentSize() > 0x4000) // 16 KB
  {
    curGPUResource->Construct();
    curGPUResource = nullptr;
  }
}

GLboolean emu_ArraysGetShareResource() { return sharingGPUResource; }

ArrayState::ArrayState(const ArrayState &other, GLboolean isCPU,
                       GLboolean claimCPUPtr) {
  // ArrayState is plain data (its destructor only frees what it points to),
  // copied whole as Android does
  // NOLINTNEXTLINE(bugprone-undefined-memory-manipulation)
  memcpy((void *)this, &other, sizeof(ArrayState));

  isCopy = true;
  GPUresource = nullptr;
  nextGPUArray = nullptr;
  state = nullptr;

  if (indexPtr) {
    if (indexType == GL_UNSIGNED_INT) {
      unsigned int *oldPtr = (unsigned int *)indexPtr;
      unsigned short *newPtr = (unsigned short *)malloc(indexCount * 2);
      for (unsigned int i = 0; i < indexCount; i++)
        newPtr[i] = oldPtr[i];

      indexPtr = newPtr;
      indexSize = indexCount * 2;
    } else {
      void *newPtr = malloc(indexSize);
      memcpy(newPtr, indexPtr, indexSize);
      indexPtr = newPtr;
    }
  }

  if (!claimCPUPtr && vertexPtr) {
    void *newPtr = malloc(vertexBuffSize);
    memcpy(newPtr, vertexPtr, vertexBuffSize);
    vertexPtr = newPtr;
  }

  if (!isCPU) {
    if (sharingGPUResource) {
      if (!curGPUResource) {
        curGPUResource = new SharedGPUResource();
        curGPUResource->firstArray = this;
        curGPUResource->referenceCount = 1;
      } else {
        nextGPUArray = curGPUResource->firstArray;
        curGPUResource->firstArray = this;
        curGPUResource->referenceCount++;
      }
    } else {
      if (curGPUResource) {
        curGPUResource->Construct();
        curGPUResource = nullptr;
      }

      curGPUResource = new SharedGPUResource();
      curGPUResource->firstArray = this;
      curGPUResource->referenceCount = 1;
      curGPUResource->Construct();
      curGPUResource = nullptr;
    }
  }
}

ArrayState::~ArrayState() {
  if (isCopy) {
    if (indexPtr) {
      free(indexPtr);
      indexPtr = nullptr;
    }
    if (vertexPtr) {
      free(vertexPtr);
      vertexPtr = nullptr;
    }
    if (GPUresource) {
      GPUresource->DecRefCount();
      GPUresource = nullptr;
    }
    if (state)
      RQVertexState::Delete(state);
    if (curGPUResource) {
      // curArray is declared first (lines 632, 633)
      ArrayState *curArray = curGPUResource->firstArray;
      ArrayState *lastArray = nullptr;
      while (curArray && curArray != this) {
        lastArray = curArray;
        curArray = curArray->nextGPUArray;
      }
      if (curArray == this) {
        if (lastArray == nullptr)
          curGPUResource->firstArray = nextGPUArray;
        else
          lastArray->nextGPUArray = nextGPUArray;
      }
    }
  }
}

// ---- perf1 (#6005): instance sets ----
//
// While a set is given (emu_InstancesSet), each stored array's indexed draw is
// drawn once at each of its object matrices, with one instanced draw
// (rqDrawIndexedInstanced, a SHADERFLAG_INSTANCED shader) in place of the
// object matrix's draw: the set's data is queued once, at its first such draw
// (rqInstanceData), for every draw after it. A stored array drawn without
// indices is drawn at each matrix in turn as the object matrix. Other draws
// (the immediate arrays') are as they were
namespace {

const float *instanceMatrices;
unsigned int instanceCount;
bool instanceQueued;

// $GTASA_PORT_INSTANCE_TEST (emu_InstanceTestArm): 1, an armed draw is one
// instance at the object matrix; 2, two at it where the draw doesn't blend and
// writes depth (with blending, the second would blend again)
int instanceTest = -1;
bool instanceTestArmed;
bool instanceTestTwo;

bool InstancesActive() { return instanceCount != 0 || instanceTestArmed; }

// the test's set for this draw, from the object matrix as it is now
void InstanceTestSet(float *matrices) {
  const unsigned int count = instanceTestTwo && !emu_InternalGetBlend() ? 2 : 1;
  for (unsigned int i = 0; i < count; i++)
    memcpy(matrices + i * 16, GetCurrentObjectMatrix()->arr,
           16 * sizeof(float));
  emu_InstancesSet(matrices, count);
}

// the queued set, before an instanced draw
void QueueInstances() {
  if (!instanceQueued) {
    RQInstanceData(instanceMatrices, instanceCount);
    instanceQueued = true;
  }
}

} // namespace

bool emu_InstancesSupported() { return RQHasCap(RQC_Instancing); }

void emu_InstancesSet(const float *matrices, unsigned int count) {
  if (!emu_InstancesSupported() || count > RQ_INSTANCE_MAX)
    count = 0;
  instanceMatrices = count ? matrices : nullptr;
  instanceCount = count;
  instanceQueued = false;
}

void emu_InstancesClear() { emu_InstancesSet(nullptr, 0); }

int emu_InstanceTestMode() {
  if (instanceTest < 0) {
    const char *setting = getenv("GTASA_PORT_INSTANCE_TEST");
    instanceTest = setting ? atoi(setting) : 0;
  }
  return instanceTest;
}

void emu_InstanceTestArm(GLboolean allowTwo) {
  if (emu_InstanceTestMode() <= 0 || !emu_InstancesSupported())
    return;
  instanceTestArmed = true;
  instanceTestTwo = emu_InstanceTestMode() >= 2 && allowTwo;
}

void emu_InstanceTestDisarm() {
  instanceTestArmed = false;
  instanceTestTwo = false;
}

// #6025: ImplShader.cpp's: the draw being set up is a stored mesh's (an
// atomic's or a world sector's), which receives the shadow map
extern bool emuDrawIsStoredMesh;

void ArrayState::Draw(GLenum mode, bool stored) {
  // nothing is drawn while arrays are being gathered into a shared resource
  if (sharingGPUResource)
    return;
  emuDrawIsStoredMesh = stored;
  // perf1 (#6005): a stored array's draw under an instance set (above)
  const bool sets = stored && InstancesActive();
  float testMatrices[2 * 16];
  if (sets && instanceTestArmed)
    InstanceTestSet(testMatrices);
  const bool instanced = sets && instanceCount != 0;
  SetupVertexState(this, indexCount != 0);
  if (indexCount)
    DrawIndexed(mode, indexCount, GPUresource ? indexGPUOffset : 0, instanced);
  else if (instanced)
    DrawEachInstance(mode);
  else {
    SetupDrawState();
    RQDrawNonIndexed(EmuShader::curSelectedShader, GLDrawModeToRQ(mode), 0,
                     vertexCount);
  }
  if (sets && instanceTestArmed)
    emu_InstancesClear();
  emuDrawIsStoredMesh = false;
}

void ArrayState::DrawWithIndex(ArrayState *indexRef, GLenum mode,
                               GLuint indexOffset, GLuint withIndexCount) {
  if (sharingGPUResource)
    return;
  emuDrawIsStoredMesh = true; // #6025
  // perf1 (#6005): under an instance set (above): only stored arrays come here
  // (emu_ArraysDrawStoredSeparate)
  const bool sets = InstancesActive();
  float testMatrices[2 * 16];
  if (sets && instanceTestArmed)
    InstanceTestSet(testMatrices);
  const bool instanced = sets && instanceCount != 0;
  SetupVertexState(indexRef, true);

  if (indexRef) {
    if (indexRef->GPUresource)
      DrawIndexed(mode, withIndexCount,
                  indexRef->indexGPUOffset + indexOffset * 2, instanced);
    else
      DrawIndexed(mode, withIndexCount, indexOffset * 2, instanced);
  } else if (instanced)
    DrawEachInstance(mode);
  else {
    SetupDrawState();
    RQDrawNonIndexed(EmuShader::curSelectedShader, GLDrawModeToRQ(mode), 0,
                     vertexCount);
  }
  if (sets && instanceTestArmed)
    emu_InstancesClear();
  emuDrawIsStoredMesh = false;
}

// perf1 (#6005): the indexed draw of Draw and DrawWithIndex, at the instance
// set's matrices when instanced
void ArrayState::DrawIndexed(GLenum mode, GLuint count, u_native offset,
                             bool instanced) {
  SetupDrawState(instanced);
  if (instanced) {
    QueueInstances();
    RQDrawIndexedInstanced(EmuShader::curSelectedShader, GLDrawModeToRQ(mode),
                           count, (void *)offset);
    // the draws that set no flags of their own (EmuImmRendering.cpp's) never
    // take the instanced shader
    curShaderStateFlags &= ~SHADERFLAG_INSTANCED;
  } else
    RQDrawIndexed(EmuShader::curSelectedShader, GLDrawModeToRQ(mode), count,
                  (void *)offset);
}

// perf1 (#6005): a draw without indices under an instance set: at each of its
// matrices in turn as the object matrix
void ArrayState::DrawEachInstance(GLenum mode) {
  RQMatrix *objectMatrix = GetCurrentObjectMatrix();
  float kept[16];
  memcpy(kept, objectMatrix->arr, sizeof(kept));
  for (unsigned int i = 0; i < instanceCount; i++) {
    memcpy(objectMatrix->arr, instanceMatrices + i * 16, sizeof(kept));
    objectMatrix->dirty = true;
    SetupDrawState();
    RQDrawNonIndexed(EmuShader::curSelectedShader, GLDrawModeToRQ(mode), 0,
                     vertexCount);
  }
  memcpy(objectMatrix->arr, kept, sizeof(kept));
  objectMatrix->dirty = true;
}

bool ArrayState::SetupVertexState(ArrayState *indexRef, bool separateIndices) {
  if (desc.attributes[VAT_Position].stride == 0) {
    for (int i = 0; i < VAT_MAX; i++)
      desc.attributes[i].stride = vertexStride;
  }
  if (GPUresource) {
    RQVertexBuffer::Set(GPUresource->vertexGPU);
    if (!separateIndices && indexPtr)
      RQIndexBuffer::Set(GPUresource->indexGPU);
  } else {
    RQVertexBuffer::Set(vertexPtr, vertexStride * vertexCount, nullptr);
    if (!separateIndices && indexPtr)
      RQIndexBuffer::Set(indexPtr, indexCount * 2);
  }
  if (separateIndices && indexRef) {
    if (indexRef->GPUresource)
      RQIndexBuffer::Set(indexRef->GPUresource->indexGPU);
    else
      RQIndexBuffer::Set(indexRef->indexPtr, indexRef->indexCount * 2);
  }
  RQSetDescription(desc);
  return false; // vertex states (RQVertexState) aren't used
}

void ArrayState::SetupDrawState(bool instanced) {
  // perf1 (#6005): the object matrix from the instance data
  if (instanced)
    curShaderStateFlags |= SHADERFLAG_INSTANCED;
  else
    curShaderStateFlags &= ~SHADERFLAG_INSTANCED;
  if (desc.attributes[VAT_TexCoord].enabled &&
      desc.attributes[VAT_TexCoord].count == 4)
    curShaderStateFlags |= SHADERFLAG_TEXCOORDPROJECTED;
  else
    curShaderStateFlags &= ~SHADERFLAG_TEXCOORDPROJECTED;
  if (desc.attributes[VAT_TexCoord].enabled &&
      desc.attributes[VAT_TexCoord].format == VAF_Short)
    curShaderStateFlags |= SHADERFLAG_TEXCOORDFIXED;
  else
    curShaderStateFlags &= ~SHADERFLAG_TEXCOORDFIXED;
  if (desc.attributes[VAT_Normal].enabled &&
      desc.attributes[VAT_Normal].format == VAF_UByte)
    curShaderStateFlags |= SHADERFLAG_BYTENORMALS;
  else
    curShaderStateFlags &= ~SHADERFLAG_BYTENORMALS;
  if (desc.attributes[VAT_Color].enabled) {
    curEmulatorStateFlags |= EMUFLAG_VERTEXCOLORS;
    curShaderStateFlags &= ~SHADERFLAG_GLOBALCOLOR;
  } else {
    curEmulatorStateFlags &= ~EMUFLAG_VERTEXCOLORS;
    curShaderStateFlags |= SHADERFLAG_GLOBALCOLOR;
  }
  curShaderStateFlags &= ~SHADERFLAG_SKIN;
  if (desc.attributes[VAT_BoneIndices].enabled &&
      desc.attributes[VAT_BoneWeight].enabled)
    curShaderStateFlags |= desc.attributes[VAT_BoneWeight].count == 4
                               ? SHADERFLAG_SKIN4WEIGHTS
                               : SHADERFLAG_SKIN3WEIGHTS;
  EmuShader::AssignShader(desc.attributes[VAT_Normal].enabled);
}
