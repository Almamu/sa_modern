// PC: the Direct3D 11 backend's buffers and draws (#6018), after
// rq/metal/RQMTLBuffer.mm (rq/es2/RQES2Buffer.cpp's commands). A buffer is
// made again (immutable, with its data) when it's updated: a draw issued
// before the update still reads the old one, as GL's would; client-side (CPU)
// vertices and indices, which point into the render queue, are copied into
// the frame's geometry ring at the draw. Each attribute is its own vertex
// buffer slot, at the buffer and offset GL's glVertexAttribPointer would have;
// one the shader reads that's disabled reads GL's current value (VAT_Color's
// glVertexAttrib4fv, else 0, 0, 0, 1) from a slot of stride 0. Direct3D has no
// triangle fans: RDM_TriFan and RDM_Quads become triangle lists (from the
// index buffer's copy here), and its 16- and 32-bit indices take 8-bit ones
// widened.
#include <stdlib.h>
#include <string.h>

#include "RQD3D11.h"
#if defined(GTASA_PORT_RESHADE)
#include "../../../../../reshade/reshade_host.h" // #6241: ReShade (embedded)
#endif

float d11ConstantColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};

namespace {

ID3D11Buffer *MakeBuffer(const void *data, unsigned int size, UINT bind) {
  D3D11_BUFFER_DESC desc = {};
  desc.ByteWidth = (size + 15) & ~15u;
  desc.Usage = D3D11_USAGE_IMMUTABLE;
  desc.BindFlags = bind;
  std::vector<unsigned char> padded;
  if (desc.ByteWidth != size) {
    padded.assign(desc.ByteWidth, 0);
    memcpy(D11Data(padded), data, size);
    data = D11Data(padded);
  }
  D3D11_SUBRESOURCE_DATA initial = {data, 0, 0};
  ID3D11Buffer *buffer = nullptr;
  d11::device->CreateBuffer(&desc, &initial, &buffer);
  return buffer;
}

class D11VertexBuffer : public RQVertexBuffer {
public:
  ID3D11Buffer *buffer = nullptr;
  unsigned int size = 0;
  static const void *curCPUBuffer;
  static unsigned int curCPUSize;
  static void *safeCPUBuffer;
  static unsigned int safeCPUSize;
  static unsigned cpuSerial;
  ~D11VertexBuffer() { D11Release(buffer); }
};

const void *D11VertexBuffer::curCPUBuffer;
unsigned int D11VertexBuffer::curCPUSize;
void *D11VertexBuffer::safeCPUBuffer;
unsigned int D11VertexBuffer::safeCPUSize;
unsigned D11VertexBuffer::cpuSerial;

class D11IndexBuffer : public RQIndexBuffer {
public:
  ID3D11Buffer *buffer = nullptr;
  std::vector<unsigned short> indices; // as 16-bit ones: the fans' source
  static const void *curCPUBuffer;
  static unsigned int curCPUSize;
  static void *safeCPUBuffer;
  static unsigned int safeCPUSize;
  D11IndexBuffer(RQIndexBufferFormat f) : RQIndexBuffer(f) {}
  ~D11IndexBuffer() { D11Release(buffer); }
  RQIndexBufferFormat Format() const { return format; }
};

const void *D11IndexBuffer::curCPUBuffer;
unsigned int D11IndexBuffer::curCPUSize;
void *D11IndexBuffer::safeCPUBuffer;
unsigned int D11IndexBuffer::safeCPUSize;

class D11VertexState : public RQVertexState {
public:
  ~D11VertexState() {}
};

D11VertexBuffer *curVertexBuffer;
D11IndexBuffer *curIndexBuffer;
RQVertexBufferDescription activeDesc;
// each attribute's buffer as glVertexAttribPointer took it: a buffer, or NULL
// for the client-side vertices
D11VertexBuffer *attributeBuffers[VAT_MAX];
// the client-side vertices' copy in this frame's ring
unsigned cpuCopySerial = ~0u;
D11Slice cpuCopy;
// perf1 (#6005): the instance data (rqInstanceData): its matrices, kept here
// (the queue's bytes are released after the command), and their copy in this
// frame's ring, made at the first draw that reads them
std::vector<float> instanceMatrices;
unsigned int instanceCount;
D11Slice instanceSlice;
bool instanceSliceStale = true;
// what's bound to the slots
ID3D11Buffer *boundBuffers[VAT_MAX + 1];
UINT boundStrides[VAT_MAX + 1], boundOffsets[VAT_MAX + 1];
D3D11_PRIMITIVE_TOPOLOGY boundTopology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
ID3D11Buffer *boundIndices;
DXGI_FORMAT boundIndexFormat;
UINT boundIndexOffset = ~0u;

// GL's glVertexAttribPointer formats as Direct3D's: a non-normalised integer
// as UNORM or SNORM (scaled back by the shader: RQDXBC.h's b1), three 8- or
// 16-bit components as four (Direct3D has no such formats; the fourth is in
// the stride, or past the buffer's end, which reads 0)
DXGI_FORMAT AttributeFormat(const RQVertexAttributeDescription &attr,
                            unsigned &componentSize) {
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
  if (count < 1 || count > 4)
    return DXGI_FORMAT_UNKNOWN;
  switch (attr.format) {
  case VAF_Float:
    componentSize = 4;
    return floats[count - 1];
  case VAF_Byte:
    componentSize = 1;
    return bytes[count - 1];
  case VAF_UByte:
    componentSize = 1;
    return ubytes[count - 1];
  case VAF_Short:
    componentSize = 2;
    return shorts[count - 1];
  case VAF_UShort:
    componentSize = 2;
    return ushorts[count - 1];
  default:
    return DXGI_FORMAT_UNKNOWN;
  }
}

void BindSlot(unsigned slot, ID3D11Buffer *buffer, UINT stride, UINT offset) {
  if (boundBuffers[slot] == buffer && boundStrides[slot] == stride &&
      boundOffsets[slot] == offset)
    return;
  d11::context->IASetVertexBuffers(slot, 1, &buffer, &stride, &offset);
  boundBuffers[slot] = buffer;
  boundStrides[slot] = stride;
  boundOffsets[slot] = offset;
}

// #6213: room in the geometry ring for everything a draw may write there
// (indexBytes of its own indices, its client-side vertices, its disabled
// attributes' values and its instance matrices, each write aligned to 16),
// made before the first of them. A write that discarded the full ring part
// way through a draw left the draw's earlier writes in the buffer the GPU had
// let go: the draw read its indices, vertices or colour from whatever the
// fresh one held, at each turn of the ring: a flicker where a driver's fresh
// buffer isn't the old one's copy (#6213's report; the laptop's NVIDIA and
// Intel drivers showed none)
void ReserveDraw(UINT indexBytes) {
  UINT bytes = indexBytes + (VAT_MAX + 2) * 16;
  if (D11VertexBuffer::curCPUBuffer)
    bytes += D11VertexBuffer::curCPUSize + 16;
  bytes += VAT_MAX * 16; // each disabled attribute's value
  if (instanceCount)
    bytes += instanceCount * RQ_INSTANCE_STRIDE + 16;
  d11::GeometryReserve(bytes);
}

// the draw's vertex buffers, shader and states on the context; false if it
// can't be drawn
bool BindForDraw(D3D11_PRIMITIVE_TOPOLOGY topology) {
  D11Shader *shader = D11Shader::activeShader;
  if (!shader)
    return false;
  DXGI_FORMAT formats[VAT_MAX];
  float scales[VAT_MAX];
  ID3D11Buffer *buffers[VAT_MAX];
  UINT strides[VAT_MAX], offsets[VAT_MAX];
  for (unsigned i = 0; i < VAT_MAX; i++) {
    formats[i] = DXGI_FORMAT_UNKNOWN;
    scales[i] = 0.0f;
    buffers[i] = nullptr;
    strides[i] = offsets[i] = 0;
    if (!(shader->attributeMask & (1u << i)))
      continue;
    const RQVertexAttributeDescription &attr = activeDesc.attributes[i];
    ID3D11Buffer *buffer = nullptr;
    UINT base = 0;
    unsigned componentSize = 4;
    DXGI_FORMAT format = attr.enabled ? AttributeFormat(attr, componentSize)
                                      : DXGI_FORMAT_UNKNOWN;
    if (format != DXGI_FORMAT_UNKNOWN) {
      if (attributeBuffers[i]) {
        buffer = attributeBuffers[i]->buffer;
      } else if (D11VertexBuffer::curCPUBuffer) {
        if (cpuCopySerial != D11VertexBuffer::cpuSerial ||
            !d11::SliceCurrent(cpuCopy)) {
          cpuCopy = d11::Geometry(D11VertexBuffer::curCPUBuffer,
                                  D11VertexBuffer::curCPUSize);
          cpuCopySerial = D11VertexBuffer::cpuSerial;
        }
        buffer = cpuCopy.buffer;
        base = cpuCopy.offset;
      }
    }
    if (buffer) {
      formats[i] = format;
      scales[i] = dx::DXAttributeScale(attr.format, attr.normalized);
      strides[i] = attr.stride ? attr.stride : attr.count * componentSize;
      buffers[i] = buffer;
      offsets[i] = base + attr.offset;
    } else {
      // GL's current value of a disabled attribute, at every vertex
      static const float defaults[4] = {0.0f, 0.0f, 0.0f, 1.0f};
      D11Slice slice =
          d11::Geometry(i == VAT_Color ? d11ConstantColor : defaults, 16);
      formats[i] = DXGI_FORMAT_R32G32B32A32_FLOAT;
      buffers[i] = slice.buffer;
      offsets[i] = slice.offset;
    }
  }
  // perf1 (#6005): an instanced shader's matrices (a step an instance)
  const bool instanced = (shader->attributeMask >> RQ_INSTANCE_LOCATION) != 0;
  if (instanced) {
    if (!instanceCount)
      return false;
    if (instanceSliceStale || !d11::SliceCurrent(instanceSlice)) {
      instanceSlice = d11::Geometry(D11Data(instanceMatrices),
                                    instanceCount * RQ_INSTANCE_STRIDE);
      instanceSliceStale = false;
    }
  }
  if (!d11::PrepareDraw(shader, formats, scales, instanced))
    return false;
  for (unsigned i = 0; i < VAT_MAX; i++)
    if (buffers[i])
      BindSlot(i, buffers[i], strides[i], offsets[i]);
  if (instanced)
    BindSlot(D11_INSTANCE_SLOT, instanceSlice.buffer, RQ_INSTANCE_STRIDE,
             instanceSlice.offset);
  if (topology != boundTopology) {
    d11::context->IASetPrimitiveTopology(topology);
    boundTopology = topology;
  }
  return true;
}

void BindIndices(ID3D11Buffer *buffer, DXGI_FORMAT format, UINT offset) {
  if (buffer == boundIndices && format == boundIndexFormat &&
      offset == boundIndexOffset)
    return;
  d11::context->IASetIndexBuffer(buffer, format, offset);
  boundIndices = buffer;
  boundIndexFormat = format;
  boundIndexOffset = offset;
}

D3D11_PRIMITIVE_TOPOLOGY TopologyFromRQ(RQDrawMode mode) {
  switch (mode) {
  case RDM_TriStrip:
    return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
  case RDM_Lines:
    return D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
  case RDM_LineStrip:
    return D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
  default:
    return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
  }
}

// an index buffer's data as 16-bit indices
void Widen(RQIndexBufferFormat format, const void *data, unsigned int size,
           std::vector<unsigned short> &out) {
  if (format == IBF_8bit) {
    out.resize(size);
    for (unsigned i = 0; i < size; i++)
      out[i] = ((const unsigned char *)data)[i];
  } else {
    out.resize(size / 2);
    if (size >= 2)
      memcpy(D11Data(out), data, (size / 2) * 2);
  }
}

} // namespace

