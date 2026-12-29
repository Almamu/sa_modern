// PC: the Direct3D 12 backend's render states (#6019), after
// rq/vulkan/RQVKState.cpp (rq/es2/RQES2State.cpp's commands): GL's state kept
// as GL has it, in Direct3D 12's terms, and at each draw the pipeline state for
// the shader, the input layout, the topology type, the target's formats and
// what Direct3D 12 has no dynamic state for (the blend, depth, stencil,
// culling, winding and depth bias), made once, then cached; the viewport, the
// scissor and the stencil reference are set on the command list when they
// change. Every pipeline state has the one root signature (RQD3D12.h), whose
// arguments are set only when they differ from the bound ones.
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>

#include "../../../../../platform/platform.h"
#include "../../../../../platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "RQD3D12.h"

// defined in rq/RenderQueue.cpp
unsigned long long RQ_Nanoseconds();

namespace {

// GL's state, as RQES2State.cpp sets it, from GL's defaults
struct GLState {
  bool blend = false;
  D3D12_BLEND src = D3D12_BLEND_ONE, dst = D3D12_BLEND_ZERO;
  D3D12_BLEND srcAlpha = D3D12_BLEND_ONE, dstAlpha = D3D12_BLEND_ZERO;
  // rqColorWriteMask's channels: D3D9's bits are Direct3D 12's (red 1, green 2,
  // blue 4, alpha 8)
  UINT8 colorWriteMask = 0xf;
  bool alphaToCoverage = false; // #5749: rqAlphaToCoverage
  bool depthTest = false, depthWrite = true;
  D3D12_COMPARISON_FUNC depthOp = D3D12_COMPARISON_FUNC_LESS;
  bool stencil = false;
  D3D12_COMPARISON_FUNC stencilOp = D3D12_COMPARISON_FUNC_ALWAYS;
  uint32_t stencilRef = 0, stencilMask = 0xffffffff,
           stencilWriteMask = 0xffffffff;
  D3D12_STENCIL_OP fail = D3D12_STENCIL_OP_KEEP,
                   depthFail = D3D12_STENCIL_OP_KEEP,
                   pass = D3D12_STENCIL_OP_KEEP;
  bool cullEnabled = false, cullDisabled = false;
  RQCullMode cullMode = RCM_None;
  RQWindingOrder winding = WO_CCW;
  bool depthBias = false;
  int viewport[4] = {0, 0, 640, 480};
  bool scissor = false;
  int scissorRect[4] = {0, 0, 0, 0};
};

GLState state;
// the viewport, scissor and stencil reference to set on the command list
bool dynamicDirty = true;

// what a pipeline state is made of apart from its shader: its key, compared and
// hashed byte for byte (cleared before it's filled)
struct PipelineState {
  unsigned char topologyType; // D3D12_PRIMITIVE_TOPOLOGY_TYPE
  unsigned char
      formats[d12::SCALE_COUNT - 4]; // each VAT_ location's DXGI_FORMAT
  unsigned char instanced;
  unsigned char colorFormat, hasDepth, samples;
  unsigned char blend, src, dst, srcAlpha, dstAlpha, writeMask, alphaToCoverage;
  unsigned char depthTest, depthWrite, depthOp;
  unsigned char stencil, stencilOp, fail, depthFail, pass, stencilRead,
      stencilWrite;
  unsigned char cull, frontCCW, depthBias;
};

std::map<std::string, ID3D12PipelineState *> pipelines;

// the pipeline states on disk (ID3D12PipelineLibrary, where the driver has
// it): the cache folder's d3d12/pipelines.bin, loaded as the device opens and
// saved when it has grown (at the swap, at most every 300 frames) and at the
// end, as rq/vulkan's pipeline cache (RQVKCache.cpp). A pipeline state is
// stored under the hash of its key; one the library has is loaded rather than
// compiled. A library of another driver or GPU is dropped and made again
ID3D12PipelineLibrary *library;
std::vector<char> libraryData; // the loaded blob, which the library reads
bool libraryGrew;
std::string libraryPath;

void PipelineName(const std::string &key, wchar_t name[17]) {
  unsigned long long hash = 14695981039346656037ull;
  for (size_t i = 0; i < key.size(); i++)
    hash = (hash ^ (unsigned char)key[i]) * 1099511628211ull;
  for (int i = 15; i >= 0; i--, hash >>= 4)
    name[i] = L"0123456789abcdef"[hash & 15];
  name[16] = 0;
}

// #5827's cache of the pipeline states the draws found lately, by the hash of
// their shader and state (rq/vulkan's DrawPipelineSlot)
struct DrawPipelineEntry {
  unsigned shaderId;
  PipelineState st;
  ID3D12PipelineState *pipeline; // NULL: empty
};
const unsigned kDrawPipelineSlots = 64;
DrawPipelineEntry drawPipelines[kDrawPipelineSlots];

DrawPipelineEntry &DrawPipelineSlot(unsigned shaderId,
                                    const PipelineState &st) {
  unsigned hash = 2166136261u;
  const unsigned char *bytes = (const unsigned char *)&shaderId;
  for (size_t i = 0; i < sizeof(shaderId); i++)
    hash = (hash ^ bytes[i]) * 16777619u;
  bytes = (const unsigned char *)&st;
  for (size_t i = 0; i < sizeof(st); i++)
    hash = (hash ^ bytes[i]) * 16777619u;
  return drawPipelines[hash % kDrawPipelineSlots];
}

// the command list's bound state (InvalidateState forgets it)
struct Bound {
  bool rootSignature;
  ID3D12PipelineState *pipeline;
  D3D12_PRIMITIVE_TOPOLOGY topology;
  D3D12_GPU_VIRTUAL_ADDRESS uniforms;
  float scales[d12::SCALE_COUNT];
  bool scalesValid;
  UINT64 views[3], samplers[3];
};
Bound bound;

ID3D12PipelineState *MakePipeline(const D12Shader *shader,
                                  const PipelineState &st,
                                  const std::string &key) {
  D3D12_INPUT_ELEMENT_DESC elements[d12::SCALE_COUNT];
  UINT count = 0;
  for (unsigned i = 0; i < VAT_MAX; i++) {
    if (st.formats[i] == DXGI_FORMAT_UNKNOWN)
      continue;
    D3D12_INPUT_ELEMENT_DESC &e = elements[count++];
    e.SemanticName = "TEXCOORD"; // SPIRV-Cross's: TEXCOORD<location>
    e.SemanticIndex = i;
    e.Format = (DXGI_FORMAT)st.formats[i];
    e.InputSlot = i;
    e.AlignedByteOffset = 0;
    e.InputSlotClass = D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
    e.InstanceDataStepRate = 0;
  }
  if (st.instanced)
    // perf1 (#6005): the object matrix's columns, an instance's 64 bytes
    for (unsigned c = 0; c < RQ_INSTANCE_COLUMNS; c++) {
      D3D12_INPUT_ELEMENT_DESC &e = elements[count++];
      e.SemanticName = "TEXCOORD";
      e.SemanticIndex = RQ_INSTANCE_LOCATION + c;
      e.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
      e.InputSlot = RQ_INSTANCE_LOCATION;
      e.AlignedByteOffset = c * 16;
      e.InputSlotClass = D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA;
      e.InstanceDataStepRate = 1;
    }
  D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};
  desc.pRootSignature = d12::rootSignature;
  desc.VS = shader->vertex;
  desc.PS = shader->pixel;
  desc.BlendState.AlphaToCoverageEnable = st.alphaToCoverage;
  D3D12_RENDER_TARGET_BLEND_DESC &blend = desc.BlendState.RenderTarget[0];
  blend.BlendEnable = st.blend;
  blend.SrcBlend = (D3D12_BLEND)(st.blend ? st.src : D3D12_BLEND_ONE);
  blend.DestBlend = (D3D12_BLEND)(st.blend ? st.dst : D3D12_BLEND_ZERO);
  blend.BlendOp = D3D12_BLEND_OP_ADD;
  blend.SrcBlendAlpha = (D3D12_BLEND)(st.blend ? st.srcAlpha : D3D12_BLEND_ONE);
  blend.DestBlendAlpha =
      (D3D12_BLEND)(st.blend ? st.dstAlpha : D3D12_BLEND_ZERO);
  blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
  blend.LogicOp = D3D12_LOGIC_OP_NOOP;
  blend.RenderTargetWriteMask = st.writeMask;
  desc.SampleMask = 0xffffffff;
  D3D12_RASTERIZER_DESC &raster = desc.RasterizerState;
  raster.FillMode = D3D12_FILL_MODE_SOLID;
  raster.CullMode = (D3D12_CULL_MODE)st.cull;
  raster.FrontCounterClockwise = st.frontCCW;
  // glPolygonOffset(-0.15625, -0.015625) (RQES2Misc.cpp's rqInit): the factor
  // is the slope's; the units, a sixty-fourth of the depth's smallest step, is
  // nothing in Direct3D's whole steps (as in Vulkan's)
  raster.DepthBias = 0;
  raster.SlopeScaledDepthBias = st.depthBias ? -0.15625f : 0.0f;
  raster.DepthBiasClamp = 0.0f;
  raster.DepthClipEnable = TRUE;
  D3D12_DEPTH_STENCIL_DESC &depth = desc.DepthStencilState;
  depth.DepthEnable = st.hasDepth && st.depthTest;
  depth.DepthWriteMask =
      st.depthWrite ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
  depth.DepthFunc = (D3D12_COMPARISON_FUNC)st.depthOp;
  // GL's depth test off writes no depth either
  if (!depth.DepthEnable) {
    depth.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    depth.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
  }
  depth.StencilEnable = st.hasDepth && st.stencil;
  depth.StencilReadMask = st.stencilRead;
  depth.StencilWriteMask = st.stencilWrite;
  depth.FrontFace.StencilFailOp = (D3D12_STENCIL_OP)st.fail;
  depth.FrontFace.StencilDepthFailOp = (D3D12_STENCIL_OP)st.depthFail;
  depth.FrontFace.StencilPassOp = (D3D12_STENCIL_OP)st.pass;
  depth.FrontFace.StencilFunc = (D3D12_COMPARISON_FUNC)st.stencilOp;
  depth.BackFace = depth.FrontFace;
  desc.InputLayout.pInputElementDescs = elements;
  desc.InputLayout.NumElements = count;
  desc.IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;
  desc.PrimitiveTopologyType = (D3D12_PRIMITIVE_TOPOLOGY_TYPE)st.topologyType;
  desc.NumRenderTargets = 1;
  desc.RTVFormats[0] = (DXGI_FORMAT)st.colorFormat;
  desc.DSVFormat =
      st.hasDepth ? DXGI_FORMAT_D24_UNORM_S8_UINT : DXGI_FORMAT_UNKNOWN;
  desc.SampleDesc.Count = st.samples;
  ID3D12PipelineState *pipeline = nullptr;
  wchar_t name[17];
  PipelineName(key, name);
  if (library &&
      SUCCEEDED(library->LoadGraphicsPipeline(
          name, &desc, __uuidof(ID3D12PipelineState), (void **)&pipeline)))
    return pipeline;
  unsigned long long start = RQ_Nanoseconds();
  HRESULT result = d12::device->CreateGraphicsPipelineState(
      &desc, __uuidof(ID3D12PipelineState), (void **)&pipeline);
  if (SUCCEEDED(result) && library &&
      SUCCEEDED(library->StorePipeline(name, pipeline)))
    libraryGrew = true;
  d12::stats.pipelines++;
  if (FAILED(result)) {
    PortLogWarn("renderer: Direct3D 12: the pipeline state of the shader of "
                "flags 0x%08x can't be made (%s): its draws are skipped\n",
                shader->flags, d12::ResultText(result));
    return nullptr;
  }
  if (d12::statsEnabled)
    PortLogInfo("d3d12stats: pipeline state of flags 0x%08x made at its draw "
                "(%.2f ms)\n",
                shader->flags, (RQ_Nanoseconds() - start) / 1e6);
  return pipeline;
}

