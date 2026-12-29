// PC: the Direct3D 12 backend's buffers and draws (#6019), after
// rq/vulkan/RQVKBuffer.cpp (rq/es2/RQES2Buffer.cpp's commands). A buffer is
// made again (the old one released once the GPU is done with it) when it's
// updated, so a draw recorded before the update still reads the old one, as
// GL's would; client-side (CPU) vertices and indices, which point into the
// render queue, are copied into the frame's ring at the draw.
//
// Step 1 of #6019: the buffers are made and filled (each a buffer of the upload
// heap, written in place); the draws are step 2's, with the shaders and the
// pipeline states, and the buffers then come from large buffers of the GPU's
// own memory.
#include <stdlib.h>
#include <string.h>

#include "RQD3D12.h"

float d12ConstantColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};

namespace {

// a buffer's memory: a resource of the upload heap, mapped while it's filled
struct D12Buffer {
  ID3D12Resource *resource = nullptr;
  D3D12_GPU_VIRTUAL_ADDRESS gpu = 0;
  UINT64 size = 0;
};

bool CreateStaticBuffer(D12Buffer &buffer, const void *data, UINT64 size) {
  D3D12_HEAP_PROPERTIES heap = {};
  heap.Type = D3D12_HEAP_TYPE_UPLOAD;
  D3D12_RESOURCE_DESC desc = {};
  desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
  // 4 bytes past the end: a three-component attribute read as four
  // (RQD3D12.h) stays inside it
  desc.Width = (size + 4 + 15) & ~(UINT64)15;
  desc.Height = 1;
  desc.DepthOrArraySize = 1;
  desc.MipLevels = 1;
  desc.SampleDesc.Count = 1;
  desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  if (FAILED(d12::device->CreateCommittedResource(
          &heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ,
          nullptr, __uuidof(ID3D12Resource), (void **)&buffer.resource))) {
    buffer.resource = nullptr;
    return false;
  }
  void *mapped = nullptr;
  D3D12_RANGE none = {0, 0};
  if (SUCCEEDED(buffer.resource->Map(0, &none, &mapped))) {
    memcpy(mapped, data, (size_t)size);
    memset((char *)mapped + size, 0, (size_t)(desc.Width - size));
    buffer.resource->Unmap(0, nullptr);
  }
  buffer.gpu = buffer.resource->GetGPUVirtualAddress();
  buffer.size = size;
  return true;
}

void DestroyBuffer(D12Buffer &buffer) {
  d12::Release(buffer.resource);
  buffer = D12Buffer();
}

class D12VertexBuffer : public RQVertexBuffer {
public:
  D12Buffer buffer;
  static const void *curCPUBuffer;
  static unsigned int curCPUSize;
  static void *safeCPUBuffer;
  static unsigned int safeCPUSize;
  static unsigned cpuSerial;
  ~D12VertexBuffer() override {}
};

const void *D12VertexBuffer::curCPUBuffer;
unsigned int D12VertexBuffer::curCPUSize;
void *D12VertexBuffer::safeCPUBuffer;
unsigned int D12VertexBuffer::safeCPUSize;
unsigned D12VertexBuffer::cpuSerial;

class D12IndexBuffer : public RQIndexBuffer {
public:
  D12Buffer buffer;
  static const void *curCPUBuffer;
  static unsigned int curCPUSize;
  static void *safeCPUBuffer;
  static unsigned int safeCPUSize;
  D12IndexBuffer(RQIndexBufferFormat f) : RQIndexBuffer(f) {}
  ~D12IndexBuffer() override {}
};

const void *D12IndexBuffer::curCPUBuffer;
unsigned int D12IndexBuffer::curCPUSize;
void *D12IndexBuffer::safeCPUBuffer;
unsigned int D12IndexBuffer::safeCPUSize;

class D12VertexState : public RQVertexState {
public:
  ~D12VertexState() override {}
};

D12VertexBuffer *curVertexBuffer;
D12IndexBuffer *curIndexBuffer;
RQVertexBufferDescription activeDesc;
// each attribute's buffer as glVertexAttribPointer took it: a buffer, or NULL
// for the client-side vertices
D12VertexBuffer *attributeBuffers[VAT_MAX];

// perf1 (#6005): the instance data (rqInstanceData)'s count
unsigned int instanceCount;

} // namespace

RQVertexBuffer *RQVertexBuffer::RQ_BACKEND_MEMBER(Create)(const void *data,
                                                          unsigned int size) {
  D12VertexBuffer *ret = new D12VertexBuffer();
  curBuffer = ret;
  renderQueue->QueueCommand(rqVertexBufferCreate);
  const D12VertexBuffer *send = ret;
  renderQueue->QueueData(&send, sizeof(send));
  renderQueue->ApplyQueued();
  ret->Update(data, size);
  return ret;
}

