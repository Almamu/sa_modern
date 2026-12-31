// PC: the Direct3D 11 backend's render states (#6018), after
// rq/metal/RQMTLState.mm (rq/es2/RQES2State.cpp's commands): GL's state kept
// as GL has it, and at each draw the blend, depth-stencil and rasterizer
// state objects for it (made once each, then cached by their description),
// the viewport and scissor, the input layout (cached by the vertex formats and
// the shader's inputs), the shader, its uniforms and the attributes' scales,
// each set on the context only when it has changed.
#include <string.h>

#include <map>
#include <string>

#include "../../../../../platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "RQD3D11.h"

namespace {

// GL's state, as RQES2State.cpp sets it, from GL's defaults
struct GLState {
  bool blend = false;
  D3D11_BLEND src = D3D11_BLEND_ONE, dst = D3D11_BLEND_ZERO;
  D3D11_BLEND srcAlpha = D3D11_BLEND_ONE, dstAlpha = D3D11_BLEND_ZERO;
  // rqColorWriteMask's channels, in D3D9's bits (red 1, green 2, blue 4, alpha
  // 8: Direct3D 11's too)
  unsigned colorWriteMask = 0xf;
  bool alphaToCoverage = false; // #5749: rqAlphaToCoverage
  bool depthTest = false, depthWrite = true;
  D3D11_COMPARISON_FUNC depthOp = D3D11_COMPARISON_LESS;
  bool stencil = false;
  D3D11_COMPARISON_FUNC stencilOp = D3D11_COMPARISON_ALWAYS;
  uint32_t stencilRef = 0, stencilMask = 0xffffffff,
           stencilWriteMask = 0xffffffff;
  D3D11_STENCIL_OP fail = D3D11_STENCIL_OP_KEEP,
                   depthFail = D3D11_STENCIL_OP_KEEP,
                   pass = D3D11_STENCIL_OP_KEEP;
  bool cullDisabled = false;
  RQCullMode cullMode = RCM_None;
  RQWindingOrder winding = WO_CCW;
  bool depthBias = false;
  int viewport[4] = {0, 0, 640, 480};
  bool scissor = false;
  int scissorRect[4] = {0, 0, 0, 0};
};

GLState state;
bool blendDirty = true, depthDirty = true, rasterDirty = true,
     viewportDirty = true, targetDirty = true;
// what a draw does whose cull mode is RCM_All: GL culls every face, so nothing
// is drawn
bool cullAll;
std::map<std::string, ID3D11BlendState *> blendStates;
std::map<std::string, ID3D11DepthStencilState *> depthStates;
std::map<std::string, ID3D11RasterizerState *> rasterStates;
std::map<std::string, ID3D11InputLayout *> inputLayouts;
// what's bound
ID3D11BlendState *boundBlend;
ID3D11DepthStencilState *boundDepth;
UINT boundStencilRef = ~0u;
ID3D11RasterizerState *boundRaster;
ID3D11InputLayout *boundLayout;
bool layoutBound;
ID3D11VertexShader *boundVertex;
ID3D11PixelShader *boundPixel;
ID3D11Buffer *boundBlock;
UINT boundBlockOffset = ~0u;
// b1: the attributes' scales (RQDXBC.h's DXAttribScale), a buffer of its own
// written when they change
ID3D11Buffer *scaleBuffer;
dx::DXAttribScale boundScales;
bool scalesBound;

D3D11_BLEND FactorFromRQ(RQBlendFactor factor) {
  switch (factor) {
  case RBF_Zero:
    return D3D11_BLEND_ZERO;
  case RBF_One:
    return D3D11_BLEND_ONE;
  case RBF_SrcColor:
    return D3D11_BLEND_SRC_COLOR;
  case RBF_InvSrcColor:
    return D3D11_BLEND_INV_SRC_COLOR;
  case RBF_SrcAlpha:
    return D3D11_BLEND_SRC_ALPHA;
  case RBF_InvSrcAlpha:
    return D3D11_BLEND_INV_SRC_ALPHA;
  case RBF_DstAlpha:
    return D3D11_BLEND_DEST_ALPHA;
  case RBF_InvDstAlpha:
    return D3D11_BLEND_INV_DEST_ALPHA;
  case RBF_DstColor:
    return D3D11_BLEND_DEST_COLOR;
  case RBF_InvDstColor:
    return D3D11_BLEND_INV_DEST_COLOR;
  }
  return D3D11_BLEND_ZERO;
}

// the alpha channel's factor of a colour factor (Direct3D 11's alpha blend
// takes no _COLOR factor)
D3D11_BLEND AlphaFactor(D3D11_BLEND factor) {
  switch (factor) {
  case D3D11_BLEND_SRC_COLOR:
    return D3D11_BLEND_SRC_ALPHA;
  case D3D11_BLEND_INV_SRC_COLOR:
    return D3D11_BLEND_INV_SRC_ALPHA;
  case D3D11_BLEND_DEST_COLOR:
    return D3D11_BLEND_DEST_ALPHA;
  case D3D11_BLEND_INV_DEST_COLOR:
    return D3D11_BLEND_INV_DEST_ALPHA;
  default:
    return factor;
  }
}

D3D11_COMPARISON_FUNC CompareFromRQ(RQDepthFunc func) {
  switch (func) {
  case RDF_Never:
    return D3D11_COMPARISON_NEVER;
  case RDF_Less:
    return D3D11_COMPARISON_LESS;
  case RDF_Equal:
    return D3D11_COMPARISON_EQUAL;
  case RDF_LEqual:
    return D3D11_COMPARISON_LESS_EQUAL;
  case RDF_Greater:
    return D3D11_COMPARISON_GREATER;
  case RDF_NEqual:
    return D3D11_COMPARISON_NOT_EQUAL;
  case RDF_GEqual:
    return D3D11_COMPARISON_GREATER_EQUAL;
  case RDF_Always:
    return D3D11_COMPARISON_ALWAYS;
  }
  return D3D11_COMPARISON_ALWAYS;
}

D3D11_STENCIL_OP StencilOpFromRQ(RQStencilOp op) {
  switch (op) {
  case RSO_Keep:
    return D3D11_STENCIL_OP_KEEP;
  case RSO_Zero:
    return D3D11_STENCIL_OP_ZERO;
  case RSO_Replace:
    return D3D11_STENCIL_OP_REPLACE;
  case RSO_IncrSat:
    return D3D11_STENCIL_OP_INCR_SAT;
  case RSO_DecrSat:
    return D3D11_STENCIL_OP_DECR_SAT;
  case RSO_Invert:
    return D3D11_STENCIL_OP_INVERT;
  case RSO_Incr:
    return D3D11_STENCIL_OP_INCR;
  case RSO_Decr:
    return D3D11_STENCIL_OP_DECR;
  }
  return D3D11_STENCIL_OP_KEEP;
}

template <typename T> void Append(std::string &key, const T &value) {
  key.append((const char *)&value, sizeof(value));
}

ID3D11BlendState *BlendState(bool multisampled) {
  std::string key;
  Append(key, state.blend);
  if (state.blend) {
    Append(key, state.src);
    Append(key, state.dst);
    Append(key, state.srcAlpha);
    Append(key, state.dstAlpha);
  }
  // a 565 target's alpha stays 1, as GL_RGB's samples it (RQD3D11Texture.cpp
  // clears it so): draws don't write it
  unsigned mask = state.colorWriteMask;
  if (d11::currentTarget && d11::currentTarget->GetColorType() == TCT_RGB_565)
    mask &= 7;
  Append(key, mask);
  const bool coverage = state.alphaToCoverage && multisampled;
  Append(key, coverage);
  ID3D11BlendState *&found = blendStates[key];
  if (found)
    return found;
  D3D11_BLEND_DESC desc = {};
  desc.AlphaToCoverageEnable = coverage;
  D3D11_RENDER_TARGET_BLEND_DESC &target = desc.RenderTarget[0];
  target.BlendEnable = state.blend;
  target.SrcBlend = state.src;
  target.DestBlend = state.dst;
  target.BlendOp = D3D11_BLEND_OP_ADD;
  target.SrcBlendAlpha = AlphaFactor(state.srcAlpha);
  target.DestBlendAlpha = AlphaFactor(state.dstAlpha);
  target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
  target.RenderTargetWriteMask = (UINT8)mask;
  d11::device->CreateBlendState(&desc, &found);
  return found;
}

ID3D11DepthStencilState *DepthState() {
  std::string key;
  Append(key, state.depthTest);
  Append(key, state.depthWrite);
  Append(key, state.depthOp);
  Append(key, state.stencil);
  if (state.stencil) {
    Append(key, state.stencilOp);
    Append(key, state.fail);
    Append(key, state.depthFail);
    Append(key, state.pass);
    Append(key, state.stencilMask);
    Append(key, state.stencilWriteMask);
  }
  ID3D11DepthStencilState *&found = depthStates[key];
  if (found)
    return found;
  D3D11_DEPTH_STENCIL_DESC desc = {};
  // GL's depth test off is no test and no write (glDepthMask is only read with
  // the test on)
  desc.DepthEnable = state.depthTest;
  desc.DepthWriteMask = state.depthTest && state.depthWrite
                            ? D3D11_DEPTH_WRITE_MASK_ALL
                            : D3D11_DEPTH_WRITE_MASK_ZERO;
  desc.DepthFunc = state.depthOp;
  desc.StencilEnable = state.stencil;
  desc.StencilReadMask = (UINT8)(state.stencilMask & 0xff);
  desc.StencilWriteMask = (UINT8)(state.stencilWriteMask & 0xff);
  desc.FrontFace.StencilFunc = state.stencilOp;
  desc.FrontFace.StencilFailOp = state.fail;
  desc.FrontFace.StencilDepthFailOp = state.depthFail;
  desc.FrontFace.StencilPassOp = state.pass;
  desc.BackFace = desc.FrontFace;
  d11::device->CreateDepthStencilState(&desc, &found);
  return found;
}

ID3D11RasterizerState *RasterState(bool multisampled) {
  // RQES2State.cpp's es2SetCull: on while the mode isn't RCM_None and
  // rqDisableCull hasn't turned it off
  D3D11_CULL_MODE cull = D3D11_CULL_NONE;
  cullAll = false;
  if (state.cullMode != RCM_None && !state.cullDisabled) {
    if (state.cullMode == RCM_Front)
      cull = D3D11_CULL_FRONT;
    else if (state.cullMode == RCM_Back)
      cull = D3D11_CULL_BACK;
    else if (state.cullMode == RCM_All)
      cullAll = true;
  }
  std::string key;
  Append(key, cull);
  Append(key, state.winding);
  Append(key, state.depthBias);
  Append(key, state.scissor);
  Append(key, multisampled);
  ID3D11RasterizerState *&found = rasterStates[key];
  if (found)
    return found;
  D3D11_RASTERIZER_DESC desc = {};
  desc.FillMode = D3D11_FILL_SOLID;
  desc.CullMode = cull;
  // GL's counter-clockwise is clockwise here (RQD3D11.h: the rows are GL's),
  // which is Direct3D's front face by default
  desc.FrontCounterClockwise = state.winding == WO_CCW ? FALSE : TRUE;
  // glPolygonOffset(-0.15625, -0.015625) (RQES2Misc.cpp's rqInit): units of
  // the depth's resolution (a D24's 2^-24, Direct3D's DepthBias too), then
  // the slope's factor; an integer here, so the units round to none, as
  // Metal's and Vulkan's own (fractions of a unit) do in effect
  if (state.depthBias) {
    desc.DepthBias = 0;
    desc.SlopeScaledDepthBias = -0.15625f;
  }
  desc.DepthClipEnable = TRUE;
  desc.ScissorEnable = TRUE; // the scissor is the target's whole when off
  desc.MultisampleEnable = multisampled;
  d11::device->CreateRasterizerState(&desc, &found);
  return found;
}

void SetViewportAndScissor() {
  unsigned width, height;
  d11::TargetSize(d11::currentTarget, width, height);
  D3D11_VIEWPORT viewport = {(float)state.viewport[0],
                             (float)state.viewport[1],
                             (float)state.viewport[2],
                             (float)state.viewport[3],
                             0.0f,
                             1.0f};
  d11::context->RSSetViewports(1, &viewport);
  // the scissor's rectangle, or the target's when it's off, inside the target
  LONG x0 = 0, y0 = 0, x1 = width, y1 = height;
  if (state.scissor) {
    x0 = RQMax(state.scissorRect[0], 0);
    y0 = RQMax(state.scissorRect[1], 0);
    x1 = RQMin(state.scissorRect[0] + state.scissorRect[2], (int)width);
    y1 = RQMin(state.scissorRect[1] + state.scissorRect[3], (int)height);
    x0 = RQMin(x0, (LONG)width);
    y0 = RQMin(y0, (LONG)height);
    x1 = RQMax(x1, x0);
    y1 = RQMax(y1, y0);
  }
  D3D11_RECT scissor = {x0, y0, x1, y1};
  d11::context->RSSetScissorRects(1, &scissor);
}

ID3D11InputLayout *InputLayout(D11Shader *shader, const DXGI_FORMAT *formats,
                               bool instanced) {
  std::string key;
  Append(key, shader->vertexCode);
  for (unsigned i = 0; i < VAT_MAX; i++)
    Append(key, formats[i]);
  Append(key, instanced);
  auto found = inputLayouts.find(key);
  if (found != inputLayouts.end())
    return found->second;
  D3D11_INPUT_ELEMENT_DESC elements[VAT_MAX + RQ_INSTANCE_COLUMNS];
  UINT count = 0;
  for (unsigned i = 0; i < VAT_MAX; i++) {
    if (formats[i] == DXGI_FORMAT_UNKNOWN)
      continue;
    D3D11_INPUT_ELEMENT_DESC &element = elements[count++];
    element.SemanticName = "TEXCOORD";
    element.SemanticIndex = i;
    element.Format = formats[i];
    element.InputSlot = i;
    element.AlignedByteOffset = 0;
    element.InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
    element.InstanceDataStepRate = 0;
  }
  if (instanced)
    for (unsigned c = 0; c < RQ_INSTANCE_COLUMNS; c++) {
      D3D11_INPUT_ELEMENT_DESC &element = elements[count++];
      element.SemanticName = "TEXCOORD";
      element.SemanticIndex = RQ_INSTANCE_LOCATION + c;
      element.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
      element.InputSlot = D11_INSTANCE_SLOT;
      element.AlignedByteOffset = c * 16;
      element.InputSlotClass = D3D11_INPUT_PER_INSTANCE_DATA;
      element.InstanceDataStepRate = 1;
    }
  ID3D11InputLayout *layout = nullptr;
  if (count &&
      FAILED(d11::device->CreateInputLayout(elements, count, shader->vertexCode,
                                            shader->vertexCodeSize, &layout)))
    PortLogWarn("renderer: Direct3D 11: no input layout for shader flags "
                "0x%08x\n",
                shader->flags);
  inputLayouts[key] = layout;
  return layout;
}

} // namespace

