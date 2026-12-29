// PC: the Direct3D 12 backend's render states (#6019), after
// rq/vulkan/RQVKState.cpp (rq/es2/RQES2State.cpp's commands): GL's state kept
// as GL has it, in Direct3D 12's terms. What a pipeline state object holds
// (the blend, depth, stencil, culling, winding and depth bias: Direct3D 12 has
// none of them as dynamic state) is its key at a draw (#6019's step 2); the
// viewport, the scissor and the stencil reference are set on the command list
// when they change.
#include <stdlib.h>
#include <string.h>

#include "RQD3D12.h"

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

void InvalidateState() { dynamicDirty = true; }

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