void SetDynamicState(ID3D12GraphicsCommandList *cmd) {
  unsigned width, height;
  d12::TargetSize(d12::currentTarget, width, height);
  D3D12_VIEWPORT viewport = {(float)state.viewport[0],
                             (float)state.viewport[1],
                             (float)state.viewport[2],
                             (float)state.viewport[3],
                             0.0f,
                             1.0f};
  cmd->RSSetViewports(1, &viewport);
  // the scissor's rectangle, or the target's when it's off, inside the target
  int x0 = 0, y0 = 0, x1 = width, y1 = height;
  if (state.scissor) {
    x0 = state.scissorRect[0] > 0 ? state.scissorRect[0] : 0;
    y0 = state.scissorRect[1] > 0 ? state.scissorRect[1] : 0;
    x1 = state.scissorRect[0] + state.scissorRect[2];
    y1 = state.scissorRect[1] + state.scissorRect[3];
    if (x1 > (int)width)
      x1 = width;
    if (y1 > (int)height)
      y1 = height;
    if (x1 < x0)
      x1 = x0;
    if (y1 < y0)
      y1 = y0;
  }
  D3D12_RECT scissor = {x0, y0, x1, y1};
  cmd->RSSetScissorRects(1, &scissor);
  cmd->OMSetStencilRef(state.stencilRef & 0xff);
}