void RQVertexBuffer::RQ_BACKEND_MEMBER(SetSafe)() {
  if (D12VertexBuffer::curCPUBuffer == nullptr)
    return;
  if (D12VertexBuffer::safeCPUSize < D12VertexBuffer::curCPUSize) {
    if (D12VertexBuffer::safeCPUBuffer)
      free(D12VertexBuffer::safeCPUBuffer);
    D12VertexBuffer::safeCPUSize = D12VertexBuffer::curCPUSize * 4 / 3;
    D12VertexBuffer::safeCPUBuffer = malloc(D12VertexBuffer::safeCPUSize);
  }
  memcpy(D12VertexBuffer::safeCPUBuffer, D12VertexBuffer::curCPUBuffer,
         D12VertexBuffer::curCPUSize);
  D12VertexBuffer::curCPUBuffer = D12VertexBuffer::safeCPUBuffer;
  D12VertexBuffer::cpuSerial++;
}

void RQ_Command_rqVertexBufferCreate(char *&qData) {
  RQ_PopFromQueue<D12VertexBuffer *>(qData);
}

void RQ_Command_rqVertexBufferSelect(char *&qData) {
  D12VertexBuffer *buff = RQ_PopFromQueue<D12VertexBuffer *>(qData);
  curVertexBuffer = buff;
  if (buff)
    D12VertexBuffer::curCPUBuffer = nullptr;
}

void RQ_Command_rqVertexBufferUpdate(char *&qData) {
  D12VertexBuffer *buff = RQ_PopFromQueue<D12VertexBuffer *>(qData);
  unsigned int size = RQ_PopFromQueue<unsigned int>(qData);
  if (size) {
    const void *dataPtr = RQ_GetDataQueue(qData, size);
    DestroyBuffer(buff->buffer);
    CreateStaticBuffer(buff->buffer, dataPtr, size);
  }
}

void RQ_Command_rqVertexBufferCPU(char *&qData) {
  unsigned int size = RQ_PopFromQueue<unsigned int>(qData);
  const void *dataPtr = RQ_GetDataQueue(qData, size);
  D12VertexBuffer::curCPUBuffer = dataPtr;
  D12VertexBuffer::curCPUSize = size;
  D12VertexBuffer::cpuSerial++;
}

void RQ_Command_rqVertexBufferDelete(char *&qData) {
  D12VertexBuffer *buff = RQ_PopFromQueue<D12VertexBuffer *>(qData);
  DestroyBuffer(buff->buffer);
  for (unsigned i = 0; i < VAT_MAX; i++) {
    if (attributeBuffers[i] == buff)
      attributeBuffers[i] = nullptr;
  }
  if (curVertexBuffer == buff)
    curVertexBuffer = nullptr;
  delete buff;
}

RQIndexBuffer *
RQIndexBuffer::RQ_BACKEND_MEMBER(Create)(RQIndexBufferFormat format,
                                         const void *data, unsigned int size) {
  D12IndexBuffer *ret = new D12IndexBuffer(format);
  curBuffer = ret;
  renderQueue->QueueCommand(rqIndexBufferCreate);
  const D12IndexBuffer *send = ret;
  renderQueue->QueueData(&send, sizeof(send));
  renderQueue->ApplyQueued();
  ret->Update(data, size);
  return ret;
}

void RQIndexBuffer::RQ_BACKEND_MEMBER(SetSafe)() {
  if (D12IndexBuffer::curCPUBuffer == nullptr)
    return;
  if (D12IndexBuffer::safeCPUSize < D12IndexBuffer::curCPUSize) {
    if (D12IndexBuffer::safeCPUBuffer)
      free(D12IndexBuffer::safeCPUBuffer);
    D12IndexBuffer::safeCPUSize = D12IndexBuffer::curCPUSize * 4 / 3;
    D12IndexBuffer::safeCPUBuffer = malloc(D12IndexBuffer::safeCPUSize);
  }
  memcpy(D12IndexBuffer::safeCPUBuffer, D12IndexBuffer::curCPUBuffer,
         D12IndexBuffer::curCPUSize);
  D12IndexBuffer::curCPUBuffer = D12IndexBuffer::safeCPUBuffer;
}

void RQ_Command_rqIndexBufferCreate(char *&qData) {
  RQ_PopFromQueue<D12IndexBuffer *>(qData);
}

void RQ_Command_rqIndexBufferSelect(char *&qData) {
  curIndexBuffer = RQ_PopFromQueue<D12IndexBuffer *>(qData);
  D12IndexBuffer::curCPUBuffer = nullptr;
}