namespace d11 {

void InvalidateState() {
  blendDirty = depthDirty = rasterDirty = viewportDirty = targetDirty = true;
  boundBlend = nullptr;
  boundDepth = nullptr;
  boundStencilRef = ~0u;
  boundRaster = nullptr;
  boundLayout = nullptr;
  layoutBound = false;
  boundVertex = nullptr;
  boundPixel = nullptr;
  boundBlock = nullptr;
  boundBlockOffset = ~0u;
  scalesBound = false;
  InvalidateGeometry();
  InvalidateTextures();
}

void TargetChanged() {
  targetDirty = true;
  viewportDirty = true;
  // the backend's own draws (the swap, the clears, the copies) set their own
  InvalidateState();
}

bool PrepareDraw(D11Shader *shader, const DXGI_FORMAT *formats,
                 const float *scales, bool instanced) {
  if (!shader || !shader->vertexShader || !shader->pixelShader ||
      state.viewport[2] <= 0 || state.viewport[3] <= 0)
    return false;
  // perf (#5791): RQ_PS2SHINE_FUSED's rounding, at the levels of the target
  // drawn to (every colour target is ColourFormat's)
  if (shader->vectorOffsets[SCV_TargetLevels] >= 0 &&
      RQSetTargetLevels(shader->block.data() +
                            shader->vectorOffsets[SCV_TargetLevels],
                        ColourFormat() == DXGI_FORMAT_R16G16B16A16_UNORM))
    shader->blockDirty = true;

  const bool multisampled = !currentTarget && BackSamples() > 1;
  if (rasterDirty) {
    ID3D11RasterizerState *raster = RasterState(multisampled);
    if (raster != boundRaster) {
      context->RSSetState(raster);
      boundRaster = raster;
    }
    rasterDirty = false;
  }
  if (cullAll)
    return false;
  if (targetDirty) {
    BindTarget();
    targetDirty = false;
  }
  if (viewportDirty) {
    SetViewportAndScissor();
    viewportDirty = false;
  }
  if (blendDirty) {
    ID3D11BlendState *blend = BlendState(multisampled);
    if (blend != boundBlend) {
      context->OMSetBlendState(blend, nullptr, 0xffffffff);
      boundBlend = blend;
    }
    blendDirty = false;
  }
  if (depthDirty || boundStencilRef != (state.stencilRef & 0xff)) {
    ID3D11DepthStencilState *depth = DepthState();
    if (depth != boundDepth || boundStencilRef != (state.stencilRef & 0xff)) {
      context->OMSetDepthStencilState(depth, state.stencilRef & 0xff);
      boundDepth = depth;
      boundStencilRef = state.stencilRef & 0xff;
    }
    depthDirty = false;
  }
  ID3D11InputLayout *layout = InputLayout(shader, formats, instanced);
  if (!layoutBound || layout != boundLayout) {
    context->IASetInputLayout(layout);
    boundLayout = layout;
    layoutBound = true;
  }
  if (shader->vertexShader != boundVertex) {
    context->VSSetShader(shader->vertexShader, nullptr, 0);
    boundVertex = shader->vertexShader;
  }
  if (shader->pixelShader != boundPixel) {
    context->PSSetShader(shader->pixelShader, nullptr, 0);
    boundPixel = shader->pixelShader;
  }
  // the shader's uniforms (copied into the frame's ring when they've changed)
  if (!shader->block.empty()) {
    if (shader->blockDirty || !SliceCurrent(shader->blockSlice)) {
      shader->blockSlice =
          Constants(D11Data(shader->block), (UINT)shader->block.size());
      shader->blockDirty = false;
    }
    if (shader->blockSlice.buffer != boundBlock ||
        shader->blockSlice.offset != boundBlockOffset) {
      UINT first = shader->blockSlice.offset / 16;
      UINT count = ((UINT)shader->block.size() + 255) / 256 * 16;
      context->VSSetConstantBuffers1(dx::DX_UNIFORM_REGISTER, 1,
                                     &shader->blockSlice.buffer, &first,
                                     &count);
      context->PSSetConstantBuffers1(dx::DX_UNIFORM_REGISTER, 1,
                                     &shader->blockSlice.buffer, &first,
                                     &count);
      boundBlock = shader->blockSlice.buffer;
      boundBlockOffset = shader->blockSlice.offset;
    }
  }
  // the attributes' scales (b1): written when they change
  dx::DXAttribScale wanted = {};
  for (unsigned i = 0; i < VAT_MAX; i++)
    wanted.scale[i] = scales[i];
  if (!scaleBuffer) {
    D3D11_BUFFER_DESC desc = {};
    desc.ByteWidth = 256;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    device->CreateBuffer(&desc, nullptr, &scaleBuffer);
    memset(&boundScales, 0, sizeof(boundScales));
    unsigned char zeros[256] = {};
    if (scaleBuffer)
      context->UpdateSubresource(scaleBuffer, 0, nullptr, zeros, 0, 0);
  }
  if (scaleBuffer) {
    if (memcmp(&wanted, &boundScales, sizeof(wanted)) != 0) {
      unsigned char bytes[256] = {};
      memcpy(bytes, &wanted, sizeof(wanted));
      context->UpdateSubresource(scaleBuffer, 0, nullptr, bytes, 0, 0);
      boundScales = wanted;
    }
    if (!scalesBound) {
      context->VSSetConstantBuffers(dx::DX_ATTRIB_SCALE_REGISTER, 1,
                                    &scaleBuffer);
      scalesBound = true;
    }
  }
  BindTextures(shader);
  if (!currentTarget)
    BackDrawn();
  return true;
}

// ---- what the target commands (RQD3D11Texture.cpp) set of GL's state ----

void SetViewport(int x, int y, int width, int height) {
  state.viewport[0] = x;
  state.viewport[1] = y;
  state.viewport[2] = width;
  state.viewport[3] = height;
  viewportDirty = true;
}

void SetScissor(bool enabled, int x, int y, int width, int height) {
  state.scissor = enabled;
  state.scissorRect[0] = x;
  state.scissorRect[1] = y;
  state.scissorRect[2] = width;
  state.scissorRect[3] = height;
  viewportDirty = true;
}

// glClear's: the scissor's rectangle when it's on, and the write masks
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
unsigned ColorWriteMask() { return state.colorWriteMask; }

} // namespace d11