D3D12_BLEND FactorFromRQ(RQBlendFactor factor) {
  switch (factor) {
  case RBF_Zero:
    return D3D12_BLEND_ZERO;
  case RBF_One:
    return D3D12_BLEND_ONE;
  case RBF_SrcColor:
    return D3D12_BLEND_SRC_COLOR;
  case RBF_InvSrcColor:
    return D3D12_BLEND_INV_SRC_COLOR;
  case RBF_SrcAlpha:
    return D3D12_BLEND_SRC_ALPHA;
  case RBF_InvSrcAlpha:
    return D3D12_BLEND_INV_SRC_ALPHA;
  case RBF_DstAlpha:
    return D3D12_BLEND_DEST_ALPHA;
  case RBF_InvDstAlpha:
    return D3D12_BLEND_INV_DEST_ALPHA;
  case RBF_DstColor:
    return D3D12_BLEND_DEST_COLOR;
  case RBF_InvDstColor:
    return D3D12_BLEND_INV_DEST_COLOR;
  }
  return D3D12_BLEND_ZERO;
}

// a colour factor as the alpha channel's: Direct3D 12 takes no *_COLOR factor
// for alpha (Vulkan and GL read its alpha)
D3D12_BLEND AlphaFactor(D3D12_BLEND factor) {
  switch (factor) {
  case D3D12_BLEND_SRC_COLOR:
    return D3D12_BLEND_SRC_ALPHA;
  case D3D12_BLEND_INV_SRC_COLOR:
    return D3D12_BLEND_INV_SRC_ALPHA;
  case D3D12_BLEND_DEST_COLOR:
    return D3D12_BLEND_DEST_ALPHA;
  case D3D12_BLEND_INV_DEST_COLOR:
    return D3D12_BLEND_INV_DEST_ALPHA;
  default:
    return factor;
  }
}