// a vertex state is bound at its draw again (RQD3D11Device.cpp's own draws
// change the slots)
namespace d11 {
void InvalidateGeometry() {
  memset(boundBuffers, 0, sizeof(boundBuffers));
  boundTopology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
  boundIndices = nullptr;
  boundIndexOffset = ~0u;
}
} // namespace d11

RQVertexBuffer *RQVertexBuffer::RQ_BACKEND_MEMBER(Create)(const void *data,
                                                          unsigned int size) {
  D11VertexBuffer *ret = new D11VertexBuffer();
  curBuffer = ret;
  renderQueue->QueueCommand(rqVertexBufferCreate);
  {
    const D11VertexBuffer *send = ret;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
  ret->Update(data, size);
  return ret;
}

// RQES2Buffer.cpp's: the client-side vertices, which point into the render
// queue, copied to storage of their own
void RQVertexBuffer::RQ_BACKEND_MEMBER(SetSafe)() {
  if (D11VertexBuffer::curCPUBuffer == NULL)
    return;
  if (D11VertexBuffer::safeCPUSize < D11VertexBuffer::curCPUSize) {
    if (D11VertexBuffer::safeCPUBuffer)
      free(D11VertexBuffer::safeCPUBuffer);
    D11VertexBuffer::safeCPUSize = D11VertexBuffer::curCPUSize * 4 / 3;
    D11VertexBuffer::safeCPUBuffer = malloc(D11VertexBuffer::safeCPUSize);
  }
  memcpy(D11VertexBuffer::safeCPUBuffer, D11VertexBuffer::curCPUBuffer,
         D11VertexBuffer::curCPUSize);
  D11VertexBuffer::curCPUBuffer = D11VertexBuffer::safeCPUBuffer;
}

void RQ_Command_rqVertexBufferCreate(char *&qData) {
  RQ_PopFromQueue<D11VertexBuffer *>(qData);
}

void RQ_Command_rqVertexBufferSelect(char *&qData) {
  D11VertexBuffer *buff = RQ_PopFromQueue<D11VertexBuffer *>(qData);
  curVertexBuffer = buff;
  if (buff)
    D11VertexBuffer::curCPUBuffer = NULL;
}

void RQ_Command_rqVertexBufferUpdate(char *&qData) {
  D11VertexBuffer *buff = RQ_PopFromQueue<D11VertexBuffer *>(qData);
  unsigned int size = RQ_PopFromQueue<unsigned int>(qData);
  if (size) {
    const void *dataPtr = RQ_GetDataQueue(qData, size);
    D11Release(buff->buffer);
    buff->buffer = MakeBuffer(dataPtr, size, D3D11_BIND_VERTEX_BUFFER);
    buff->size = size;
  }
}

void RQ_Command_rqVertexBufferCPU(char *&qData) {
  unsigned int size = RQ_PopFromQueue<unsigned int>(qData);
  const void *dataPtr = RQ_GetDataQueue(qData, size);
  D11VertexBuffer::curCPUBuffer = dataPtr;
  D11VertexBuffer::curCPUSize = size;
  D11VertexBuffer::cpuSerial++;
}

void RQ_Command_rqVertexBufferDelete(char *&qData) {
  D11VertexBuffer *buff = RQ_PopFromQueue<D11VertexBuffer *>(qData);
  for (unsigned i = 0; i < VAT_MAX; i++) {
    if (attributeBuffers[i] == buff)
      attributeBuffers[i] = NULL;
    if (buff->buffer && boundBuffers[i] == buff->buffer)
      boundBuffers[i] = nullptr;
  }
  if (curVertexBuffer == buff)
    curVertexBuffer = NULL;
  delete buff;
}

RQIndexBuffer *
RQIndexBuffer::RQ_BACKEND_MEMBER(Create)(RQIndexBufferFormat format,
                                         const void *data, unsigned int size) {
  D11IndexBuffer *ret = new D11IndexBuffer(format);
  curBuffer = ret;
  renderQueue->QueueCommand(rqIndexBufferCreate);
  {
    const D11IndexBuffer *send = ret;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
  ret->Update(data, size);
  return ret;
}

void RQIndexBuffer::RQ_BACKEND_MEMBER(SetSafe)() {
  if (D11IndexBuffer::curCPUBuffer == NULL)
    return;
  if (D11IndexBuffer::safeCPUSize < D11IndexBuffer::curCPUSize) {
    if (D11IndexBuffer::safeCPUBuffer)
      free(D11IndexBuffer::safeCPUBuffer);
    D11IndexBuffer::safeCPUSize = D11IndexBuffer::curCPUSize * 4 / 3;
    D11IndexBuffer::safeCPUBuffer = malloc(D11IndexBuffer::safeCPUSize);
  }
  memcpy(D11IndexBuffer::safeCPUBuffer, D11IndexBuffer::curCPUBuffer,
         D11IndexBuffer::curCPUSize);
  D11IndexBuffer::curCPUBuffer = D11IndexBuffer::safeCPUBuffer;
}

void RQ_Command_rqIndexBufferCreate(char *&qData) {
  RQ_PopFromQueue<D11IndexBuffer *>(qData);
}

void RQ_Command_rqIndexBufferSelect(char *&qData) {
  curIndexBuffer = RQ_PopFromQueue<D11IndexBuffer *>(qData);
  D11IndexBuffer::curCPUBuffer = NULL;
}

void RQ_Command_rqIndexBufferUpdate(char *&qData) {
  D11IndexBuffer *buff = RQ_PopFromQueue<D11IndexBuffer *>(qData);
  unsigned int size = RQ_PopFromQueue<unsigned int>(qData);
  if (size) {
    const void *dataPtr = RQ_GetDataQueue(qData, size);
    Widen(buff->Format(), dataPtr, size, buff->indices);
    D11Release(buff->buffer);
    if (!buff->indices.empty())
      buff->buffer =
          MakeBuffer(D11Data(buff->indices), (unsigned)buff->indices.size() * 2,
                     D3D11_BIND_INDEX_BUFFER);
  }
}

void RQ_Command_rqIndexBufferCPU(char *&qData) {
  unsigned int size = RQ_PopFromQueue<unsigned int>(qData);
  const void *dataPtr = RQ_GetDataQueue(qData, size);
  D11IndexBuffer::curCPUBuffer = dataPtr;
  D11IndexBuffer::curCPUSize = size;
}

void RQ_Command_rqIndexBufferDelete(char *&qData) {
  D11IndexBuffer *buff = RQ_PopFromQueue<D11IndexBuffer *>(qData);
  if (curIndexBuffer == buff)
    curIndexBuffer = NULL;
  if (buff->buffer && boundIndices == buff->buffer)
    boundIndices = nullptr;
  delete buff;
}

RQVertexState *
RQVertexState::RQ_BACKEND_MEMBER(Create)(RQVertexBuffer *vBuffer,
                                         RQIndexBuffer *iBuffer,
                                         RQVertexBufferDescription *usingDesc) {
  D11VertexState *newState = new D11VertexState();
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
  RQ_PopFromQueue<D11VertexState *>(qData);
  RQ_PopFromQueue<D11VertexBuffer *>(qData);
  RQ_PopFromQueue<D11IndexBuffer *>(qData);
  RQ_GetFromQueue<RQVertexBufferDescription>(qData);
}

void RQ_Command_rqVertexStateApply(char *&qData) {
  RQ_PopFromQueue<D11VertexState *>(qData);
}

void RQ_Command_rqVertexStateDelete(char *&qData) {
  D11VertexState *state = RQ_PopFromQueue<D11VertexState *>(qData);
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
         D11VertexBuffer::curCPUBuffer || !activeDesc.attributes[i].enabled))
      attributeBuffers[i] =
          D11VertexBuffer::curCPUBuffer ? NULL : curVertexBuffer;
  }
  activeDesc = desc;
}

