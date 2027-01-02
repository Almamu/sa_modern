// PC: the Direct3D 11 backend's textures and render targets (#6018), after
// rq/metal/RQMTLTexture.mm (rq/es2/RQES2Texture.cpp's commands). PC's
// formats: 8888 as it is, 888, the 16-bit ones and luminance widened to 8888
// (Direct3D 11's packed 16-bit formats aren't GL's bit orders, and it has no
// swizzles), DXT1/1A/3/5 as BC1, BC1, BC2 and BC3 (a top level that isn't
// whole 4x4 blocks, which Direct3D refuses, decompressed by RWMBR's
// DXTTextureSwizzler). DXT1's three-colour blocks keep BC1's transparent
// black, as PC's D3D9 samples them (GL's RGB DXT1, Vulkan's and Metal's, is
// opaque there). Each texture's sampler is GL's texture parameters. A render
// target's texture is its colour image (a 565 target's alpha kept at 1, as
// GL_RGB's samples it: RQD3D11State.cpp's write mask), with a depth and
// stencil image of its own or shared; the back buffer (RQD3D11Device.cpp) is
// the NULL target. The camera's copy of the back buffer into a texture is a
// draw on the GPU (rqTextureFromBackBuffer), as is glClear of a part of a
// target.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>

#include "../../../../../platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../../../../OSWrapper/OS_BASE/OS/OSSystem.h"
#include "../../../../glue/renderer_glue.h"
#include "../RQVector.h"
#include "RQD3D11.h"
#if defined(GTASA_PORT_RESHADE)
#include "../../../../../reshade/reshade_host.h" // #6241: ReShade (embedded)
#endif

// defined in DXTTextureSwizzler.cpp
void *ConvertDXTToRaw8888(const void *src, RQTextureFormat format,
                          unsigned int w, unsigned int h);