// ---- the commands ----

void RQ_Command_rqSetWindingOrder(char *&qData) {
  state.winding = (RQWindingOrder)RQ_PopFromQueue<unsigned int>(qData);
  rasterDirty = true;
}

void RQ_Command_rqEnableBlend(char *&qData) {
  state.blend = RQ_PopFromQueue<unsigned int>(qData) != 0;
  blendDirty = true;
}

void RQ_Command_rqEnableDepthRead(char *&qData) {
  state.depthTest = RQ_PopFromQueue<unsigned int>(qData) != 0;
  depthDirty = true;
}

void RQ_Command_rqEnableDepthWrite(char *&qData) {
  state.depthWrite = RQ_PopFromQueue<unsigned int>(qData) != 0;
  depthDirty = true;
}

void RQ_Command_rqSetZBias(char *&qData) {
  state.depthBias = RQ_PopFromQueue<unsigned int>(qData) != 0;
  rasterDirty = true;
}

void RQ_Command_rqBlendFunc(char *&qData) {
  state.src = FactorFromRQ((RQBlendFactor)RQ_PopFromQueue<unsigned int>(qData));
  state.dst = FactorFromRQ((RQBlendFactor)RQ_PopFromQueue<unsigned int>(qData));
  // RQES2State.cpp's: the multiplicative blend (zero, 1 - source colour)
  // blends alpha with (one, one) instead
  if (state.src == D3D11_BLEND_ZERO && state.dst == D3D11_BLEND_INV_SRC_COLOR) {
    state.srcAlpha = D3D11_BLEND_ONE;
    state.dstAlpha = D3D11_BLEND_ONE;
  } else {
    state.srcAlpha = state.src;
    state.dstAlpha = state.dst;
  }
  blendDirty = true;
}