void RQ_Command_rqIndexBufferUpdate(char *&qData) {
  D12IndexBuffer *buff = RQ_PopFromQueue<D12IndexBuffer *>(qData);
  unsigned int size = RQ_PopFromQueue<unsigned int>(qData);
  if (size) {
    const void *dataPtr = RQ_GetDataQueue(qData, size);
    DestroyBuffer(buff->buffer);
    CreateStaticBuffer(buff->buffer, dataPtr, size);
  }
}

void RQ_Command_rqIndexBufferCPU(char *&qData) {
  unsigned int size = RQ_PopFromQueue<unsigned int>(qData);
  const void *dataPtr = RQ_GetDataQueue(qData, size);
  D12IndexBuffer::curCPUBuffer = dataPtr;
  D12IndexBuffer::curCPUSize = size;
}

void RQ_Command_rqIndexBufferDelete(char *&qData) {
  D12IndexBuffer *buff = RQ_PopFromQueue<D12IndexBuffer *>(qData);
  DestroyBuffer(buff->buffer);
  if (curIndexBuffer == buff)
    curIndexBuffer = nullptr;
  delete buff;
}

RQVertexState *
RQVertexState::RQ_BACKEND_MEMBER(Create)(RQVertexBuffer *vBuffer,
                                         RQIndexBuffer *iBuffer,
                                         RQVertexBufferDescription *usingDesc) {
  D12VertexState *newState = new D12VertexState();
  renderQueue->QueueCommand(rqVertexStateCreate);
  renderQueue->QueueData(&newState, sizeof(newState));
  renderQueue->QueueData(&vBuffer, sizeof(vBuffer));
  renderQueue->QueueData(&iBuffer, sizeof(iBuffer));
  renderQueue->QueueData(usingDesc, sizeof(RQVertexBufferDescription));
  renderQueue->ApplyQueued();
  return newState;
}

// vertex states aren't used (RQC_VertexState is off), as on ES2: the commands
// only read their arguments
void RQ_Command_rqVertexStateCreate(char *&qData) {
  RQ_PopFromQueue<D12VertexState *>(qData);
  RQ_PopFromQueue<D12VertexBuffer *>(qData);
  RQ_PopFromQueue<D12IndexBuffer *>(qData);
  RQ_GetFromQueue<RQVertexBufferDescription>(qData);
}

void RQ_Command_rqVertexStateApply(char *&qData) {
  RQ_PopFromQueue<D12VertexState *>(qData);
}

void RQ_Command_rqVertexStateDelete(char *&qData) {
  D12VertexState *state = RQ_PopFromQueue<D12VertexState *>(qData);
  delete state;
}

// RQES2Buffer.cpp's: an attribute takes the buffer selected now when it's
// (re)specified: when it changes, when the buffer has (force), or always for
// client-side vertices
void RQ_Command_rqSetVertexDescription(char *&qData) {
  unsigned int force = RQ_PopFromQueue<unsigned int>(qData);
  const RQVertexBufferDescription &desc =
      *RQ_GetFromQueue<RQVertexBufferDescription>(qData);
  for (unsigned int i = 0; i < VAT_MAX; i++) {
    const RQVertexAttributeDescription &curAttr = desc.attributes[i];
    if (curAttr.enabled &&
        (activeDesc.attributes[i] != curAttr || force ||
         D12VertexBuffer::curCPUBuffer || !activeDesc.attributes[i].enabled))
      attributeBuffers[i] =
          D12VertexBuffer::curCPUBuffer ? nullptr : curVertexBuffer;
  }
  activeDesc = desc;
}

// the draws: #6019's step 2
void RQ_Command_rqDrawIndexed(char *&qData) {
  RQ_PopFromQueue<unsigned int>(qData);
  RQ_PopFromQueue<unsigned int>(qData);
  RQ_PopFromQueue<char *>(qData);
}

// perf1 (#6005): the instance data, for the instanced draws after it
void RQ_Command_rqInstanceData(char *&qData) {
  unsigned int count = RQ_PopFromQueue<unsigned int>(qData);
  RQ_GetDataQueue(qData, count * RQ_INSTANCE_STRIDE);
  instanceCount = count;
}

void RQ_Command_rqDrawIndexedInstanced(char *&qData) {
  RQ_Command_rqDrawIndexed(qData);
}

void RQ_Command_rqDrawNonIndexed(char *&qData) {
  RQ_PopFromQueue<unsigned int>(qData);
  RQ_PopFromQueue<unsigned int>(qData);
  RQ_PopFromQueue<unsigned int>(qData);
}