namespace {

enum {
  CONVERT_NONE,
  CONVERT_RGB888,
  CONVERT_565,
  CONVERT_5551,
  CONVERT_4444,
  CONVERT_L8,
  CONVERT_LA88,
  CONVERT_DXT,
  CONVERT_UNSUPPORTED,
};

D11Texture *slotTextures[D11_TEXTURE_SLOTS];
ID3D11ShaderResourceView *boundViews[D11_TEXTURE_SLOTS];
ID3D11SamplerState *boundSamplers[D11_TEXTURE_SLOTS];
ID3D11Texture2D *blackTexture;
ID3D11ShaderResourceView *blackView;
ID3D11SamplerState *blackSampler, *copySampler, *copyLinearSampler;
std::map<unsigned, ID3D11SamplerState *> samplers;
// the clear's and the back buffer copy's shaders (RQVKGLSL.cpp's, the
// Direct3D backends' own draws) and their states
ID3D11VertexShader *clearVertex, *copyVertex;
ID3D11PixelShader *clearPixel, *copyPixel;
bool utilityTried;
std::map<unsigned, ID3D11BlendState *> clearBlends;
std::map<unsigned, ID3D11DepthStencilState *> clearDepths;
ID3D11RasterizerState *utilityRaster;
ID3D11BlendState *copyBlends[2]; // all channels, and a 565 target's RGB
ID3D11DepthStencilState *noDepthState;
// the live render targets, whose colour images Smooth Gradients' change makes
// again (#5614, d11::TargetsSetFormat)
std::vector<D11RenderTarget *> liveTargets;

bool UtilityShaders() {
  if (!utilityTried) {
    utilityTried = true;
    clearVertex = d11::VertexShader(vk::clearVertex);
    clearPixel = d11::PixelShader(vk::clearPixel);
    copyVertex = d11::VertexShader(vk::copyVertex);
    copyPixel = d11::PixelShader(vk::copyPixel);
    D3D11_RASTERIZER_DESC raster = {};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    raster.ScissorEnable = TRUE;
    d11::device->CreateRasterizerState(&raster, &utilityRaster);
    for (int rgb = 0; rgb < 2; rgb++) {
      D3D11_BLEND_DESC blend = {};
      blend.RenderTarget[0].SrcBlend = blend.RenderTarget[0].SrcBlendAlpha =
          D3D11_BLEND_ONE;
      blend.RenderTarget[0].DestBlend = blend.RenderTarget[0].DestBlendAlpha =
          D3D11_BLEND_ZERO;
      blend.RenderTarget[0].BlendOp = blend.RenderTarget[0].BlendOpAlpha =
          D3D11_BLEND_OP_ADD;
      blend.RenderTarget[0].RenderTargetWriteMask = rgb ? 7 : 15;
      d11::device->CreateBlendState(&blend, &copyBlends[rgb]);
    }
    D3D11_DEPTH_STENCIL_DESC depth = {};
    depth.DepthFunc = D3D11_COMPARISON_ALWAYS;
    d11::device->CreateDepthStencilState(&depth, &noDepthState);
  }
  return clearVertex && clearPixel && copyVertex && copyPixel;
}

ID3D11SamplerState *Sampler(const D11Texture *tex) {
  unsigned key = tex->wrapS | tex->wrapT << 1 | tex->mip << 2 | tex->aniso << 4;
  ID3D11SamplerState *&sampler = samplers[key];
  if (sampler)
    return sampler;
  D3D11_SAMPLER_DESC desc = {};
  // GL_LINEAR (the base level only), GL_LINEAR_MIPMAP_NEAREST or
  // GL_LINEAR_MIPMAP_LINEAR; RQES2Texture.cpp's anisotropy: 2, or 4 for
  // AM_High, on every texture where the device has it, as rq/vulkan's and
  // rq/d3d12's samplers. #6223: it was on the mipmapped ones only, so the
  // others (the render targets: the shadow map, read at grazing angles by the
  // receivers' filter) were read without it, and the shadow map's edges fell
  // a little apart from Vulkan's and Direct3D 12's
  if (tex->mip == MM_LinearLinear)
    desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
  else if (tex->mip == MM_NearestLinear)
    desc.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
  else
    desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
  if (RQHasCap(RQC_Aniso))
    desc.Filter = D3D11_FILTER_ANISOTROPIC;
  desc.MaxAnisotropy = tex->aniso == AM_High ? 4 : 2;
  desc.AddressU = tex->wrapS == WM_Repeat ? D3D11_TEXTURE_ADDRESS_WRAP
                                          : D3D11_TEXTURE_ADDRESS_CLAMP;
  desc.AddressV = tex->wrapT == WM_Repeat ? D3D11_TEXTURE_ADDRESS_WRAP
                                          : D3D11_TEXTURE_ADDRESS_CLAMP;
  desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
  desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
  desc.MinLOD = 0.0f;
  desc.MaxLOD = tex->mip == MM_None ? 0.0f : D3D11_FLOAT32_MAX;
  d11::device->CreateSamplerState(&desc, &sampler);
  return sampler;
}

// the texture's format for PC's texture format, and how its data is
// converted
DXGI_FORMAT TextureFormat(RQTextureFormat format, unsigned width,
                          unsigned height, int &conversion,
                          unsigned &blockBytes) {
  conversion = CONVERT_NONE;
  blockBytes = 0;
  switch (format) {
  case TF_RGBA_8888:
    return DXGI_FORMAT_R8G8B8A8_UNORM;
  case TF_RGB_888:
    conversion = CONVERT_RGB888;
    return DXGI_FORMAT_R8G8B8A8_UNORM;
  case TF_RGB_565:
    conversion = CONVERT_565;
    return DXGI_FORMAT_R8G8B8A8_UNORM;
  case TF_RGBA_5551:
    conversion = CONVERT_5551;
    return DXGI_FORMAT_R8G8B8A8_UNORM;
  case TF_RGBA_4444:
    conversion = CONVERT_4444;
    return DXGI_FORMAT_R8G8B8A8_UNORM;
  // GL_LUMINANCE (L, L, L, 1) and GL_LUMINANCE_ALPHA (L, L, L, A)
  case TF_L_8:
    conversion = CONVERT_L8;
    return DXGI_FORMAT_R8G8B8A8_UNORM;
  case TF_LA_88:
    conversion = CONVERT_LA88;
    return DXGI_FORMAT_R8G8B8A8_UNORM;
  case TF_DXT1:
  case TF_DXT1A:
  case TF_DXT3:
  case TF_DXT5: {
    if ((width & 3) || (height & 3)) {
      conversion = CONVERT_DXT;
      return DXGI_FORMAT_R8G8B8A8_UNORM;
    }
    static const DXGI_FORMAT bc[4] = {
        DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_BC2_UNORM,
        DXGI_FORMAT_BC3_UNORM};
    blockBytes = format == TF_DXT1 || format == TF_DXT1A ? 8 : 16;
    return bc[format - TF_DXT1];
  }
  default:
    // ATC, PVRTC and ETC1, Android's GPUs' formats, which PC's textures never
    // are
    conversion = CONVERT_UNSUPPORTED;
    return DXGI_FORMAT_R8G8B8A8_UNORM;
  }
}

unsigned char Expand(unsigned value, unsigned bits) {
  return (unsigned char)((value * 255 + ((1u << bits) - 1) / 2) /
                         ((1u << bits) - 1));
}

// a mip's pixels as the texture's format has them; owned is the converted
// copy to free (NULL: data as it is)
const void *ConvertMip(D11Texture *tex, unsigned width, unsigned height,
                       const void *data, unsigned size, UINT &bytesPerRow,
                       void *&owned) {
  const unsigned char *src = (const unsigned char *)data;
  owned = NULL;
  switch (tex->conversion) {
  case CONVERT_NONE:
    if (tex->blockBytes)
      bytesPerRow = ((width + 3) / 4) * tex->blockBytes;
    else
      bytesPerRow = height ? size / height : size;
    return data;
  case CONVERT_DXT: {
    bytesPerRow = width * 4;
    owned = ConvertDXTToRaw8888(data, tex->GetFormat(), width, height);
    if (!owned)
      owned = calloc((size_t)width * height, 4);
    return owned;
  }
  default:
    break;
  }
  bytesPerRow = width * 4;
  unsigned char *dst = (unsigned char *)malloc((size_t)width * height * 4);
  owned = dst;
  for (unsigned i = 0; i < width * height; i++, dst += 4) {
    switch (tex->conversion) {
    case CONVERT_RGB888:
      dst[0] = src[i * 3];
      dst[1] = src[i * 3 + 1];
      dst[2] = src[i * 3 + 2];
      dst[3] = 255;
      break;
    case CONVERT_565: {
      unsigned v = ((const unsigned short *)src)[i];
      dst[0] = Expand(v >> 11, 5);
      dst[1] = Expand((v >> 5) & 63, 6);
      dst[2] = Expand(v & 31, 5);
      dst[3] = 255;
      break;
    }
    case CONVERT_5551: {
      unsigned v = ((const unsigned short *)src)[i];
      dst[0] = Expand(v >> 11, 5);
      dst[1] = Expand((v >> 6) & 31, 5);
      dst[2] = Expand((v >> 1) & 31, 5);
      dst[3] = v & 1 ? 255 : 0;
      break;
    }
    case CONVERT_4444: {
      unsigned v = ((const unsigned short *)src)[i];
      dst[0] = Expand(v >> 12, 4);
      dst[1] = Expand((v >> 8) & 15, 4);
      dst[2] = Expand((v >> 4) & 15, 4);
      dst[3] = Expand(v & 15, 4);
      break;
    }
    case CONVERT_L8:
      dst[0] = dst[1] = dst[2] = src[i];
      dst[3] = 255;
      break;
    case CONVERT_LA88:
      dst[0] = dst[1] = dst[2] = src[i * 2];
      dst[3] = src[i * 2 + 1];
      break;
    default:
      dst[0] = dst[1] = dst[2] = 0;
      dst[3] = 255;
      break;
    }
  }
  return owned;
}

unsigned MipCount(unsigned width, unsigned height) {
  unsigned mips = 1;
  while (width > 1 || height > 1) {
    width = width > 1 ? width / 2 : 1;
    height = height > 1 ? height / 2 : 1;
    mips++;
  }
  return mips;
}

void ClearSlots(D11Texture *tex) {
  for (unsigned i = 0; i < D11_TEXTURE_SLOTS; i++)
    if (slotTextures[i] == tex)
      slotTextures[i] = NULL;
  // what's bound may be its view: bound again at the next draw
  for (unsigned i = 0; i < D11_TEXTURE_SLOTS; i++)
    if (tex->view && boundViews[i] == tex->view)
      boundViews[i] = nullptr;
}

} // namespace

void D11Texture::Release() {
#if defined(GTASA_PORT_RESHADE)
  // #6241: add-ons see the render targets' images
  if (d11::reshadeActive && isTarget && texture) {
    PortReShadeD3D11View(view, false);
    PortReShadeD3D11View(targetView, false);
    PortReShadeD3D11Resource(texture, false);
  }
#endif
  D11Release(view);
  D11Release(targetView);
  D11Release(texture);
}

D11Texture::~D11Texture() {
  ClearSlots(this);
  Release();
}