namespace {

// rqDrawIndexed's draw, at instances matrices of the instance data
// (rqDrawIndexedInstanced's), or none (rqDrawIndexed's: 0)
void DrawIndexed(char *&qData, unsigned int instances) {
  RQDrawMode mode = (RQDrawMode)RQ_PopFromQueue<unsigned int>(qData);
  unsigned int count = RQ_PopFromQueue<unsigned int>(qData);
  u_native off = (u_native)RQ_PopFromQueue<char *>(qData);
  if (!count)
    return;
  // RQES2Buffer.cpp's quads: every quad from the same place, count bytes past
  // the offset (Android's bug, kept)
  unsigned int first = mode == RDM_Quads ? 4 : count;
  off += mode == RDM_Quads ? count : 0;
  // the offset in the buffer's own indices (an 8-bit buffer's are 16-bit
  // here)
  const bool cpu = D11IndexBuffer::curCPUBuffer != NULL;
  const unsigned short *indices = nullptr;
  std::vector<unsigned short> widened;
  ID3D11Buffer *indexBuffer = nullptr;
  UINT indexOffset = 0;
  if (curIndexBuffer && !cpu) {
    const size_t at =
        curIndexBuffer->Format() == IBF_8bit ? (size_t)off : (size_t)off / 2;
    if (!curIndexBuffer->buffer || at + first > curIndexBuffer->indices.size())
      return;
    indices = D11Data(curIndexBuffer->indices) + at;
    indexBuffer = curIndexBuffer->buffer;
    indexOffset = (UINT)at * 2;
  } else if (cpu) {
    if (curIndexBuffer && curIndexBuffer->Format() == IBF_8bit) {
      Widen(IBF_8bit, (const char *)D11IndexBuffer::curCPUBuffer + off, first,
            widened);
      indices = D11Data(widened);
    } else
      indices =
          (const unsigned short *)((const char *)D11IndexBuffer::curCPUBuffer +
                                   (off & ~(u_native)1));
  } else
    return;
  unsigned drawCount = first;
  D11Slice slice;
  ReserveDraw(mode == RDM_TriFan || mode == RDM_Quads
                  ? (first >= 3 ? (first - 2) * 3 * 2 : 0)
                  : (!indexBuffer ? first * 2 : 0));
  if (mode == RDM_TriFan || mode == RDM_Quads) {
    // the fan as a list: (0, i, i + 1)
    if (first < 3)
      return;
    drawCount = (first - 2) * 3;
    std::vector<unsigned short> list;
    list.reserve(drawCount);
    for (unsigned i = 1; i + 1 < first; i++) {
      list.push_back(indices[0]);
      list.push_back(indices[i]);
      list.push_back(indices[i + 1]);
    }
    slice = d11::Geometry(D11Data(list), drawCount * 2);
  } else if (!indexBuffer) {
    // client-side indices: copied into the ring
    slice = d11::Geometry(indices, first * 2);
  }
  if (!BindForDraw(TopologyFromRQ(mode)))
    return;
  if (slice.buffer)
    BindIndices(slice.buffer, DXGI_FORMAT_R16_UINT, slice.offset);
  else
    BindIndices(indexBuffer, DXGI_FORMAT_R16_UINT, indexOffset);
  // the quads' instances as RQMTLBuffer.mm's: each of the count's draws of
  // the same quad
  const unsigned int draws = mode == RDM_Quads ? (count + 3) / 4 : 1;
#if defined(GTASA_PORT_RESHADE)
  // #6241: the add-ons' draw_indexed, which may leave the draw out
  if (d11::reshadeActive &&
      PortReShadeD3D11DrawIndexed(drawCount, instances ? instances : draws, 0,
                                  0, 0))
    return;
#endif
  if (!instances) {
    if (draws == 1)
      d11::context->DrawIndexed(drawCount, 0, 0);
    else
      d11::context->DrawIndexedInstanced(drawCount, draws, 0, 0, 0);
    return;
  }
  // perf1 (#6005): drawn at every matrix
  for (unsigned int i = 0; i < draws; i++)
    d11::context->DrawIndexedInstanced(drawCount, instances, 0, 0, 0);
}

} // namespace