D3D12_COMPARISON_FUNC CompareFromRQ(RQDepthFunc func) {
  switch (func) {
  case RDF_Never:
    return D3D12_COMPARISON_FUNC_NEVER;
  case RDF_Less:
    return D3D12_COMPARISON_FUNC_LESS;
  case RDF_Equal:
    return D3D12_COMPARISON_FUNC_EQUAL;
  case RDF_LEqual:
    return D3D12_COMPARISON_FUNC_LESS_EQUAL;
  case RDF_Greater:
    return D3D12_COMPARISON_FUNC_GREATER;
  case RDF_NEqual:
    return D3D12_COMPARISON_FUNC_NOT_EQUAL;
  case RDF_GEqual:
    return D3D12_COMPARISON_FUNC_GREATER_EQUAL;
  case RDF_Always:
    return D3D12_COMPARISON_FUNC_ALWAYS;
  }
  return D3D12_COMPARISON_FUNC_ALWAYS;
}

D3D12_STENCIL_OP StencilOpFromRQ(RQStencilOp op) {
  switch (op) {
  case RSO_Keep:
    return D3D12_STENCIL_OP_KEEP;
  case RSO_Zero:
    return D3D12_STENCIL_OP_ZERO;
  case RSO_Replace:
    return D3D12_STENCIL_OP_REPLACE;
  case RSO_IncrSat:
    return D3D12_STENCIL_OP_INCR_SAT;
  case RSO_DecrSat:
    return D3D12_STENCIL_OP_DECR_SAT;
  case RSO_Invert:
    return D3D12_STENCIL_OP_INVERT;
  case RSO_Incr:
    return D3D12_STENCIL_OP_INCR;
  case RSO_Decr:
    return D3D12_STENCIL_OP_DECR;
  }
  return D3D12_STENCIL_OP_KEEP;
}

} // namespace