namespace d11 {

ID3D11RenderTargetView *TargetView(D11RenderTarget *target) {
  return target ? target->Texture()->targetView : BackTarget();
}

ID3D11DepthStencilView *TargetDepth(D11RenderTarget *target) {
  if (!target)
    return BackDepth();
  if (target->GetSharedDepth())
    target = (D11RenderTarget *)target->GetSharedDepth();
  return target->depthView;
}

void TargetSize(D11RenderTarget *target, unsigned &width, unsigned &height) {
  if (target) {
    width = target->imageWidth;
    height = target->imageHeight;
    return;
  }
  width = height = 0;
  if (BackColor()) {
    D3D11_TEXTURE2D_DESC desc;
    BackColor()->GetDesc(&desc);
    width = desc.Width;
    height = desc.Height;
  }
}

void BindTarget() {
  ID3D11RenderTargetView *view = TargetView(currentTarget);
  // a texture bound for sampling that's the target is unbound first (Direct3D
  // would unbind the target instead)
  ID3D11ShaderResourceView *own =
      currentTarget ? currentTarget->Texture()->view : BackColorView();
  for (unsigned i = 0; i < D11_TEXTURE_SLOTS; i++)
    if (own && boundViews[i] == own) {
      ID3D11ShaderResourceView *none = nullptr;
      context->PSSetShaderResources(dx::DX_TEXTURE_REGISTER + i, 1, &none);
      context->VSSetShaderResources(dx::DX_TEXTURE_REGISTER + i, 1, &none);
      boundViews[i] = nullptr;
    }
  context->OMSetRenderTargets(1, &view, TargetDepth(currentTarget));
#if defined(GTASA_PORT_RESHADE)
  // #6241: the add-ons' bind_render_targets_and_depth_stencil
  if (reshadeActive) {
    void *views[1] = {view};
    PortReShadeD3D11BindTargets(1, views, TargetDepth(currentTarget));
  }
#endif
}

void BindTextures(D11Shader *shader) {
  ID3D11ShaderResourceView *own =
      currentTarget ? currentTarget->Texture()->view : nullptr;
  for (unsigned slot = 0; slot < D11_TEXTURE_SLOTS; slot++) {
    if (!(shader->samplerMask & (1u << slot)))
      continue;
    D11Texture *tex = slotTextures[slot];
    ID3D11ShaderResourceView *view = blackView;
    ID3D11SamplerState *sampler = blackSampler;
    // the target being drawn can't be sampled (GL's feedback loop: undefined)
    if (tex && tex->view && tex->view != own) {
      view = tex->view;
      sampler = Sampler(tex);
    }
    if (view != boundViews[slot]) {
      context->PSSetShaderResources(dx::DX_TEXTURE_REGISTER + slot, 1, &view);
      context->VSSetShaderResources(dx::DX_TEXTURE_REGISTER + slot, 1, &view);
      boundViews[slot] = view;
    }
    if (sampler != boundSamplers[slot]) {
      context->PSSetSamplers(dx::DX_TEXTURE_REGISTER + slot, 1, &sampler);
      context->VSSetSamplers(dx::DX_TEXTURE_REGISTER + slot, 1, &sampler);
      boundSamplers[slot] = sampler;
    }
  }
}

void TexturesInit() {
  D3D11_TEXTURE2D_DESC desc = {};
  desc.Width = desc.Height = 1;
  desc.MipLevels = desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_IMMUTABLE;
  desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  const unsigned char black[4] = {0, 0, 0, 255};
  D3D11_SUBRESOURCE_DATA initial = {black, 4, 4};
  device->CreateTexture2D(&desc, &initial, &blackTexture);
  if (blackTexture)
    device->CreateShaderResourceView(blackTexture, nullptr, &blackView);
  D3D11_SAMPLER_DESC sampler = {};
  sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
  sampler.AddressU = sampler.AddressV = sampler.AddressW =
      D3D11_TEXTURE_ADDRESS_CLAMP;
  sampler.MaxLOD = D3D11_FLOAT32_MAX;
  device->CreateSamplerState(&sampler, &blackSampler);
  device->CreateSamplerState(&sampler, &copyLinearSampler);
  sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
  device->CreateSamplerState(&sampler, &copySampler);
}

void InvalidateTextures() {
  for (unsigned i = 0; i < D11_TEXTURE_SLOTS; i++) {
    boundViews[i] = nullptr;
    boundSamplers[i] = nullptr;
  }
}

// what the backend's own draws change: bound again at the next game draw
void UtilityDone() { TargetChanged(); }

void Clear(bool color, bool depth, bool stencil, const float rgba[4],
           float depthValue, int stencilValue, int x, int y, int width,
           int height) {
  unsigned targetWidth, targetHeight;
  TargetSize(currentTarget, targetWidth, targetHeight);
  ID3D11RenderTargetView *view = TargetView(currentTarget);
  ID3D11DepthStencilView *depthView = TargetDepth(currentTarget);
  float colour[4] = {rgba[0], rgba[1], rgba[2], rgba[3]};
  const bool rgb =
      currentTarget && currentTarget->GetColorType() == TCT_RGB_565;
  if (rgb)
    colour[3] = 1.0f; // a 565 target's alpha stays 1
  const bool whole = x == 0 && y == 0 && (unsigned)width == targetWidth &&
                     (unsigned)height == targetHeight;
  const unsigned colorMask = ColorWriteMask();
  const uint32_t stencilMask = StencilWriteMask() & 0xff;
  // the views' own clears where they do what glClear would
  bool quadColor = false, quadDepth = false, quadStencil = false;
  if (color) {
    if (whole && colorMask == 0xf)
      context->ClearRenderTargetView(view, colour);
    else
      quadColor = true;
  }
  if (depthView && (depth || stencil)) {
    UINT flags = 0;
    if (depth && whole)
      flags |= D3D11_CLEAR_DEPTH;
    else if (depth)
      quadDepth = true;
    if (stencil && whole && stencilMask == 0xff)
      flags |= D3D11_CLEAR_STENCIL;
    else if (stencil)
      quadStencil = true;
    if (flags)
      context->ClearDepthStencilView(depthView, flags, depthValue,
                                     (UINT8)stencilValue);
  }
  if (!currentTarget && color)
    BackDrawn();
  if (!quadColor && !quadDepth && !quadStencil)
    return;
  if (!UtilityShaders())
    return;
  // a quad drawn over the rectangle: colour through the write mask, depth
  // always written, stencil replaced through its write mask
  unsigned blendKey = quadColor ? (rgb ? colorMask & 7 : colorMask) : 0;
  ID3D11BlendState *&blend = clearBlends[blendKey];
  if (!blend) {
    D3D11_BLEND_DESC desc = {};
    desc.RenderTarget[0].SrcBlend = desc.RenderTarget[0].SrcBlendAlpha =
        D3D11_BLEND_ONE;
    desc.RenderTarget[0].DestBlend = desc.RenderTarget[0].DestBlendAlpha =
        D3D11_BLEND_ZERO;
    desc.RenderTarget[0].BlendOp = desc.RenderTarget[0].BlendOpAlpha =
        D3D11_BLEND_OP_ADD;
    desc.RenderTarget[0].RenderTargetWriteMask = (UINT8)blendKey;
    device->CreateBlendState(&desc, &blend);
  }
  unsigned depthKey =
      (quadDepth ? 1 : 0) | (quadStencil ? stencilMask << 1 : 0);
  ID3D11DepthStencilState *&depthState = clearDepths[depthKey];
  if (!depthState) {
    D3D11_DEPTH_STENCIL_DESC desc = {};
    desc.DepthEnable = quadDepth;
    desc.DepthWriteMask =
        quadDepth ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    desc.DepthFunc = D3D11_COMPARISON_ALWAYS;
    desc.StencilEnable = quadStencil;
    desc.StencilReadMask = 0xff;
    desc.StencilWriteMask = (UINT8)stencilMask;
    desc.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
    desc.FrontFace.StencilFailOp = desc.FrontFace.StencilDepthFailOp =
        desc.FrontFace.StencilPassOp = D3D11_STENCIL_OP_REPLACE;
    desc.BackFace = desc.FrontFace;
    device->CreateDepthStencilState(&desc, &depthState);
  }
  const float block[8] = {colour[0],  colour[1], colour[2], colour[3],
                          depthValue, 0.0f,      0.0f,      0.0f};
  D11Slice slice = Constants(block, sizeof(block));
  UINT first = slice.offset / 16, count = 16;
  context->VSSetConstantBuffers1(dx::DX_UNIFORM_REGISTER, 1, &slice.buffer,
                                 &first, &count);
  context->PSSetConstantBuffers1(dx::DX_UNIFORM_REGISTER, 1, &slice.buffer,
                                 &first, &count);
  BindTarget();
  D3D11_VIEWPORT viewport = {(float)x,      (float)y, (float)width,
                             (float)height, 0.0f,     1.0f};
  context->RSSetViewports(1, &viewport);
  D3D11_RECT rect = {x, y, x + width, y + height};
  context->RSSetScissorRects(1, &rect);
  context->RSSetState(utilityRaster);
  context->OMSetBlendState(blend, nullptr, 0xffffffff);
  context->OMSetDepthStencilState(depthState, (UINT)stencilValue & 0xff);
  context->IASetInputLayout(nullptr);
  context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  context->VSSetShader(clearVertex, nullptr, 0);
  context->PSSetShader(clearPixel, nullptr, 0);
  context->Draw(3, 0);
  if (!currentTarget)
    BackDrawn();
  UtilityDone();
}

} // namespace d11

