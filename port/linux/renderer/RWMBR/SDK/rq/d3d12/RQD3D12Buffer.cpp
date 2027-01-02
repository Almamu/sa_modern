// PC: the Direct3D 12 backend's buffers and draws (#6019), after
// rq/vulkan/RQVKBuffer.cpp (rq/es2/RQES2Buffer.cpp's commands). A buffer is
// made again (the old one released once the GPU is done with it) when it's
// updated, so a draw recorded before the update still reads the old one, as
// GL's would; client-side (CPU) vertices and indices, which point into the
// render queue, are copied into the frame's ring at the draw.
//
// Each attribute is its own input slot at the buffer and offset GL's
// glVertexAttribPointer would have; one the shader reads that's disabled reads
// GL's current value (VAT_Color's glVertexAttrib4fv, else 0, 0, 0, 1) through a
// view of no stride. Direct3D's input assembler doesn't turn integers into
// floats as GL's unnormalized attributes do: such an attribute is read through
// the normalized format of its type and scaled back by the vertex shader
// (RQAttribScale, b1: the shared shader layout's, #6018). Direct3D has no
// triangle fans: RDM_TriFan and RDM_Quads are drawn as triangle lists, their
// indices made in the frame's ring (as rq/metal's are).
//
// The buffers are suballocated (#6019) from pages of 4 MiB, a committed
// buffer each (a larger buffer has a page of its own): of the GPU's own memory
// (the default heap), each buffer's data copied in through the frame's ring
// with the page's barriers around it, or on a GPU whose memory is the host's
// (cache-coherent UMA: the integrated ones) of the upload heap, written in
// place. A buffer's range goes back to its page once the frames that may draw
// from it are done.
#include <stdlib.h>
#include <string.h>

#include <map>
#include <vector>

#include "RQD3D12.h"
#if defined(GTASA_PORT_RESHADE)
#include "../../../../../reshade/reshade_host.h" // #6241: ReShade (embedded)
#endif

float d12ConstantColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};