namespace d12 {

ID3D12RootSignature *rootSignature;

bool MakeRootSignature() {
  D3D12_DESCRIPTOR_RANGE ranges[6];
  D3D12_ROOT_PARAMETER params[ROOT_COUNT] = {};
  params[ROOT_UNIFORMS].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
  params[ROOT_UNIFORMS].Descriptor.ShaderRegister = 0;
  params[ROOT_UNIFORMS].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  params[ROOT_SCALES].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  params[ROOT_SCALES].Constants.ShaderRegister = 1;
  params[ROOT_SCALES].Constants.Num32BitValues = SCALE_COUNT;
  params[ROOT_SCALES].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
  for (unsigned i = 0; i < 6; i++) {
    // t1-t3 and s1-s3: a texture unit's binding is its unit + 1 (#6018)
    D3D12_DESCRIPTOR_RANGE &range = ranges[i];
    range.RangeType = i < 3 ? D3D12_DESCRIPTOR_RANGE_TYPE_SRV
                            : D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 1 + i % 3;
    range.RegisterSpace = 0;
    range.OffsetInDescriptorsFromTableStart = 0;
    D3D12_ROOT_PARAMETER &param = params[ROOT_TEXTURES + i];
    param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    param.DescriptorTable.NumDescriptorRanges = 1;
    param.DescriptorTable.pDescriptorRanges = &range;
    param.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  }
  D3D12_ROOT_SIGNATURE_DESC desc = {};
  desc.NumParameters = ROOT_COUNT;
  desc.pParameters = params;
  desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT |
               D3D12_ROOT_SIGNATURE_FLAG_DENY_HULL_SHADER_ROOT_ACCESS |
               D3D12_ROOT_SIGNATURE_FLAG_DENY_DOMAIN_SHADER_ROOT_ACCESS |
               D3D12_ROOT_SIGNATURE_FLAG_DENY_GEOMETRY_SHADER_ROOT_ACCESS;
  ID3DBlob *blob = nullptr, *error = nullptr;
  HRESULT result = serializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1,
                                          &blob, &error);
  if (FAILED(result)) {
    PortLogError("renderer: Direct3D 12: the root signature: %s\n",
                 error ? (const char *)error->GetBufferPointer()
                       : ResultText(result));
    if (error)
      error->Release();
    return false;
  }
  result = device->CreateRootSignature(
      0, blob->GetBufferPointer(), blob->GetBufferSize(),
      __uuidof(ID3D12RootSignature), (void **)&rootSignature);
  blob->Release();
  return SUCCEEDED(result);
}

void PipelineCacheInit() {
  ID3D12Device1 *device1 = nullptr;
  if (FAILED(
          device->QueryInterface(__uuidof(ID3D12Device1), (void **)&device1)))
    return;
  const char *folder = PortCacheDirectory();
  if (folder && *folder) {
    std::string d3d12Folder = std::string(folder) + "/d3d12";
    _mkdir(folder);
    _mkdir(d3d12Folder.c_str());
    libraryPath = d3d12Folder + "/pipelines.bin";
    if (FILE *file = fopen(libraryPath.c_str(), "rb")) {
      fseek(file, 0, SEEK_END);
      long size = ftell(file);
      fseek(file, 0, SEEK_SET);
      if (size > 0) {
        libraryData.resize(size);
        if (fread(&libraryData[0], 1, size, file) != (size_t)size)
          libraryData.clear();
      }
      fclose(file);
    }
  }
  HRESULT result =
      libraryData.empty()
          ? E_FAIL
          : device1->CreatePipelineLibrary(&libraryData[0], libraryData.size(),
                                           __uuidof(ID3D12PipelineLibrary),
                                           (void **)&library);
  if (FAILED(result)) {
    // none yet, or another driver's: an empty one
    libraryData.clear();
    library = nullptr;
    if (FAILED(device1->CreatePipelineLibrary(
            nullptr, 0, __uuidof(ID3D12PipelineLibrary), (void **)&library)))
      library = nullptr;
  }
  device1->Release();
  if (statsEnabled)
    PortLogInfo("d3d12stats: pipeline library %s (%u bytes)\n",
                library ? "open" : "not supported",
                (unsigned)libraryData.size());
}