// ---- the main thread's (RQES2Texture.cpp's) ----

void D11Texture::UploadMip(unsigned int mipLevel, const void *data) {
  NoteUploadAlpha(mipLevel, data); // PC (perf1)
  unsigned int mipsize = GetMipSize(mipLevel);
  // the pixels go into the queue when they fit; else the queue gets the
  // caller's pointer and is flushed, so the render thread has read them before
  // this returns (ES2Texture::UploadMip's)
  if (renderQueue->HasFree(mipsize + 64)) {
    renderQueue->QueueCommand(rqTextureMip);
    {
      const D11Texture *send = this;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->QueueData(&mipLevel, sizeof(mipLevel));
    renderQueue->QueueData(&mipsize, sizeof(mipsize));
    unsigned int padded = (mipsize + 3) & ~3;
    renderQueue->QueueData(&padded, sizeof(padded));
    renderQueue->QueueDataAligned(data, mipsize);
    renderQueue->ApplyQueued();
  } else {
    renderQueue->QueueCommand(rqTextureMip);
    {
      const D11Texture *send = this;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->QueueData(&mipLevel, sizeof(mipLevel));
    renderQueue->QueueData(&mipsize, sizeof(mipsize));
    {
      const unsigned int send = 0;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->QueueDataAligned(&data, sizeof(data));
    renderQueue->ApplyQueued();
    renderQueue->Flush();
  }
}

void D11Texture::Select(unsigned int slot) {
  selected[slot] = this;
  renderQueue->QueueCommand(rqSelectTexture);
  {
    const D11Texture *send = this;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->QueueData(&slot, sizeof(slot));
  renderQueue->ApplyQueued();
}

RQTexture *RQTexture::RQ_BACKEND_MEMBER(Create)(RQTextureFormat f,
                                                unsigned int w, unsigned int h,
                                                bool mips) {
  D11Texture *ret = new D11Texture(f, w, h, mips);
  renderQueue->QueueCommand(rqInitTexture);
  {
    const D11Texture *send = ret;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
  return ret;
}

void RQTexture::RQ_BACKEND_MEMBER(Delete)(RQTexture *toDelete) {
  for (unsigned int i = 0; i < 4; i++) {
    if (selected[i] == toDelete)
      selected[i] = NULL;
  }
  renderQueue->QueueCommand(rqDeleteTexture);
  {
    const D11Texture *send = (D11Texture *)toDelete;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
}

void RQTexture::RQ_BACKEND_MEMBER(CopyFromBackBuffer)(RQTexture *toTexture,
                                                      const int rect[8]) {
  renderQueue->QueueCommand(rqTextureFromBackBuffer);
  {
    const D11Texture *send = (D11Texture *)toTexture;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->QueueData(rect, 8 * sizeof(int));
  renderQueue->ApplyQueued();
}

RQRenderTarget *RQRenderTarget::RQ_BACKEND_MEMBER(Create)(
    unsigned int width, unsigned int height, RQTargetColorType colorType,
    RQTargetDepthType depthType) {
  D11RenderTarget *ret =
      new D11RenderTarget(width, height, colorType, depthType);
  renderQueue->QueueCommand(rqTargetCreate);
  {
    const D11RenderTarget *send = ret;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
  return ret;
}

RQRenderTarget *RQRenderTarget::RQ_BACKEND_MEMBER(Create)(
    unsigned int width, unsigned int height, RQTargetColorType colorType,
    RQRenderTarget *sharedDepth) {
  D11RenderTarget *ret = new D11RenderTarget(width, height, colorType,
                                             (D11RenderTarget *)sharedDepth);
  renderQueue->QueueCommand(rqTargetCreate);
  {
    const D11RenderTarget *send = ret;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
  return ret;
}

void RQRenderTarget::RQ_BACKEND_MEMBER(Select)(RQRenderTarget *toSelect,
                                               bool force) {
  if (selected != toSelect || force) {
    selected = toSelect;
    renderQueue->QueueCommand(rqTargetSelect);
    {
      const D11RenderTarget *send = (D11RenderTarget *)toSelect;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
    // culling is turned off while a square target is selected, back on
    // otherwise (RQES2Texture.cpp's)
    renderQueue->QueueCommand(rqDisableCull);
    {
      const unsigned int send =
          toSelect && toSelect->GetWidth() == toSelect->GetHeight();
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
  }
}

void RQRenderTarget::RQ_BACKEND_MEMBER(Delete)(RQRenderTarget *toDelete) {
  if (selected == toDelete) {
    renderQueue->QueueCommand(rqTargetSelect);
    {
      const D11RenderTarget *send = NULL;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
    selected = NULL;
  }
  renderQueue->QueueCommand(rqTargetDelete);
  {
    const D11RenderTarget *send = (D11RenderTarget *)toDelete;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
}

// ---- the render queue's ----

void RQ_Command_rqCleanup(char *&qData) {}

void RQ_Command_rqInitTexture(char *&qData) {
  D11Texture *tex = RQ_PopFromQueue<D11Texture *>(qData);
  tex->dxgiFormat =
      TextureFormat(tex->GetFormat(), tex->GetWidth(), tex->GetHeight(),
                    tex->conversion, tex->blockBytes);
  if (tex->conversion == CONVERT_UNSUPPORTED)
    PortLogWarn("renderer: Direct3D 11: texture format %d isn't PC's: black\n",
                (int)tex->GetFormat());
  tex->mips = tex->HasMips() ? MipCount(tex->GetWidth(), tex->GetHeight()) : 1;
  D3D11_TEXTURE2D_DESC desc = {};
  desc.Width = tex->GetWidth();
  desc.Height = tex->GetHeight();
  desc.MipLevels = tex->mips;
  desc.ArraySize = 1;
  desc.Format = tex->dxgiFormat;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_DEFAULT;
  // a texture the camera's copy can draw into (rqTextureFromBackBuffer); a
  // compressed one can't be
  desc.BindFlags = D3D11_BIND_SHADER_RESOURCE |
                   (tex->blockBytes ? 0 : D3D11_BIND_RENDER_TARGET);
  if (FAILED(d11::device->CreateTexture2D(&desc, nullptr, &tex->texture)))
    return;
  d11::device->CreateShaderResourceView(tex->texture, nullptr, &tex->view);
  if (!tex->blockBytes) {
    D3D11_RENDER_TARGET_VIEW_DESC target = {};
    target.Format = tex->dxgiFormat;
    target.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    target.Texture2D.MipSlice = 0;
    d11::device->CreateRenderTargetView(tex->texture, &target,
                                        &tex->targetView);
  }
}

void RQ_Command_rqDeleteTexture(char *&qData) {
  D11Texture *toDelete = RQ_PopFromQueue<D11Texture *>(qData);
  delete toDelete;
}

void RQ_Command_rqSelectTexture(char *&qData) {
  D11Texture *tex = RQ_PopFromQueue<D11Texture *>(qData);
  unsigned int slot = RQ_PopFromQueue<unsigned int>(qData);
  if (slot < D11_TEXTURE_SLOTS)
    slotTextures[slot] = tex;
}

void RQ_Command_rqTextureMipMode(char *&qData) {
  D11Texture *tex = RQ_PopFromQueue<D11Texture *>(qData);
  tex->mip = (RQMipMode)RQ_PopFromQueue<unsigned int>(qData);
}

void RQ_Command_rqTextureAniso(char *&qData) {
  D11Texture *tex = RQ_PopFromQueue<D11Texture *>(qData);
  tex->aniso = (RQAnisoMode)RQ_PopFromQueue<unsigned int>(qData);
}

void RQ_Command_rqTextureWrap(char *&qData) {
  D11Texture *tex = RQ_PopFromQueue<D11Texture *>(qData);
  tex->wrapS = (RQWrapMode)RQ_PopFromQueue<unsigned int>(qData);
  tex->wrapT = (RQWrapMode)RQ_PopFromQueue<unsigned int>(qData);
}

// a mip written with UpdateSubresource: in order with the draws, as GL's
// glTexImage2D (the runtime copies it)
void RQ_Command_rqTextureMip(char *&qData) {
  D11Texture *tex = RQ_PopFromQueue<D11Texture *>(qData);
  unsigned int level = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int size = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int dataSize = RQ_PopFromQueue<unsigned int>(qData);
  const void *imgData;
  if (dataSize)
    imgData = RQ_GetDataQueue(qData, size);
  else
    imgData = RQ_PopFromQueueAligned<const void *>(qData);
  if (!tex->texture || level >= tex->mips || !imgData ||
      tex->conversion == CONVERT_UNSUPPORTED)
    return;
  unsigned width = RQMax(tex->GetWidth() >> level, 1u);
  unsigned height = RQMax(tex->GetHeight() >> level, 1u);
  // DXT's data is whole 4x4 blocks (RQTexture::GetMipDimensions); its
  // decompression is at those sizes, and the texture takes the mip's corner
  unsigned convertWidth = width, convertHeight = height;
  if (tex->conversion == CONVERT_DXT) {
    convertWidth = RQMax(width, 4u);
    convertHeight = RQMax(height, 4u);
  }
  UINT bytesPerRow = 0;
  void *owned = NULL;
  const void *pixels = ConvertMip(tex, convertWidth, convertHeight, imgData,
                                  size, bytesPerRow, owned);
  d11::context->UpdateSubresource(tex->texture, level, nullptr, pixels,
                                  bytesPerRow, 0);
  if (owned)
    free(owned);
}

// the target's colour image in the targets' format (d11::ColourFormat:
// RGBA16_UNORM with Smooth Gradients' 16-bit targets, unorm, which clamps as
// PC's 8-bit ones do; else RGBA8)
static void MakeTargetColour(D11RenderTarget *target) {
  D11Texture *texture = target->Texture();
  ClearSlots(texture);
  texture->Release();
  D3D11_TEXTURE2D_DESC desc = {};
  desc.Width = target->imageWidth;
  desc.Height = target->imageHeight;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = d11::ColourFormat();
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_DEFAULT;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
  texture->dxgiFormat = desc.Format;
  texture->mips = 1;
  if (FAILED(d11::device->CreateTexture2D(&desc, nullptr, &texture->texture)))
    return;
  d11::device->CreateShaderResourceView(texture->texture, nullptr,
                                        &texture->view);
  d11::device->CreateRenderTargetView(texture->texture, nullptr,
                                      &texture->targetView);
#if defined(GTASA_PORT_RESHADE)
  if (d11::reshadeActive) {
    PortReShadeD3D11Resource(texture->texture, true);
    PortReShadeD3D11View(texture->view, true);
    PortReShadeD3D11View(texture->targetView, true);
  }
#endif
}

// a target's colour cleared to transparent black (a 565 one's alpha to 1),
// and its own depth to 1 and stencil to 0
static void ClearTarget(D11RenderTarget *target, bool depth) {
  const float black[4] = {0.0f, 0.0f, 0.0f,
                          target->GetColorType() == TCT_RGB_565 ? 1.0f : 0.0f};
  if (target->Texture()->targetView)
    d11::context->ClearRenderTargetView(target->Texture()->targetView, black);
  if (depth && target->depthView)
    d11::context->ClearDepthStencilView(
        target->depthView, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
}

void d11::TargetsSetFormat(DXGI_FORMAT format) {
  for (size_t i = 0; i < liveTargets.size(); i++) {
    D11Texture *texture = liveTargets[i]->Texture();
    if (texture->texture && texture->dxgiFormat == format)
      continue;
    MakeTargetColour(liveTargets[i]);
    ClearTarget(liveTargets[i], false);
  }
  d11::TargetChanged();
}

// a target's own depth at its images' size
// #6241: a target's own depth reported to add-ons, made or going
static void ReportTargetDepth(D11RenderTarget *target, bool created) {
#if defined(GTASA_PORT_RESHADE)
  if (!d11::reshadeActive || !target->depth)
    return;
  if (created) {
    PortReShadeD3D11Resource(target->depth, true);
    PortReShadeD3D11View(target->depthView, true);
  } else {
    PortReShadeD3D11View(target->depthView, false);
    PortReShadeD3D11Resource(target->depth, false);
  }
#else
  (void)target;
  (void)created;
#endif
}

static void MakeTargetDepth(D11RenderTarget *target) {
  ReportTargetDepth(target, false);
  D11Release(target->depthView);
  D11Release(target->depth);
  if (target->GetSharedDepth() || target->GetDepthType() == TDT_None)
    return;
  D3D11_TEXTURE2D_DESC desc = {};
  desc.Width = target->imageWidth;
  desc.Height = target->imageHeight;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_DEFAULT;
  desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
  if (SUCCEEDED(d11::device->CreateTexture2D(&desc, nullptr, &target->depth)))
    d11::device->CreateDepthStencilView(target->depth, nullptr,
                                        &target->depthView);
  ReportTargetDepth(target, true);
}

void RQ_Command_rqTargetCreate(char *&qData) {
  D11RenderTarget *target = RQ_PopFromQueue<D11RenderTarget *>(qData);
  MakeTargetColour(target);
  liveTargets.push_back(target);
  MakeTargetDepth(target);
  // cleared: colour to transparent black, depth to 1, stencil to 0
  ClearTarget(target, true);
}

namespace d11 {

void TargetScale(D11RenderTarget *target, float &x, float &y) {
  x = y = 1.0f;
  if (!target) {
    // the scene back buffer's (#5816); the video mode's is its own size
    if (SceneActive()) {
      unsigned width, height;
      TargetSize(NULL, width, height);
      x = (float)width / OS_ScreenGetWidth();
      y = (float)height / OS_ScreenGetHeight();
    }
    return;
  }
  if (target->imageWidth != target->GetWidth() ||
      target->imageHeight != target->GetHeight()) {
    x = (float)target->imageWidth / target->GetWidth();
    y = (float)target->imageHeight / target->GetHeight();
  }
}

void RescaleTarget(D11RenderTarget *target, unsigned width, unsigned height) {
  if (target->imageWidth == width && target->imageHeight == height)
    return;
  target->imageWidth = width;
  target->imageHeight = height;
  MakeTargetColour(target);
  MakeTargetDepth(target);
  ClearTarget(target, true);
  if (target == currentTarget)
    SetViewport(0, 0, width, height);
  TargetChanged();
}

} // namespace d11

// Render Scale (#5816): a rectangle of the game's numbers in a target of
// another size (TargetScale's)
static void ScaleRect(D11RenderTarget *target, int &x, int &y, unsigned &width,
                      unsigned &height) {
  float sx, sy;
  d11::TargetScale(target, sx, sy);
  if (sx == 1.0f && sy == 1.0f)
    return;
  int x1 = (int)floorf((x + (int)width) * sx + 0.5f),
      y1 = (int)floorf((y + (int)height) * sy + 0.5f);
  x = (int)floorf(x * sx + 0.5f);
  y = (int)floorf(y * sy + 0.5f);
  width = x1 > x ? (unsigned)(x1 - x) : 0;
  height = y1 > y ? (unsigned)(y1 - y) : 0;
}

void RQ_Command_rqTargetSelect(char *&qData) {
  D11RenderTarget *target = RQ_PopFromQueue<D11RenderTarget *>(qData);
  d11::currentTarget = target;
  unsigned width, height;
  d11::TargetSize(target, width, height);
  // RQES2Texture.cpp's: the back buffer's viewport is the video mode's (Render
  // Scale's scene back buffer's whole, #5816)
  if (!target && d11::SceneActive())
    d11::SetViewport(0, 0, width, height);
  else if (!target)
    d11::SetViewport(0, 0, OS_ScreenGetWidth(), OS_ScreenGetHeight());
  else
    d11::SetViewport(0, 0, width, height);
  d11::TargetChanged();
}

void RQ_Command_rqTargetDelete(char *&qData) {
  D11RenderTarget *target = RQ_PopFromQueue<D11RenderTarget *>(qData);
  for (size_t i = 0; i < liveTargets.size(); i++)
    if (liveTargets[i] == target) {
      liveTargets.erase(liveTargets.begin() + i);
      break;
    }
  if (target == d11::currentTarget) {
    d11::currentTarget = NULL;
    d11::TargetChanged();
  }
  d11::context->OMSetRenderTargets(0, nullptr, nullptr);
  d11::TargetChanged();
  ReportTargetDepth(target, false);
  D11Release(target->depthView);
  D11Release(target->depth);
  if (target->GetTexture())
    delete target->GetTexture();
  delete target;
}

// one axis of a blit's two rectangles clipped to their images' sizes
// (0..srcSize and 0..dstSize), as glBlitFramebuffer's: a cut from one cuts the
// matching length from the other, in their ratio. Either rectangle may run
// backwards (a flip). False when nothing is left (rq/vulkan/RQVKTexture.cpp's)
static bool ClipBlit(int32_t &s0, int32_t &s1, int32_t &d0, int32_t &d1,
                     int32_t srcSize, int32_t dstSize) {
  if (s0 == s1 || d0 == d1)
    return false;
  for (int pass = 0; pass < 2; pass++) {
    int32_t &a0 = pass ? d0 : s0, &a1 = pass ? d1 : s1, &b0 = pass ? s0 : d0,
            &b1 = pass ? s1 : d1;
    const int32_t size = pass ? dstSize : srcSize;
    const double scale = (double)(b1 - b0) / (double)(a1 - a0);
    const int32_t lo0 = a0, lo1 = a1, from0 = b0;
    int32_t c0 = RQMax(0, RQMin(lo0, size)), c1 = RQMax(0, RQMin(lo1, size));
    if (c0 == c1)
      return false;
    b0 = from0 + (int32_t)floor((c0 - lo0) * scale + 0.5);
    b1 = from0 + (int32_t)floor((c1 - lo0) * scale + 0.5);
    a0 = c0;
    a1 = c1;
    if (b0 == b1)
      return false;
  }
  return true;
}

// the camera's copy into a texture (basprigl.cpp), glBlitFramebuffer's
// rectangles: the back buffer's and the texture's top mip's, either upside
// down by its corners' order. A draw of the back buffer's rectangle over the
// texture's, sampled at texel centres with no filter, as the blit's nearest
// copy (rq/metal/RQMTLTexture.mm's)
void RQ_Command_rqTextureFromBackBuffer(char *&qData) {
  D11Texture *texture = RQ_PopFromQueue<D11Texture *>(qData);
  int rect[8];
  for (int i = 0; i < 8; i++)
    rect[i] = RQ_PopFromQueue<int>(qData);
  // Render Scale (#5816): a render target that copies the scene (CPostEffects'
  // front buffer) is made at the frame's scale (as far as the device's
  // largest texture allows), so the post effects keep the scene's pixels; the
  // copy's rectangles are the game's numbers in each image's own scale
  if (texture->GetTarget()) {
    D11RenderTarget *target = (D11RenderTarget *)texture->GetTarget();
    float scale = d11::SceneFrameScale();
    const float largest = (float)d11::LargestTexture();
    if (target->GetWidth() * scale > largest)
      scale = largest / target->GetWidth();
    if (target->GetHeight() * scale > largest)
      scale = largest / target->GetHeight();
    unsigned width = target->GetWidth(), height = target->GetHeight();
    if (d11::SceneFrameScale() != 1.0f)
      PortRendererScaledSize(scale < 1.0f ? 1.0f : scale, target->GetWidth(),
                             target->GetHeight(), width, height);
    d11::RescaleTarget(target, width, height);
  }
  if (!texture->texture || !texture->targetView || !UtilityShaders())
    return;
  D3D11_TEXTURE2D_DESC dstDesc;
  texture->texture->GetDesc(&dstDesc);
  unsigned backWidth, backHeight;
  d11::TargetSize(NULL, backWidth, backHeight);
  float srcX, srcY;
  d11::TargetScale(NULL, srcX, srcY);
  const float dstX = (float)dstDesc.Width / texture->GetWidth(),
              dstY = (float)dstDesc.Height / texture->GetHeight();
  int32_t sx0 = (int32_t)floorf(rect[0] * srcX + 0.5f),
          sy0 = (int32_t)floorf(rect[1] * srcY + 0.5f),
          sx1 = (int32_t)floorf(rect[2] * srcX + 0.5f),
          sy1 = (int32_t)floorf(rect[3] * srcY + 0.5f);
  int32_t dx0 = (int32_t)floorf(rect[4] * dstX + 0.5f),
          dy0 = (int32_t)floorf(rect[5] * dstY + 0.5f),
          dx1 = (int32_t)floorf(rect[6] * dstX + 0.5f),
          dy1 = (int32_t)floorf(rect[7] * dstY + 0.5f);
  const unsigned dstWidth = dstDesc.Width, dstHeight = dstDesc.Height;
  if (!ClipBlit(sx0, sx1, dx0, dx1, (int32_t)backWidth, (int32_t)dstWidth) ||
      !ClipBlit(sy0, sy1, dy0, dy1, (int32_t)backHeight, (int32_t)dstHeight))
    return;
  d11::ResolveBack();
  // the corners in the order of a strip: (x0, y0), (x1, y0), (x0, y1), (x1,
  // y1), each a texture row as a row (Direct3D's clip space has its first row
  // at y = 1, and the shader flips y as every vertex shader of the table:
  // RQDXBC.h), each sampled at the back buffer's matching point
  struct {
    float position[4][4];
    float uv[4][4];
  } corners;
  for (int i = 0; i < 4; i++) {
    float dx = (i & 1) ? dx1 : dx0, dy = (i & 2) ? dy1 : dy0;
    float sx = (i & 1) ? sx1 : sx0, sy = (i & 2) ? sy1 : sy0;
    corners.position[i][0] = dx / dstWidth * 2.0f - 1.0f;
    corners.position[i][1] = -(1.0f - dy / dstHeight * 2.0f);
    corners.position[i][2] = 0.0f;
    corners.position[i][3] = 1.0f;
    corners.uv[i][0] = sx / backWidth;
    corners.uv[i][1] = sy / backHeight;
    corners.uv[i][2] = corners.uv[i][3] = 0.0f;
  }
  D11Slice slice = d11::Constants(&corners, sizeof(corners));
  UINT first = slice.offset / 16, count = 16;
  ID3D11DeviceContext1 *context = d11::context;
  context->VSSetConstantBuffers1(dx::DX_UNIFORM_REGISTER, 1, &slice.buffer,
                                 &first, &count);
  // the texture's views out of the way: it's drawn to
  ID3D11ShaderResourceView *none[D11_TEXTURE_SLOTS] = {};
  context->PSSetShaderResources(dx::DX_TEXTURE_REGISTER, D11_TEXTURE_SLOTS,
                                none);
  context->VSSetShaderResources(dx::DX_TEXTURE_REGISTER, D11_TEXTURE_SLOTS,
                                none);
  context->OMSetRenderTargets(1, &texture->targetView, nullptr);
  D3D11_VIEWPORT viewport = {0.0f, 0.0f, (float)dstWidth, (float)dstHeight,
                             0.0f, 1.0f};
  context->RSSetViewports(1, &viewport);
  D3D11_RECT scissor = {0, 0, (LONG)dstWidth, (LONG)dstHeight};
  context->RSSetScissorRects(1, &scissor);
  context->RSSetState(utilityRaster);
  const bool rgb = texture->GetTarget() &&
                   texture->GetTarget()->GetColorType() == TCT_RGB_565;
  context->OMSetBlendState(copyBlends[rgb ? 1 : 0], nullptr, 0xffffffff);
  context->OMSetDepthStencilState(noDepthState, 0);
  context->IASetInputLayout(nullptr);
  context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
  context->VSSetShader(copyVertex, nullptr, 0);
  context->PSSetShader(copyPixel, nullptr, 0);
  ID3D11ShaderResourceView *back = d11::BackColorView();
  context->PSSetShaderResources(dx::DX_TEXTURE_REGISTER, 1, &back);
  ID3D11SamplerState *sampler =
      srcX == dstX && srcY == dstY ? copySampler : copyLinearSampler;
  context->PSSetSamplers(dx::DX_TEXTURE_REGISTER, 1, &sampler);
  context->Draw(4, 0);
  context->PSSetShaderResources(dx::DX_TEXTURE_REGISTER, D11_TEXTURE_SLOTS,
                                none);
  d11::UtilityDone();
}

// #6241: ReShade's effects' image to and from the back buffer's row order
// (RQD3D11Effects.cpp): the source drawn over the whole target, its first row
// the target's last, through the camera's copy's shaders (a strip of four
// corners, nearest, every channel)
bool d11::CopyTurnedOver(ID3D11ShaderResourceView *source,
                         ID3D11RenderTargetView *target, unsigned width,
                         unsigned height) {
  if (!source || !target || !UtilityShaders())
    return false;
  struct {
    float position[4][4];
    float uv[4][4];
  } corners;
  for (int i = 0; i < 4; i++) {
    // (x0, y0), (x1, y0), (x0, y1), (x1, y1): the target's top row samples
    // the source's bottom one (the vertex shaders flip y, RQDXBC.h, as for
    // rqTextureFromBackBuffer's corners)
    const float x = (i & 1) ? 1.0f : 0.0f, y = (i & 2) ? 1.0f : 0.0f;
    corners.position[i][0] = x * 2.0f - 1.0f;
    corners.position[i][1] = -(1.0f - y * 2.0f);
    corners.position[i][2] = 0.0f;
    corners.position[i][3] = 1.0f;
    corners.uv[i][0] = x;
    corners.uv[i][1] = 1.0f - y;
    corners.uv[i][2] = corners.uv[i][3] = 0.0f;
  }
  D11Slice slice = Constants(&corners, sizeof(corners));
  UINT first = slice.offset / 16, count = 16;
  ID3D11DeviceContext1 *context = d11::context;
  context->VSSetConstantBuffers1(dx::DX_UNIFORM_REGISTER, 1, &slice.buffer,
                                 &first, &count);
  ID3D11ShaderResourceView *none[D11_TEXTURE_SLOTS] = {};
  context->PSSetShaderResources(dx::DX_TEXTURE_REGISTER, D11_TEXTURE_SLOTS,
                                none);
  context->VSSetShaderResources(dx::DX_TEXTURE_REGISTER, D11_TEXTURE_SLOTS,
                                none);
  context->OMSetRenderTargets(1, &target, nullptr);
  D3D11_VIEWPORT viewport = {0.0f,          0.0f, (float)width,
                             (float)height, 0.0f, 1.0f};
  context->RSSetViewports(1, &viewport);
  D3D11_RECT scissor = {0, 0, (LONG)width, (LONG)height};
  context->RSSetScissorRects(1, &scissor);
  context->RSSetState(utilityRaster);
  context->OMSetBlendState(copyBlends[0], nullptr, 0xffffffff);
  context->OMSetDepthStencilState(noDepthState, 0);
  context->IASetInputLayout(nullptr);
  context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
  context->VSSetShader(copyVertex, nullptr, 0);
  context->PSSetShader(copyPixel, nullptr, 0);
  context->PSSetShaderResources(dx::DX_TEXTURE_REGISTER, 1, &source);
  context->PSSetSamplers(dx::DX_TEXTURE_REGISTER, 1, &copySampler);
  context->Draw(4, 0);
  context->PSSetShaderResources(dx::DX_TEXTURE_REGISTER, D11_TEXTURE_SLOTS,
                                none);
  // the target's out of the output too, before the source is read or drawn
  // again
  context->OMSetRenderTargets(0, nullptr, nullptr);
  UtilityDone();
  return true;
}

void RQ_Command_rqTargetViewport(char *&qData) {
  int x = RQ_PopFromQueue<int>(qData);
  int y = RQ_PopFromQueue<int>(qData);
  unsigned int width = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int height = RQ_PopFromQueue<unsigned int>(qData);
  ScaleRect(d11::currentTarget, x, y, width, height);
  d11::SetViewport(x, y, width, height);
}

void RQ_Command_rqTargetScissor(char *&qData) {
  int x = RQ_PopFromQueue<int>(qData);
  int y = RQ_PopFromQueue<int>(qData);
  unsigned int width = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int height = RQ_PopFromQueue<unsigned int>(qData);
  // RQES2Texture.cpp's: an empty rectangle turns the scissor test off; y
  // counts from the top, GL's from the bottom
  if (x + y + width + height == 0)
    d11::SetScissor(false, 0, 0, 0, 0);
  else {
    int targetHeight = d11::currentTarget ? (int)d11::currentTarget->GetHeight()
                                          : (int)OS_ScreenGetHeight();
    y = targetHeight - (int)(y + height);
    ScaleRect(d11::currentTarget, x, y, width, height);
    d11::SetScissor(true, x, y, width, height);
  }
}

// glClear's: inside the scissor when it's on, depth only while it's written
// (glDepthMask), stencil while its write mask has bits
void RQ_Command_rqTargetClear(char *&qData) {
  unsigned int flags = RQ_PopFromQueue<unsigned int>(qData);
  const RQVector *clearColor = RQ_GetFromQueue<RQVector>(qData);
  float clearDepth = RQ_PopFromQueue<float>(qData);
  int stencil = RQ_PopFromQueue<int>(qData);
  bool hasDepth = d11::TargetDepth(d11::currentTarget) != nullptr;
  bool color = (flags & CC_Color) != 0;
  bool depth = hasDepth && (flags & CC_Depth) && d11::DepthWriteEnabled();
  bool stencils = hasDepth && (flags & CC_Stencil) && d11::StencilWriteMask();
  if (!color && !depth && !stencils)
    return;
  unsigned width, height;
  d11::TargetSize(d11::currentTarget, width, height);
  int x0 = 0, y0 = 0, x1 = width, y1 = height;
  int sx, sy, sw, sh;
  if (d11::ClearRect(sx, sy, sw, sh)) {
    x0 = RQMax(sx, 0);
    y0 = RQMax(sy, 0);
    x1 = RQMin(sx + sw, (int)width);
    y1 = RQMin(sy + sh, (int)height);
    if (x1 <= x0 || y1 <= y0)
      return;
  }
#if defined(GTASA_PORT_RESHADE)
  // #6241: the add-ons' clear_render_target_view and clear_depth_stencil_view
  if (d11::reshadeActive) {
    if (color)
      PortReShadeD3D11ClearColour(d11::TargetView(d11::currentTarget),
                                  clearColor->arr);
    if (depth || stencils) {
      const uint8_t stencilValue = (uint8_t)stencil;
      PortReShadeD3D11ClearDepth(d11::TargetDepth(d11::currentTarget),
                                 depth ? &clearDepth : nullptr,
                                 stencils ? &stencilValue : nullptr);
    }
  }
#endif
  d11::Clear(color, depth, stencils, clearColor->arr, clearDepth, stencil, x0,
             y0, x1 - x0, y1 - y0);
}