void RQ_Command_rqDepthFunc(char *&qData) {
  state.depthOp =
      CompareFromRQ((RQDepthFunc)RQ_PopFromQueue<unsigned int>(qData));
  depthDirty = true;
}

void RQ_Command_rqEnableStencil(char *&qData) {
  state.stencil = RQ_PopFromQueue<unsigned int>(qData) != 0;
  depthDirty = true;
}

void RQ_Command_rqStencilFunc(char *&qData) {
  state.stencilOp =
      CompareFromRQ((RQDepthFunc)RQ_PopFromQueue<unsigned int>(qData));
  state.stencilRef = RQ_PopFromQueue<unsigned int>(qData);
  state.stencilMask = RQ_PopFromQueue<unsigned int>(qData);
  depthDirty = true;
}

void RQ_Command_rqStencilOp(char *&qData) {
  state.fail =
      StencilOpFromRQ((RQStencilOp)RQ_PopFromQueue<unsigned int>(qData));
  state.depthFail =
      StencilOpFromRQ((RQStencilOp)RQ_PopFromQueue<unsigned int>(qData));
  state.pass =
      StencilOpFromRQ((RQStencilOp)RQ_PopFromQueue<unsigned int>(qData));
  depthDirty = true;
}

void RQ_Command_rqStencilWriteMask(char *&qData) {
  state.stencilWriteMask = RQ_PopFromQueue<unsigned int>(qData);
  depthDirty = true;
}

void RQ_Command_rqColorWriteMask(char *&qData) {
  state.colorWriteMask = RQ_PopFromQueue<unsigned int>(qData) & 0xf;
  blendDirty = true;
}

// #5749: alpha to coverage, on only where there's more than one sample
void RQ_Command_rqAlphaToCoverage(char *&qData) {
  state.alphaToCoverage = RQ_PopFromQueue<unsigned int>(qData) != 0;
  blendDirty = true;
}

void RQ_Command_rqSetCull(char *&qData) {
  state.cullMode = (RQCullMode)RQ_PopFromQueue<unsigned int>(qData);
  rasterDirty = true;
}

void RQ_Command_rqDisableCull(char *&qData) {
  state.cullDisabled = RQ_PopFromQueue<unsigned int>(qData) != 0;
  rasterDirty = true;
}

// Qualcomm's fixed-function alpha test, which RQES2State.cpp sets where the
// GPU has it: the shaders test alpha themselves (AlphaTestRef), as on a
// desktop GL
void RQ_Command_rqSetAlphaTest(char *&qData) {
  RQ_PopFromQueue<unsigned int>(qData);
  RQ_PopFromQueue<float>(qData);
}