void PipelineCacheSave(int frame, bool force) {
  if (!library || !libraryGrew || libraryPath.empty() ||
      (!force && frame % 300 != 0))
    return;
  SIZE_T size = library->GetSerializedSize();
  std::vector<char> blob(size);
  if (!size || FAILED(library->Serialize(&blob[0], size)))
    return;
  std::string temporary = libraryPath + ".new";
  if (FILE *file = fopen(temporary.c_str(), "wb")) {
    bool written = fwrite(&blob[0], 1, size, file) == size;
    fclose(file);
    if (written) {
      remove(libraryPath.c_str());
      rename(temporary.c_str(), libraryPath.c_str());
    }
  }
  libraryGrew = false;
}

void InvalidateState() {
  dynamicDirty = true;
  memset(&bound, 0, sizeof(bound));
  bound.topology = D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
}

bool PrepareDraw(D12Shader *shader, D3D12_PRIMITIVE_TOPOLOGY_TYPE type,
                 const DXGI_FORMAT *formats, bool instanced,
                 const float *scales) {
  if (!shader || !shader->vertex.pShaderBytecode || state.viewport[2] <= 0 ||
      state.viewport[3] <= 0)
    return false;
  // GL's culling of both faces draws nothing, which Direct3D can't ask for
  bool culling = state.cullMode != RCM_None && !state.cullDisabled;
  if (culling && state.cullMode == RCM_All)
    return false;
  D12Resource *color = TargetColor(currentTarget);
  D12Resource *depthResource = TargetDepth(currentTarget);
  if (!color->resource)
    return false;
  PipelineState st;
  memset(&st, 0, sizeof(st));
  st.topologyType = (unsigned char)type;
  for (unsigned i = 0; i < VAT_MAX; i++)
    st.formats[i] = (unsigned char)formats[i];
  st.instanced = instanced;
  st.colorFormat = (unsigned char)color->format;
  st.hasDepth = depthResource != nullptr;
  st.samples = (unsigned char)color->samples;
  st.blend = state.blend;
  if (state.blend) {
    st.src = (unsigned char)state.src;
    st.dst = (unsigned char)state.dst;
    st.srcAlpha = (unsigned char)state.srcAlpha;
    st.dstAlpha = (unsigned char)state.dstAlpha;
  }
  st.writeMask = state.colorWriteMask;
  st.alphaToCoverage = state.alphaToCoverage && color->samples > 1;
  st.depthTest = state.depthTest;
  st.depthWrite = state.depthWrite;
  st.depthOp = (unsigned char)state.depthOp;
  st.stencil = state.stencil;
  if (state.stencil) {
    st.stencilOp = (unsigned char)state.stencilOp;
    st.fail = (unsigned char)state.fail;
    st.depthFail = (unsigned char)state.depthFail;
    st.pass = (unsigned char)state.pass;
    st.stencilRead = (unsigned char)state.stencilMask;
    st.stencilWrite = (unsigned char)state.stencilWriteMask;
  }
  st.cull =
      (unsigned char)(!culling                      ? D3D12_CULL_MODE_NONE
                      : state.cullMode == RCM_Front ? D3D12_CULL_MODE_FRONT
                                                    : D3D12_CULL_MODE_BACK);
  // GL's counter-clockwise front faces are clockwise ones here, as in
  // rq/vulkan's (the images keep GL's rows: RQD3D12.h)
  st.frontCCW = state.winding != WO_CCW;
  st.depthBias = state.depthBias;

  DrawPipelineEntry &cached = DrawPipelineSlot(shader->id, st);
  ID3D12PipelineState *pipeline;
  // a state cache: the bytes compared on purpose
  // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
  if (cached.pipeline && cached.shaderId == shader->id &&
      memcmp(&cached.st, &st, sizeof(st)) == 0)
    pipeline = cached.pipeline;
  else {
    std::string key((const char *)&shader->id, sizeof(shader->id));
    key.append((const char *)&st, sizeof(st));
    std::map<std::string, ID3D12PipelineState *>::iterator found =
        pipelines.find(key);
    if (found == pipelines.end())
      found =
          pipelines.insert(std::make_pair(key, MakePipeline(shader, st, key)))
              .first;
    pipeline = found->second;
    if (!pipeline)
      return false;
    cached.shaderId = shader->id;
    memcpy(&cached.st, &st, sizeof(st));
    cached.pipeline = pipeline;
  }

  PrepareTextures(shader->samplerMask);
  BindTarget();
  ID3D12GraphicsCommandList *cmd = Cmd();
  if (!bound.rootSignature) {
    cmd->SetGraphicsRootSignature(rootSignature);
    bound.rootSignature = true;
  }
  if (pipeline != bound.pipeline) {
    cmd->SetPipelineState(pipeline);
    bound.pipeline = pipeline;
  }
  if (dynamicDirty) {
    SetDynamicState(cmd);
    dynamicDirty = false;
  }
  // the shader's uniforms (copied into the frame's ring when they've changed)
  if (!shader->block.empty()) {
    if (shader->blockDirty || shader->blockFrame != d12FrameSerial) {
      D12Slice slice = Allocate(shader->block.size(),
                                D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT);
      memcpy(slice.mapped, &shader->block[0], shader->block.size());
      shader->blockAddress = slice.gpu;
      shader->blockFrame = d12FrameSerial;
      shader->blockDirty = false;
    }
    if (bound.uniforms != shader->blockAddress) {
      cmd->SetGraphicsRootConstantBufferView(ROOT_UNIFORMS,
                                             shader->blockAddress);
      bound.uniforms = shader->blockAddress;
    }
  }
  if (!bound.scalesValid ||
      memcmp(bound.scales, scales, sizeof(bound.scales)) != 0) {
    cmd->SetGraphicsRoot32BitConstants(ROOT_SCALES, SCALE_COUNT, scales, 0);
    memcpy(bound.scales, scales, sizeof(bound.scales));
    bound.scalesValid = true;
  }
  // the textures' tables, every slot bound (a black texture's in an empty
  // one): the root signature's tables are read whether the shader samples
  // them or not
  for (unsigned slot = 0; slot < 3; slot++) {
    D3D12_GPU_DESCRIPTOR_HANDLE view = TextureView(slot);
    D3D12_GPU_DESCRIPTOR_HANDLE sampler = TextureSampler(slot);
    if (bound.views[slot] != view.ptr) {
      cmd->SetGraphicsRootDescriptorTable(ROOT_TEXTURES + slot, view);
      bound.views[slot] = view.ptr;
    }
    if (bound.samplers[slot] != sampler.ptr) {
      cmd->SetGraphicsRootDescriptorTable(ROOT_SAMPLERS + slot, sampler);
      bound.samplers[slot] = sampler.ptr;
    }
  }
  stats.draws++;
  return true;
}