void RQ_Command_rqDrawIndexed(char *&qData) { DrawIndexed(qData, 0); }

// perf1 (#6005): the instance data, for the instanced draws after it
void RQ_Command_rqInstanceData(char *&qData) {
  unsigned int count = RQ_PopFromQueue<unsigned int>(qData);
  const float *matrices =
      (const float *)RQ_GetDataQueue(qData, count * RQ_INSTANCE_STRIDE);
  instanceMatrices.assign(matrices, matrices + count * 16);
  instanceCount = count;
  instanceSliceStale = true;
}

// perf1 (#6005): rqDrawIndexed's draw at each of the instance data's matrices
// (a SHADERFLAG_INSTANCED shader's)
void RQ_Command_rqDrawIndexedInstanced(char *&qData) {
  // with no instance data, BindForDraw draws nothing
  DrawIndexed(qData, instanceCount);
}

void RQ_Command_rqDrawNonIndexed(char *&qData) {
  RQDrawMode mode = (RQDrawMode)RQ_PopFromQueue<unsigned int>(qData);
  unsigned int first = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int count = RQ_PopFromQueue<unsigned int>(qData);
  if (!count)
    return;
  if (mode == RDM_TriFan || mode == RDM_Quads) {
    // a fan (or each quad's four, a fan of its own) as a list of 32-bit
    // indices
    std::vector<unsigned> list;
    if (mode == RDM_TriFan) {
      for (unsigned i = 1; i + 1 < count; i++) {
        list.push_back(first);
        list.push_back(first + i);
        list.push_back(first + i + 1);
      }
    } else {
      for (unsigned q = 0; q + 4 <= count; q += 4) {
        unsigned b = first + q;
        const unsigned quad[6] = {b, b + 1, b + 2, b, b + 2, b + 3};
        list.insert(list.end(), quad, quad + 6);
      }
    }
    if (list.empty())
      return;
    ReserveDraw((UINT)list.size() * sizeof(unsigned));
    D11Slice slice =
        d11::Geometry(D11Data(list), (UINT)list.size() * sizeof(unsigned));
    if (!slice.buffer || !BindForDraw(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST))
      return;
    BindIndices(slice.buffer, DXGI_FORMAT_R32_UINT, slice.offset);
#if defined(GTASA_PORT_RESHADE)
    // #6241: the add-ons' draw (the fan's or quads' list is the backend's)
    if (d11::reshadeActive && PortReShadeD3D11Draw(count, 1, first, 0))
      return;
#endif
    d11::context->DrawIndexed((UINT)list.size(), 0, 0);
    return;
  }
  ReserveDraw(0);
  if (!BindForDraw(TopologyFromRQ(mode)))
    return;
#if defined(GTASA_PORT_RESHADE)
  // #6241: the add-ons' draw, which may leave it out
  if (d11::reshadeActive && PortReShadeD3D11Draw(count, 1, first, 0))
    return;
#endif
  d11::context->Draw(count, first);
}