namespace {

const UINT64 PAGE_SIZE = 4 << 20;
// a buffer's place in its page: a constant buffer's alignment, which covers
// every vertex and index format's
const UINT64 BUFFER_ALIGNMENT = 256;

// a page of the buffers' memory, and its free ranges (offset to size), merged
// with their neighbours as they're given back
struct Page {
  D12Resource memory; // the buffer, and its state (the default heap's)
  D3D12_GPU_VIRTUAL_ADDRESS gpu = 0;
  void *mapped = nullptr; // the upload heap's, mapped for its life
  UINT64 size = 0;
  bool own = false; // a larger buffer's alone: released when it's given back
  std::map<UINT64, UINT64> free;
};
std::vector<Page *> pages;

// the vertex and index buffers' state of a default-heap page
const D3D12_RESOURCE_STATES READ_STATE =
    D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER |
    D3D12_RESOURCE_STATE_INDEX_BUFFER;

bool HostMemory() { return d12::uma && d12::cacheCoherentUma; }

Page *MakePage(UINT64 size, bool own) {
  D3D12_HEAP_PROPERTIES heap = {};
  heap.Type = HostMemory() ? D3D12_HEAP_TYPE_UPLOAD : D3D12_HEAP_TYPE_DEFAULT;
  D3D12_RESOURCE_DESC desc = {};
  desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
  desc.Width = size;
  desc.Height = 1;
  desc.DepthOrArraySize = 1;
  desc.MipLevels = 1;
  desc.SampleDesc.Count = 1;
  desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  const D3D12_RESOURCE_STATES state = HostMemory()
                                          ? D3D12_RESOURCE_STATE_GENERIC_READ
                                          : D3D12_RESOURCE_STATE_COMMON;
  Page *page = new Page;
  if (FAILED(d12::device->CreateCommittedResource(
          &heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr,
          __uuidof(ID3D12Resource), (void **)&page->memory.resource))) {
    delete page;
    return nullptr;
  }
  page->memory.state = state;
  if (HostMemory()) {
    D3D12_RANGE none = {0, 0};
    if (FAILED(page->memory.resource->Map(0, &none, &page->mapped))) {
      page->memory.resource->Release();
      delete page;
      return nullptr;
    }
  }
  page->gpu = page->memory.resource->GetGPUVirtualAddress();
  page->size = size;
  page->own = own;
  page->free[0] = size;
  pages.push_back(page);
  return page;
}

// a range of bytes in a page, the first free one that fits
bool Suballocate(UINT64 bytes, Page *&page, UINT64 &offset) {
  if (bytes > PAGE_SIZE / 2) {
    page = MakePage(bytes, true);
    offset = 0;
    if (page)
      page->free.clear();
    return page != nullptr;
  }
  for (size_t i = 0; i <= pages.size(); i++) {
    if (i == pages.size() && !MakePage(PAGE_SIZE, false))
      return false;
    Page *candidate = pages[i];
    if (candidate->own)
      continue;
    for (std::map<UINT64, UINT64>::iterator range = candidate->free.begin();
         range != candidate->free.end(); ++range) {
      if (range->second < bytes)
        continue;
      page = candidate;
      offset = range->first;
      UINT64 left = range->second - bytes;
      candidate->free.erase(range);
      if (left)
        candidate->free[offset + bytes] = left;
      return true;
    }
  }
  return false;
}

// a range given back to its page (once the frames that may read it are done)
void GiveBack(Page *page, UINT64 offset, UINT64 bytes) {
  if (page->own) {
    for (size_t i = 0; i < pages.size(); i++)
      if (pages[i] == page) {
        pages.erase(pages.begin() + i);
        break;
      }
    d12::DestroyResource(page->memory);
    delete page;
    return;
  }
  std::map<UINT64, UINT64>::iterator next = page->free.lower_bound(offset);
  if (next != page->free.end() && offset + bytes == next->first) {
    bytes += next->second;
    page->free.erase(next);
  }
  std::map<UINT64, UINT64>::iterator after = page->free.lower_bound(offset);
  if (after != page->free.begin()) {
    std::map<UINT64, UINT64>::iterator before = after;
    --before;
    if (before->first + before->second == offset) {
      before->second += bytes;
      return;
    }
  }
  page->free[offset] = bytes;
}

// a buffer's memory: its range of a page
struct D12Buffer {
  ID3D12Resource *resource = nullptr; // its page's, NULL for none
  D3D12_GPU_VIRTUAL_ADDRESS gpu = 0;
  UINT64 size = 0;
  Page *page = nullptr;
  UINT64 offset = 0, bytes = 0;
};

bool CreateStaticBuffer(D12Buffer &buffer, const void *data, UINT64 size) {
  // 4 bytes past the end: a three-component attribute read as four
  // (RQD3D12.h) stays inside it
  const UINT64 bytes =
      (size + 4 + BUFFER_ALIGNMENT - 1) & ~(BUFFER_ALIGNMENT - 1);
  Page *page;
  UINT64 offset;
  if (!Suballocate(bytes, page, offset)) {
    buffer = D12Buffer();
    return false;
  }
  if (page->mapped) {
    memcpy((char *)page->mapped + offset, data, (size_t)size);
    memset((char *)page->mapped + offset + size, 0, (size_t)(bytes - size));
  } else {
    // through the frame's ring, in the frame's commands: the page's earlier
    // draws read the ranges they had before it (GL's order)
    D12Slice slice = d12::Allocate(bytes, 16);
    memcpy(slice.mapped, data, (size_t)size);
    memset((char *)slice.mapped + size, 0, (size_t)(bytes - size));
    d12::Transition(page->memory, D3D12_RESOURCE_STATE_COPY_DEST);
    d12::FlushBarriers();
    d12::Cmd()->CopyBufferRegion(page->memory.resource, offset, slice.buffer,
                                 slice.offset, bytes);
    // the draws' state again, recorded with the next draw's barriers (a run
    // of buffers made together has none between them)
    d12::Transition(page->memory, READ_STATE);
  }
  buffer.resource = page->memory.resource;
  buffer.gpu = page->gpu + offset;
  buffer.size = size;
  buffer.page = page;
  buffer.offset = offset;
  buffer.bytes = bytes;
  return true;
}

void DestroyBuffer(D12Buffer &buffer) {
  if (buffer.page) {
    Page *page = buffer.page;
    UINT64 offset = buffer.offset, bytes = buffer.bytes;
    d12::Defer([page, offset, bytes]() { GiveBack(page, offset, bytes); });
  }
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
  // the indices' copy, which a fan's draw makes its list of
  std::vector<unsigned char> shadow;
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

// the client-side vertices' copy in this frame's ring
unsigned cpuCopySerial = ~0u, cpuCopyFrame = ~0u;
D12Slice cpuCopy;

// perf1 (#6005): the instance data (rqInstanceData): its matrices, kept here
// (the queue's bytes are released after the command), and their copy in this
// frame's ring, made at the first draw that reads them
std::vector<float> instanceMatrices;
unsigned int instanceCount;
D12Slice instanceSlice;
unsigned instanceSliceFrame = ~0u;

// a disabled attribute's value in this frame's ring
struct ConstantSlice {
  unsigned frame = ~0u;
  float value[4];
  D12Slice slice;
};
ConstantSlice constantSlices[VAT_MAX];

// the vertex buffer views bound (InvalidateState's new command list forgets
// them: d12FrameSerial's change)
D3D12_VERTEX_BUFFER_VIEW boundViews[VAT_MAX + 1];
unsigned boundFrame = ~0u;
D3D12_INDEX_BUFFER_VIEW boundIndices;

// GL's glVertexAttribPointer formats as DXGI's, and the scale the shader
// multiplies them by: three 8- or 16-bit components are read as four (the
// fourth isn't read: the shader's input has three), integers through their
// normalized formats
DXGI_FORMAT AttributeFormat(const RQVertexAttributeDescription &attr,
                            unsigned &componentSize, float &scale) {
  static const DXGI_FORMAT floats[4] = {
      DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R32G32_FLOAT,
      DXGI_FORMAT_R32G32B32_FLOAT, DXGI_FORMAT_R32G32B32A32_FLOAT};
  static const DXGI_FORMAT bytes[4] = {
      DXGI_FORMAT_R8_SNORM, DXGI_FORMAT_R8G8_SNORM, DXGI_FORMAT_R8G8B8A8_SNORM,
      DXGI_FORMAT_R8G8B8A8_SNORM};
  static const DXGI_FORMAT ubytes[4] = {
      DXGI_FORMAT_R8_UNORM, DXGI_FORMAT_R8G8_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM,
      DXGI_FORMAT_R8G8B8A8_UNORM};
  static const DXGI_FORMAT shorts[4] = {
      DXGI_FORMAT_R16_SNORM, DXGI_FORMAT_R16G16_SNORM,
      DXGI_FORMAT_R16G16B16A16_SNORM, DXGI_FORMAT_R16G16B16A16_SNORM};
  static const DXGI_FORMAT ushorts[4] = {
      DXGI_FORMAT_R16_UNORM, DXGI_FORMAT_R16G16_UNORM,
      DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R16G16B16A16_UNORM};
  unsigned count = attr.count;
  scale = 0.0f; // as it is (the shader's rule: 0 reads the input unscaled)
  if (count < 1 || count > 4)
    return DXGI_FORMAT_UNKNOWN;
  switch (attr.format) {
  case VAF_Float:
    componentSize = 4;
    return floats[count - 1];
  case VAF_Byte:
    componentSize = 1;
    scale = attr.normalized ? 0.0f : 127.0f;
    return bytes[count - 1];
  case VAF_UByte:
    componentSize = 1;
    scale = attr.normalized ? 0.0f : 255.0f;
    return ubytes[count - 1];
  case VAF_Short:
    componentSize = 2;
    scale = attr.normalized ? 0.0f : 32767.0f;
    return shorts[count - 1];
  case VAF_UShort:
    componentSize = 2;
    scale = attr.normalized ? 0.0f : 65535.0f;
    return ushorts[count - 1];
  default:
    return DXGI_FORMAT_UNKNOWN;
  }
}

// the draw's vertex buffers and pipeline state; false if it can't be drawn
bool BindForDraw(D3D12_PRIMITIVE_TOPOLOGY_TYPE type,
                 D3D12_PRIMITIVE_TOPOLOGY topology) {
  D12Shader *shader = D12Shader::activeShader;
  if (!shader)
    return false;
  const bool instanced = (shader->attributeMask >> RQ_INSTANCE_LOCATION) != 0;
  if (instanced) {
    if (!instanceCount)
      return false;
    if (instanceSliceFrame != d12FrameSerial) {
      instanceSlice = d12::Allocate(instanceCount * RQ_INSTANCE_STRIDE, 16);
      memcpy(instanceSlice.mapped, &instanceMatrices[0],
             instanceCount * RQ_INSTANCE_STRIDE);
      instanceSliceFrame = d12FrameSerial;
    }
  }
  DXGI_FORMAT formats[VAT_MAX];
  D3D12_VERTEX_BUFFER_VIEW views[VAT_MAX + 1];
  float scales[d12::SCALE_COUNT];
  for (unsigned i = 0; i < d12::SCALE_COUNT; i++)
    scales[i] = 0.0f;
  for (unsigned i = 0; i < VAT_MAX; i++) {
    formats[i] = DXGI_FORMAT_UNKNOWN;
    views[i].BufferLocation = 0;
    views[i].SizeInBytes = 0;
    views[i].StrideInBytes = 0;
    if (!(shader->attributeMask & (1u << i)))
      continue;
    const RQVertexAttributeDescription &attr = activeDesc.attributes[i];
    D3D12_GPU_VIRTUAL_ADDRESS base = 0;
    UINT64 end = 0;
    unsigned componentSize = 4;
    float scale = 0.0f;
    DXGI_FORMAT format = attr.enabled
                             ? AttributeFormat(attr, componentSize, scale)
                             : DXGI_FORMAT_UNKNOWN;
    if (format != DXGI_FORMAT_UNKNOWN) {
      if (attributeBuffers[i]) {
        base = attributeBuffers[i]->buffer.gpu;
        end = attributeBuffers[i]->buffer.size + 4;
      } else if (D12VertexBuffer::curCPUBuffer) {
        if (cpuCopySerial != D12VertexBuffer::cpuSerial ||
            cpuCopyFrame != d12FrameSerial) {
          cpuCopy = d12::Allocate(D12VertexBuffer::curCPUSize + 16, 16);
          memcpy(cpuCopy.mapped, D12VertexBuffer::curCPUBuffer,
                 D12VertexBuffer::curCPUSize);
          memset((char *)cpuCopy.mapped + D12VertexBuffer::curCPUSize, 0, 16);
          cpuCopySerial = D12VertexBuffer::cpuSerial;
          cpuCopyFrame = d12FrameSerial;
        }
        base = cpuCopy.gpu;
        end = D12VertexBuffer::curCPUSize + 16;
      }
    }
    if (base && attr.offset < end) {
      formats[i] = format;
      scales[i] = scale;
      views[i].BufferLocation = base + attr.offset;
      views[i].SizeInBytes = (UINT)(end - attr.offset);
      views[i].StrideInBytes =
          attr.stride ? attr.stride : attr.count * componentSize;
    } else {
      // GL's current value of a disabled attribute, kept for the frame while
      // it's the same
      static const float defaults[4] = {0.0f, 0.0f, 0.0f, 1.0f};
      const float *value = i == VAT_Color ? d12ConstantColor : defaults;
      ConstantSlice &kept = constantSlices[i];
      // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
      if (kept.frame != d12FrameSerial ||
          memcmp(kept.value, value, sizeof(kept.value)) != 0) {
        kept.slice = d12::Allocate(16, 16);
        memcpy(kept.slice.mapped, value, 16);
        memcpy(kept.value, value, sizeof(kept.value));
        kept.frame = d12FrameSerial;
      }
      formats[i] = DXGI_FORMAT_R32G32B32A32_FLOAT;
      views[i].BufferLocation = kept.slice.gpu;
      views[i].SizeInBytes = 16;
      views[i].StrideInBytes = 0;
    }
  }
  if (!d12::PrepareDraw(shader, type, formats, instanced, scales))
    return false;
  ID3D12GraphicsCommandList *cmd = d12::Cmd();
  if (boundFrame != d12FrameSerial) {
    memset(boundViews, 0, sizeof(boundViews));
    memset(&boundIndices, 0, sizeof(boundIndices));
    boundFrame = d12FrameSerial;
  }
  views[VAT_MAX].BufferLocation = 0;
  views[VAT_MAX].SizeInBytes = 0;
  views[VAT_MAX].StrideInBytes = 0;
  if (instanced) {
    views[VAT_MAX].BufferLocation = instanceSlice.gpu;
    views[VAT_MAX].SizeInBytes = instanceCount * RQ_INSTANCE_STRIDE;
    views[VAT_MAX].StrideInBytes = RQ_INSTANCE_STRIDE;
  }
  // only the views that changed, each run of them in one call
  for (unsigned i = 0; i <= VAT_MAX;) {
    if (!views[i].BufferLocation ||
        memcmp(&views[i], &boundViews[i], sizeof(views[i])) == 0) {
      i++;
      continue;
    }
    unsigned first = i;
    while (i <= VAT_MAX && views[i].BufferLocation &&
           memcmp(&views[i], &boundViews[i], sizeof(views[i])) != 0) {
      boundViews[i] = views[i];
      i++;
    }
    cmd->IASetVertexBuffers(first, i - first, &views[first]);
  }
  d12::SetTopology(topology);
  return true;
}

void BindIndices(D3D12_GPU_VIRTUAL_ADDRESS address, UINT size) {
  D3D12_INDEX_BUFFER_VIEW view = {address, size, DXGI_FORMAT_R16_UINT};
  if (memcmp(&view, &boundIndices, sizeof(view)) != 0) {
    d12::Cmd()->IASetIndexBuffer(&view);
    boundIndices = view;
  }
}

void TopologyFromRQ(RQDrawMode mode, D3D12_PRIMITIVE_TOPOLOGY_TYPE &type,
                    D3D12_PRIMITIVE_TOPOLOGY &topology) {
  type = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
  switch (mode) {
  case RDM_TriStrip:
    topology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
    return;
  case RDM_Lines:
    type = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
    topology = D3D_PRIMITIVE_TOPOLOGY_LINELIST;
    return;
  case RDM_LineStrip:
    type = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
    topology = D3D_PRIMITIVE_TOPOLOGY_LINESTRIP;
    return;
  default: // the lists, and the fans and quads as lists
    topology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    return;
  }
}

// a fan's list indices (0, i, i + 1), of the fan's own indices or of its
// vertices from first, in the frame's ring; the count of them
UINT FanIndices(const unsigned short *indices, unsigned first, unsigned count,
                D12Slice &slice) {
  if (count < 3)
    return 0;
  UINT listCount = (count - 2) * 3;
  slice = d12::Allocate(listCount * 2 + 4, 4);
  unsigned short *out = (unsigned short *)slice.mapped;
  for (unsigned i = 1; i + 1 < count; i++) {
    *out++ = indices ? indices[0] : (unsigned short)first;
    *out++ = indices ? indices[i] : (unsigned short)(first + i);
    *out++ = indices ? indices[i + 1] : (unsigned short)(first + i + 1);
  }
  return listCount;
}

// rqDrawIndexed's draw, instances times (rqDrawIndexedInstanced's: 1 for
// rqDrawIndexed)
void DrawIndexed(char *&qData, unsigned int instances) {
  RQDrawMode mode = (RQDrawMode)RQ_PopFromQueue<unsigned int>(qData);
  unsigned int count = RQ_PopFromQueue<unsigned int>(qData);
  u_native off = (u_native)RQ_PopFromQueue<char *>(qData);
  if (!count || !instances)
    return;
  // the indices as the CPU sees them: the buffer's copy, or the client's
  const unsigned char *cpu = nullptr;
  D3D12_GPU_VIRTUAL_ADDRESS gpu = 0;
  UINT64 size = 0;
  if (curIndexBuffer && !D12IndexBuffer::curCPUBuffer) {
    if (!curIndexBuffer->buffer.resource)
      return;
    gpu = curIndexBuffer->buffer.gpu;
    size = curIndexBuffer->buffer.size;
    cpu = curIndexBuffer->shadow.empty() ? nullptr : &curIndexBuffer->shadow[0];
  } else if (D12IndexBuffer::curCPUBuffer) {
    cpu = (const unsigned char *)D12IndexBuffer::curCPUBuffer;
    size = D12IndexBuffer::curCPUSize;
  } else
    return;
  D3D12_PRIMITIVE_TOPOLOGY_TYPE type;
  D3D12_PRIMITIVE_TOPOLOGY topology;
  TopologyFromRQ(mode, type, topology);
  if (!BindForDraw(type, topology))
    return;
  ID3D12GraphicsCommandList *cmd = d12::Cmd();
#if defined(GTASA_PORT_RESHADE)
  // #6241: the add-ons' draw_indexed, which may leave the draw out
  if (d12::reshadeActive &&
      PortReShadeD3D12DrawIndexed(cmd, count, instances, 0, 0, 0))
    return;
#endif
  if (mode == RDM_TriFan || mode == RDM_Quads) {
    // RQES2Buffer.cpp's quads: every quad from the same place, count bytes
    // past the offset (Android's bug, kept): one fan of four, count / 4 times
    UINT64 at = off + (mode == RDM_Quads ? count : 0);
    unsigned fan = mode == RDM_Quads ? 4 : count;
    if (!cpu || at + fan * 2 > size)
      return;
    D12Slice slice;
    UINT listCount =
        FanIndices((const unsigned short *)(cpu + at), 0, fan, slice);
    if (!listCount)
      return;
    BindIndices(slice.gpu, listCount * 2);
    unsigned times = mode == RDM_Quads ? (count + 3) / 4 : 1;
    for (unsigned i = 0; i < times; i++)
      cmd->DrawIndexedInstanced(listCount, instances, 0, 0, 0);
    return;
  }
  if (gpu) {
    if (off + (UINT64)count * 2 > size)
      return;
    BindIndices(gpu + (off & ~(u_native)1),
                (UINT)(size - (off & ~(u_native)1)));
  } else {
    D12Slice slice = d12::Allocate(count * 2 + 4, 4);
    memcpy(slice.mapped, cpu + off, count * 2);
    BindIndices(slice.gpu, count * 2);
  }
  cmd->DrawIndexedInstanced(count, instances, 0, 0, 0);
}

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
    buff->shadow.assign((const unsigned char *)dataPtr,
                        (const unsigned char *)dataPtr + size);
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

void RQ_Command_rqDrawIndexed(char *&qData) { DrawIndexed(qData, 1); }

// perf1 (#6005): the instance data, for the instanced draws after it
void RQ_Command_rqInstanceData(char *&qData) {
  unsigned int count = RQ_PopFromQueue<unsigned int>(qData);
  const float *matrices =
      (const float *)RQ_GetDataQueue(qData, count * RQ_INSTANCE_STRIDE);
  instanceMatrices.assign(matrices, matrices + count * 16);
  instanceCount = count;
  instanceSliceFrame = ~0u;
}

// perf1 (#6005): rqDrawIndexed's draw at each of the instance data's matrices
void RQ_Command_rqDrawIndexedInstanced(char *&qData) {
  DrawIndexed(qData, instanceCount);
}

void RQ_Command_rqDrawNonIndexed(char *&qData) {
  RQDrawMode mode = (RQDrawMode)RQ_PopFromQueue<unsigned int>(qData);
  unsigned int first = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int count = RQ_PopFromQueue<unsigned int>(qData);
  if (!count)
    return;
  D3D12_PRIMITIVE_TOPOLOGY_TYPE type;
  D3D12_PRIMITIVE_TOPOLOGY topology;
  TopologyFromRQ(mode, type, topology);
  if (!BindForDraw(type, topology))
    return;
  ID3D12GraphicsCommandList *cmd = d12::Cmd();
#if defined(GTASA_PORT_RESHADE)
  // #6241: the add-ons' draw, which may leave it out
  if (d12::reshadeActive && PortReShadeD3D12Draw(cmd, count, 1, first, 0))
    return;
#endif
  if (mode == RDM_TriFan) {
    D12Slice slice;
    UINT listCount = FanIndices(nullptr, 0, count, slice);
    if (!listCount)
      return;
    BindIndices(slice.gpu, listCount * 2);
    cmd->DrawIndexedInstanced(listCount, 1, 0, first, 0);
  } else if (mode == RDM_Quads) {
    // each quad a fan of four of its own
    D12Slice slice;
    UINT listCount = FanIndices(nullptr, 0, 4, slice);
    BindIndices(slice.gpu, listCount * 2);
    for (unsigned int i = 0; i + 4 <= count; i += 4)
      cmd->DrawIndexedInstanced(listCount, 1, 0, first + i, 0);
  } else
    cmd->DrawInstanced(count, 1, first, 0);
}