// the topology on the command list, when it isn't already
void SetTopology(D3D12_PRIMITIVE_TOPOLOGY topology) {
  if (bound.topology != topology) {
    Cmd()->IASetPrimitiveTopology(topology);
    bound.topology = topology;
  }
}

// ---- what the target commands (RQD3D12Texture.cpp) set of GL's state ----

void SetViewport(int x, int y, int width, int height) {
  state.viewport[0] = x;
  state.viewport[1] = y;
  state.viewport[2] = width;
  state.viewport[3] = height;
  dynamicDirty = true;
}

void SetScissor(bool enabled, int x, int y, int width, int height) {
  state.scissor = enabled;
  state.scissorRect[0] = x;
  state.scissorRect[1] = y;
  state.scissorRect[2] = width;
  state.scissorRect[3] = height;
  dynamicDirty = true;
}

// glClear's: the scissor's rectangle when it's on, and the depth and stencil
// write masks
bool ClearRect(int &x, int &y, int &width, int &height) {
  if (!state.scissor)
    return false;
  x = state.scissorRect[0];
  y = state.scissorRect[1];
  width = state.scissorRect[2];
  height = state.scissorRect[3];
  return true;
}

bool DepthWriteEnabled() { return state.depthWrite; }
uint32_t StencilWriteMask() { return state.stencilWriteMask; }

} // namespace d12

// ---- the commands ----

void RQ_Command_rqSetWindingOrder(char *&qData) {
  state.winding = (RQWindingOrder)RQ_PopFromQueue<unsigned int>(qData);
}

void RQ_Command_rqEnableBlend(char *&qData) {
  state.blend = RQ_PopFromQueue<unsigned int>(qData) != 0;
}

void RQ_Command_rqEnableDepthRead(char *&qData) {
  state.depthTest = RQ_PopFromQueue<unsigned int>(qData) != 0;
}

void RQ_Command_rqEnableDepthWrite(char *&qData) {
  state.depthWrite = RQ_PopFromQueue<unsigned int>(qData) != 0;
}

void RQ_Command_rqSetZBias(char *&qData) {
  state.depthBias = RQ_PopFromQueue<unsigned int>(qData) != 0;
}

void RQ_Command_rqBlendFunc(char *&qData) {
  state.src = FactorFromRQ((RQBlendFactor)RQ_PopFromQueue<unsigned int>(qData));
  state.dst = FactorFromRQ((RQBlendFactor)RQ_PopFromQueue<unsigned int>(qData));
  // RQES2State.cpp's: the multiplicative blend (zero, 1 - source colour) blends
  // alpha with (one, one) instead
  if (state.src == D3D12_BLEND_ZERO && state.dst == D3D12_BLEND_INV_SRC_COLOR) {
    state.srcAlpha = D3D12_BLEND_ONE;
    state.dstAlpha = D3D12_BLEND_ONE;
  } else {
    state.srcAlpha = AlphaFactor(state.src);
    state.dstAlpha = AlphaFactor(state.dst);
  }
}

void RQ_Command_rqDepthFunc(char *&qData) {
  state.depthOp =
      CompareFromRQ((RQDepthFunc)RQ_PopFromQueue<unsigned int>(qData));
}

void RQ_Command_rqEnableStencil(char *&qData) {
  state.stencil = RQ_PopFromQueue<unsigned int>(qData) != 0;
}

void RQ_Command_rqStencilFunc(char *&qData) {
  state.stencilOp =
      CompareFromRQ((RQDepthFunc)RQ_PopFromQueue<unsigned int>(qData));
  state.stencilRef = RQ_PopFromQueue<unsigned int>(qData);
  state.stencilMask = RQ_PopFromQueue<unsigned int>(qData);
  dynamicDirty = true;
}

void RQ_Command_rqStencilOp(char *&qData) {
  state.fail =
      StencilOpFromRQ((RQStencilOp)RQ_PopFromQueue<unsigned int>(qData));
  state.depthFail =
      StencilOpFromRQ((RQStencilOp)RQ_PopFromQueue<unsigned int>(qData));
  state.pass =
      StencilOpFromRQ((RQStencilOp)RQ_PopFromQueue<unsigned int>(qData));
}

void RQ_Command_rqStencilWriteMask(char *&qData) {
  state.stencilWriteMask = RQ_PopFromQueue<unsigned int>(qData);
}

void RQ_Command_rqColorWriteMask(char *&qData) {
  state.colorWriteMask = (UINT8)(RQ_PopFromQueue<unsigned int>(qData) & 0xf);
}

// #5749: alpha to coverage, a pipeline's: on only where there's more than one
// sample
void RQ_Command_rqAlphaToCoverage(char *&qData) {
  state.alphaToCoverage = RQ_PopFromQueue<unsigned int>(qData) != 0;
}

void RQ_Command_rqSetCull(char *&qData) {
  state.cullMode = (RQCullMode)RQ_PopFromQueue<unsigned int>(qData);
}

void RQ_Command_rqDisableCull(char *&qData) {
  state.cullDisabled = RQ_PopFromQueue<unsigned int>(qData) != 0;
}

// Qualcomm's fixed-function alpha test, which RQES2State.cpp sets where the GPU
// has it: the shaders test alpha themselves (AlphaTestRef)
void RQ_Command_rqSetAlphaTest(char *&qData) {
  RQ_PopFromQueue<unsigned int>(qData);
  RQ_PopFromQueue<float>(qData);
}
