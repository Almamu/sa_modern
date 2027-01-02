// PC: the Direct3D 12 backend's textures and render targets (#6019), after
// rq/vulkan/RQVKTexture.cpp (rq/es2/RQES2Texture.cpp's commands). PC's formats:
// 8888 as it is, 888 widened to 8888, 565 as DXGI's B5G6R5 (red in the top
// bits, as GL's) where the device samples it, 5551 and 4444 widened (DXGI's
// have alpha in the top bits), luminance through the view's swizzle,
// DXT1/1A/3/5 as BC1, BC2 and BC3 (decompressed by RWMBR's DXTTextureSwizzler
// where the top level isn't whole blocks, which Direct3D 12 needs). Each
// texture's view is a slot of the shader-visible heap for its life (RQD3D12.h).
// A render target's texture is its colour, with a depth and stencil of its own
// or shared; the back buffer (RQD3D12Device.cpp) is the NULL target.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <vector>

#include "../../../../../platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../../../../OSWrapper/OS_BASE/OS/OSSystem.h"
#include "../../../../glue/renderer_glue.h"
#include "../RQVector.h"
#include "../vulkan/RQVKGLSL.h"
#include "RQD3D12.h"
#if defined(GTASA_PORT_RESHADE)
#include "../../../../../reshade/reshade_host.h" // #6241: ReShade (embedded)
#endif

// defined in DXTTextureSwizzler.cpp
void *ConvertDXTToRaw8888(const void *src, RQTextureFormat format,
                          unsigned int w, unsigned int h);

class D12Texture : public RQTexture {
public:
  D12Resource image;
  bool isTarget = false;
  // how a mip is converted at an upload (Convert), and its sampler's state
  // (GL's texture parameters)
  int conversion = 0;
  RQWrapMode wrapS = WM_Clamp, wrapT = WM_Clamp;
  RQMipMode mip = MM_None;
  RQAnisoMode aniso = AM_Normal;

  D12Texture(RQTextureFormat f, unsigned int w, unsigned int h, bool mips)
      : RQTexture(f, w, h, mips) {}
  D12Texture(RQRenderTarget *forTarget, unsigned int w, unsigned int h)
      : RQTexture(forTarget->GetColorType() == TCT_RGB_565 ? TF_RGB_565
                                                           : TF_RGBA_8888,
                  w, h, false) {
    target = forTarget;
    isTarget = true;
  }
  ~D12Texture() override;
  void UploadMip(unsigned int mipLevel, const void *data) override;
  void Select(unsigned int slot) override;
};

class D12RenderTarget : public RQRenderTarget {
public:
  D12Resource depth;
  unsigned imageWidth, imageHeight;
  D12RenderTarget(unsigned int width, unsigned int height,
                  RQTargetColorType colorType, RQTargetDepthType depthType)
      : RQRenderTarget(colorType, depthType), imageWidth(width),
        imageHeight(height) {
    targetTexture = new D12Texture(this, width, height);
  }
  D12RenderTarget(unsigned int width, unsigned int height,
                  RQTargetColorType colorType, D12RenderTarget *shared)
      : RQRenderTarget(colorType, shared->GetDepthType()), imageWidth(width),
        imageHeight(height) {
    sharedDepth = shared;
    targetTexture = new D12Texture(this, width, height);
  }
  D12Texture *Texture() { return (D12Texture *)targetTexture; }
};

namespace {

enum {
  CONVERT_NONE,
  CONVERT_RGB888,
  CONVERT_5551,
  CONVERT_4444,
  CONVERT_565,
  CONVERT_DXT,
  CONVERT_UNSUPPORTED,
};

D12Texture *slotTextures[3];
// GL's texture 0 (RQES2Texture.cpp's unbound unit): black
D12Resource blackImage;
// each sampler state's slot of the shader-visible sampler heap
std::map<unsigned, unsigned> samplers;
// the target bound for the draws (BindTarget), NULL with bound false
bool targetBound;

bool Samples(DXGI_FORMAT format) {
  D3D12_FEATURE_DATA_FORMAT_SUPPORT support = {format};
  return SUCCEEDED(d12::device->CheckFeatureSupport(
             D3D12_FEATURE_FORMAT_SUPPORT, &support, sizeof(support))) &&
         (support.Support1 & D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE);
}

// the resource's format for PC's texture format, how its data is converted,
// and its view's swizzle
DXGI_FORMAT TextureFormat(const D12Texture *tex, int &conversion,
                          UINT &mapping) {
  conversion = CONVERT_NONE;
  mapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
  switch (tex->GetFormat()) {
  case TF_RGBA_8888:
    return DXGI_FORMAT_R8G8B8A8_UNORM;
  case TF_RGB_888:
    conversion = CONVERT_RGB888;
    return DXGI_FORMAT_R8G8B8A8_UNORM;
  case TF_RGB_565:
    if (Samples(DXGI_FORMAT_B5G6R5_UNORM))
      return DXGI_FORMAT_B5G6R5_UNORM;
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
    mapping = D3D12_ENCODE_SHADER_4_COMPONENT_MAPPING(
        D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_0,
        D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_0,
        D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_0,
        D3D12_SHADER_COMPONENT_MAPPING_FORCE_VALUE_1);
    return DXGI_FORMAT_R8_UNORM;
  case TF_LA_88:
    mapping = D3D12_ENCODE_SHADER_4_COMPONENT_MAPPING(
        D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_0,
        D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_0,
        D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_0,
        D3D12_SHADER_COMPONENT_MAPPING_FROM_MEMORY_COMPONENT_1);
    return DXGI_FORMAT_R8G8_UNORM;
  case TF_DXT1:
  case TF_DXT1A:
  case TF_DXT3:
  case TF_DXT5: {
    // Direct3D 12 takes a block-compressed texture whose top level is whole
    // 4x4 blocks only
    if ((tex->GetWidth() & 3) || (tex->GetHeight() & 3)) {
      conversion = CONVERT_DXT;
      return DXGI_FORMAT_R8G8B8A8_UNORM;
    }
    static const DXGI_FORMAT bc[4] = {
        DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_BC2_UNORM,
        DXGI_FORMAT_BC3_UNORM};
    return bc[tex->GetFormat() - TF_DXT1];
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

// a mip's pixels as the resource's format has them (rq/vulkan's ConvertMip),
// in rows of rowBytes
std::vector<unsigned char> ConvertMip(const D12Texture *tex, unsigned width,
                                      unsigned height, const void *data,
                                      unsigned size) {
  const unsigned char *src = (const unsigned char *)data;
  std::vector<unsigned char> out;
  if (tex->conversion == CONVERT_NONE) {
    out.assign(src, src + size);
    return out;
  }
  out.resize((size_t)width * height * 4);
  if (tex->conversion == CONVERT_DXT) {
    void *raw = ConvertDXTToRaw8888(data, tex->GetFormat(), width, height);
    if (raw) {
      memcpy(&out[0], raw, out.size());
      free(raw);
    }
    return out;
  }
  unsigned char *dst = &out[0];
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
    default:
      dst[0] = dst[1] = dst[2] = 0;
      dst[3] = 255;
      break;
    }
  }
  return out;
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

// the resource's view in its slot of the shader-visible heap
void MakeView(D12Resource &image, UINT mapping) {
  D3D12_SHADER_RESOURCE_VIEW_DESC view = {};
  view.Format = image.format;
  view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
  view.Shader4ComponentMapping = mapping;
  view.Texture2D.MipLevels = image.mips;
  if (image.srv == ~0u)
    image.srv = d12::AllocateDescriptor(d12::HEAP_SRV);
  d12::device->CreateShaderResourceView(
      image.resource, &view, d12::CpuDescriptor(d12::HEAP_SRV, image.srv));
}

// the texture's sampler state (GL's texture parameters), its slot made the
// first time it's wanted (rq/vulkan's Sampler)
unsigned Sampler(RQWrapMode wrapS, RQWrapMode wrapT, RQMipMode mip,
                 RQAnisoMode aniso) {
  unsigned key = wrapS | wrapT << 1 | mip << 2 | aniso << 4;
  std::map<unsigned, unsigned>::iterator found = samplers.find(key);
  if (found != samplers.end())
    return found->second;
  D3D12_SAMPLER_DESC desc = {};
  // GL_LINEAR (the base level only), GL_LINEAR_MIPMAP_NEAREST or
  // GL_LINEAR_MIPMAP_LINEAR; RQES2Texture.cpp's anisotropy: 2, or 4 for
  // AM_High
  desc.Filter = mip == MM_LinearLinear ? D3D12_FILTER_MIN_MAG_MIP_LINEAR
                                       : D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
  if (RQHasCap(RQC_Aniso)) {
    desc.Filter = D3D12_FILTER_ANISOTROPIC;
    desc.MaxAnisotropy = aniso == AM_High ? 4 : 2;
  }
  desc.AddressU = wrapS == WM_Repeat ? D3D12_TEXTURE_ADDRESS_MODE_WRAP
                                     : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
  desc.AddressV = wrapT == WM_Repeat ? D3D12_TEXTURE_ADDRESS_MODE_WRAP
                                     : D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
  desc.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
  desc.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
  desc.MinLOD = 0.0f;
  desc.MaxLOD = mip == MM_None ? 0.0f : D3D12_FLOAT32_MAX;
  unsigned slot = d12::AllocateDescriptor(d12::HEAP_SAMPLER);
  d12::device->CreateSampler(&desc,
                             d12::CpuDescriptor(d12::HEAP_SAMPLER, slot));
  samplers[key] = slot;
  return slot;
}

// what a slot's draws read: its texture, or the black one
const D12Resource *SlotImage(unsigned slot) {
  D12Texture *tex = slotTextures[slot];
  return tex && tex->image.resource && tex->image.srv != ~0u ? &tex->image
                                                             : &blackImage;
}

} // namespace

D12Texture::~D12Texture() {
  for (unsigned i = 0; i < 3; i++) {
    if (slotTextures[i] == this)
      slotTextures[i] = nullptr;
  }
  d12::DestroyResource(image);
}

namespace d12 {

D12Resource *TargetColor(D12RenderTarget *target) {
  return target ? &target->Texture()->image : BackDraw();
}

D12Resource *TargetDepth(D12RenderTarget *target) {
  if (!target)
    return BackDepth();
  if (target->GetSharedDepth())
    target = (D12RenderTarget *)target->GetSharedDepth();
  return target->depth.resource ? &target->depth : nullptr;
}

void TargetSize(D12RenderTarget *target, unsigned &width, unsigned &height) {
  D12Resource *color = TargetColor(target);
  width = color->width;
  height = color->height;
}

void TargetChanged() { targetBound = false; }

void PrepareTextures(unsigned samplerMask) {
  for (unsigned slot = 0; slot < 3; slot++) {
    D12Texture *tex = slotTextures[slot];
    if (!(samplerMask & (1u << slot)) || !tex || !tex->image.resource)
      continue;
    // a render target drawn to (or a texture copied into), then sampled
    Transition(tex->image, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
                               D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    // the selected target sampled while it's drawn to: GL's undefined
    // feedback loop, which Direct3D 12 can't bind; its colour goes back to
    // being drawn to at BindTarget
    if (tex->isTarget && tex->GetTarget() == (RQRenderTarget *)currentTarget)
      targetBound = false;
  }
}

D3D12_GPU_DESCRIPTOR_HANDLE TextureView(unsigned slot) {
  return GpuDescriptor(HEAP_SRV, SlotImage(slot)->srv);
}

D3D12_GPU_DESCRIPTOR_HANDLE TextureSampler(unsigned slot) {
  D12Texture *tex = slotTextures[slot];
  return GpuDescriptor(
      HEAP_SAMPLER, tex && SlotImage(slot) == &tex->image
                        ? Sampler(tex->wrapS, tex->wrapT, tex->mip, tex->aniso)
                        : Sampler(WM_Clamp, WM_Clamp, MM_None, AM_Normal));
}

// the black texture: a pixel copied in
void TexturesInit() {
  if (!CreateTexture(blackImage, 1, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM,
                     D3D12_RESOURCE_FLAG_NONE))
    return;
  MakeView(blackImage, D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING);
  D12Slice slice = Allocate(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT,
                            D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
  static const unsigned char black[4] = {0, 0, 0, 255};
  memcpy(slice.mapped, black, sizeof(black));
  D3D12_TEXTURE_COPY_LOCATION dst = {}, src = {};
  dst.pResource = blackImage.resource;
  dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  src.pResource = slice.buffer;
  src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
  src.PlacedFootprint.Offset = slice.offset;
  src.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  src.PlacedFootprint.Footprint.Width = 1;
  src.PlacedFootprint.Footprint.Height = 1;
  src.PlacedFootprint.Footprint.Depth = 1;
  src.PlacedFootprint.Footprint.RowPitch = D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;
  FlushBarriers();
  Cmd()->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
  Transition(blackImage, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
                             D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
}

void BindTarget() {
  D12Resource *color = TargetColor(currentTarget);
  if (!currentTarget)
    BackDrawn();
  D12Resource *depth = TargetDepth(currentTarget);
  Transition(*color, D3D12_RESOURCE_STATE_RENDER_TARGET);
  if (depth)
    Transition(*depth, D3D12_RESOURCE_STATE_DEPTH_WRITE);
  FlushBarriers();
  if (targetBound)
    return;
  D3D12_CPU_DESCRIPTOR_HANDLE rtv = CpuDescriptor(HEAP_RTV, color->rtv);
  D3D12_CPU_DESCRIPTOR_HANDLE dsv = {};
  if (depth)
    dsv = CpuDescriptor(HEAP_DSV, depth->dsv);
  Cmd()->OMSetRenderTargets(1, &rtv, FALSE, depth ? &dsv : nullptr);
  targetBound = true;
#if defined(GTASA_PORT_RESHADE)
  // #6241: the add-ons' bind_render_targets_and_depth_stencil
  if (reshadeActive) {
    const uintptr_t colourView = rtv.ptr;
    PortReShadeD3D12BindTargets(Cmd(), 1, &colourView, depth ? dsv.ptr : 0);
  }
#endif
}

} // namespace d12

// ---- the main thread's (RQES2Texture.cpp's) ----

void D12Texture::UploadMip(unsigned int mipLevel, const void *data) {
  NoteUploadAlpha(mipLevel, data); // PC (perf1)
  unsigned int mipsize = GetMipSize(mipLevel);
  // the pixels go into the queue when they fit; else the queue gets the
  // caller's pointer and is flushed, so the render thread has read them before
  // this returns (ES2Texture::UploadMip's). The room is asked for before the
  // command is begun, as rq/vulkan's: HasFree may have to wrap the queue, which
  // it can't with a command's bytes queued and not yet applied (it aborted with
  // "the render queue overran its reservation" once the 3D scene streamed in)
  const D12Texture *send = this;
  const bool fits = renderQueue->HasFree(mipsize + 64);
  renderQueue->QueueCommand(rqTextureMip);
  renderQueue->QueueData(&send, sizeof(send));
  renderQueue->QueueData(&mipLevel, sizeof(mipLevel));
  renderQueue->QueueData(&mipsize, sizeof(mipsize));
  if (fits) {
    unsigned int padded = (mipsize + 3) & ~3;
    renderQueue->QueueData(&padded, sizeof(padded));
    renderQueue->QueueDataAligned(data, mipsize);
    renderQueue->ApplyQueued();
  } else {
    const unsigned int none = 0;
    renderQueue->QueueData(&none, sizeof(none));
    renderQueue->QueueDataAligned(&data, sizeof(data));
    renderQueue->ApplyQueued();
    renderQueue->Flush();
  }
}

void D12Texture::Select(unsigned int slot) {
  selected[slot] = this;
  renderQueue->QueueCommand(rqSelectTexture);
  const D12Texture *send = this;
  renderQueue->QueueData(&send, sizeof(send));
  renderQueue->QueueData(&slot, sizeof(slot));
  renderQueue->ApplyQueued();
}

RQTexture *RQTexture::RQ_BACKEND_MEMBER(Create)(RQTextureFormat f,
                                                unsigned int w, unsigned int h,
                                                bool mips) {
  D12Texture *ret = new D12Texture(f, w, h, mips);
  renderQueue->QueueCommand(rqInitTexture);
  const D12Texture *send = ret;
  renderQueue->QueueData(&send, sizeof(send));
  renderQueue->ApplyQueued();
  return ret;
}

void RQTexture::RQ_BACKEND_MEMBER(Delete)(RQTexture *toDelete) {
  for (unsigned int i = 0; i < 4; i++) {
    if (selected[i] == toDelete)
      selected[i] = nullptr;
  }
  renderQueue->QueueCommand(rqDeleteTexture);
  const D12Texture *send = (D12Texture *)toDelete;
  renderQueue->QueueData(&send, sizeof(send));
  renderQueue->ApplyQueued();
}

void RQTexture::RQ_BACKEND_MEMBER(CopyFromBackBuffer)(RQTexture *toTexture,
                                                      const int rect[8]) {
  renderQueue->QueueCommand(rqTextureFromBackBuffer);
  const D12Texture *send = (D12Texture *)toTexture;
  renderQueue->QueueData(&send, sizeof(send));
  renderQueue->QueueData(rect, 8 * sizeof(int));
  renderQueue->ApplyQueued();
}

RQRenderTarget *RQRenderTarget::RQ_BACKEND_MEMBER(Create)(
    unsigned int width, unsigned int height, RQTargetColorType colorType,
    RQTargetDepthType depthType) {
  D12RenderTarget *ret =
      new D12RenderTarget(width, height, colorType, depthType);
  renderQueue->QueueCommand(rqTargetCreate);
  const D12RenderTarget *send = ret;
  renderQueue->QueueData(&send, sizeof(send));
  renderQueue->ApplyQueued();
  return ret;
}

RQRenderTarget *RQRenderTarget::RQ_BACKEND_MEMBER(Create)(
    unsigned int width, unsigned int height, RQTargetColorType colorType,
    RQRenderTarget *sharedDepth) {
  D12RenderTarget *ret = new D12RenderTarget(width, height, colorType,
                                             (D12RenderTarget *)sharedDepth);
  renderQueue->QueueCommand(rqTargetCreate);
  const D12RenderTarget *send = ret;
  renderQueue->QueueData(&send, sizeof(send));
  renderQueue->ApplyQueued();
  return ret;
}

void RQRenderTarget::RQ_BACKEND_MEMBER(Select)(RQRenderTarget *toSelect,
                                               bool force) {
  if (selected != toSelect || force) {
    selected = toSelect;
    renderQueue->QueueCommand(rqTargetSelect);
    const D12RenderTarget *send = (D12RenderTarget *)toSelect;
    renderQueue->QueueData(&send, sizeof(send));
    renderQueue->ApplyQueued();
    // culling is turned off while a square target is selected, back on
    // otherwise (RQES2Texture.cpp's)
    renderQueue->QueueCommand(rqDisableCull);
    const unsigned int square =
        toSelect && toSelect->GetWidth() == toSelect->GetHeight();
    renderQueue->QueueData(&square, sizeof(square));
    renderQueue->ApplyQueued();
  }
}

void RQRenderTarget::RQ_BACKEND_MEMBER(Delete)(RQRenderTarget *toDelete) {
  if (selected == toDelete) {
    renderQueue->QueueCommand(rqTargetSelect);
    const D12RenderTarget *none = nullptr;
    renderQueue->QueueData(&none, sizeof(none));
    renderQueue->ApplyQueued();
    selected = nullptr;
  }
  renderQueue->QueueCommand(rqTargetDelete);
  const D12RenderTarget *send = (D12RenderTarget *)toDelete;
  renderQueue->QueueData(&send, sizeof(send));
  renderQueue->ApplyQueued();
}

// ---- the render queue's ----

void RQ_Command_rqCleanup(char *&qData) {}

void RQ_Command_rqInitTexture(char *&qData) {
  D12Texture *tex = RQ_PopFromQueue<D12Texture *>(qData);
  UINT mapping;
  DXGI_FORMAT format = TextureFormat(tex, tex->conversion, mapping);
  if (tex->conversion == CONVERT_UNSUPPORTED)
    PortLogWarn("renderer: Direct3D 12: texture format %d isn't PC's: black\n",
                (int)tex->GetFormat());
  // an RGBA8 texture can be drawn to: the camera's copy of the back buffer
  // into it (rqTextureFromBackBuffer), as Direct3D 11's
  if (!d12::CreateTexture(
          tex->image, tex->GetWidth(), tex->GetHeight(),
          tex->HasMips() ? MipCount(tex->GetWidth(), tex->GetHeight()) : 1,
          format,
          format == DXGI_FORMAT_R8G8B8A8_UNORM
              ? D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET
              : D3D12_RESOURCE_FLAG_NONE))
    return;
  MakeView(tex->image, mapping);
}

void RQ_Command_rqDeleteTexture(char *&qData) {
  D12Texture *toDelete = RQ_PopFromQueue<D12Texture *>(qData);
  delete toDelete;
}

void RQ_Command_rqSelectTexture(char *&qData) {
  D12Texture *tex = RQ_PopFromQueue<D12Texture *>(qData);
  unsigned int slot = RQ_PopFromQueue<unsigned int>(qData);
  if (slot < 3)
    slotTextures[slot] = tex;
}

void RQ_Command_rqTextureMipMode(char *&qData) {
  D12Texture *tex = RQ_PopFromQueue<D12Texture *>(qData);
  tex->mip = (RQMipMode)RQ_PopFromQueue<unsigned int>(qData);
}

void RQ_Command_rqTextureAniso(char *&qData) {
  D12Texture *tex = RQ_PopFromQueue<D12Texture *>(qData);
  tex->aniso = (RQAnisoMode)RQ_PopFromQueue<unsigned int>(qData);
}

void RQ_Command_rqTextureWrap(char *&qData) {
  D12Texture *tex = RQ_PopFromQueue<D12Texture *>(qData);
  tex->wrapS = (RQWrapMode)RQ_PopFromQueue<unsigned int>(qData);
  tex->wrapT = (RQWrapMode)RQ_PopFromQueue<unsigned int>(qData);
}

// a mip copied in through the frame's ring, in the frame's commands: the queue
// runs them after the frames before, and the barriers put the copy after this
// frame's draws so far that sample the texture (GL's order: the earlier draws
// see the old mip, the later ones the new)
void RQ_Command_rqTextureMip(char *&qData) {
  D12Texture *tex = RQ_PopFromQueue<D12Texture *>(qData);
  unsigned int level = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int size = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int dataSize = RQ_PopFromQueue<unsigned int>(qData);
  const void *imgData;
  if (dataSize)
    imgData = RQ_GetDataQueue(qData, size);
  else
    imgData = RQ_PopFromQueueAligned<const void *>(qData);
  if (!tex->image.resource || level >= tex->image.mips || !imgData ||
      tex->conversion == CONVERT_UNSUPPORTED)
    return;
  unsigned width = RQMax(tex->GetWidth() >> level, 1u);
  unsigned height = RQMax(tex->GetHeight() >> level, 1u);
  // DXT's data is whole 4x4 blocks (RQTexture::GetMipDimensions)
  unsigned dataWidth = width, dataHeight = height;
  bool blocks = tex->image.format == DXGI_FORMAT_BC1_UNORM ||
                tex->image.format == DXGI_FORMAT_BC2_UNORM ||
                tex->image.format == DXGI_FORMAT_BC3_UNORM;
  if (blocks || tex->conversion == CONVERT_DXT) {
    dataWidth = RQMax(width, 4u);
    dataHeight = RQMax(height, 4u);
  }
  std::vector<unsigned char> pixels =
      ConvertMip(tex, dataWidth, dataHeight, imgData, size);
  if (pixels.empty())
    return;
  D3D12_RESOURCE_DESC desc = tex->image.resource->GetDesc();
  D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint;
  UINT rows;
  UINT64 rowBytes, total;
  d12::device->GetCopyableFootprints(&desc, level, 1, 0, &footprint, &rows,
                                     &rowBytes, &total);
  D12Slice slice = d12::Allocate(total, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
  // the source's rows (of blocks, for BC) into the footprint's pitch
  size_t sourceRow = pixels.size() / rows;
  for (UINT row = 0; row < rows; row++)
    memcpy((char *)slice.mapped + (size_t)row * footprint.Footprint.RowPitch,
           &pixels[(size_t)row * sourceRow],
           (size_t)RQMin<UINT64>(rowBytes, sourceRow));
  footprint.Offset = slice.offset;
  D3D12_TEXTURE_COPY_LOCATION dst = {}, src = {};
  dst.pResource = tex->image.resource;
  dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  dst.SubresourceIndex = level;
  src.pResource = slice.buffer;
  src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
  src.PlacedFootprint = footprint;
  d12::Transition(tex->image, D3D12_RESOURCE_STATE_COPY_DEST);
  d12::FlushBarriers();
  d12::Cmd()->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
}

// the render targets made and not deleted: made again in the targets' format
// when Smooth Gradients changes (d12::TargetsSetFormat)
static std::vector<D12RenderTarget *> liveTargets;

// the target's colour at its image's size in the targets' format
// (d12::ColourFormat: RGBA16_UNORM with Smooth Gradients' 16-bit targets,
// #5614, else RGBA8), with its views, cleared to transparent black (a 565
// one's alpha to 1), as rq/vulkan's
static void MakeTargetColour(D12RenderTarget *target) {
  D12Texture *texture = target->Texture();
  d12::DestroyResource(texture->image);
  D3D12_CLEAR_VALUE clear = {};
  clear.Format = d12::ColourFormat();
  if (!d12::CreateTexture(texture->image, target->imageWidth,
                          target->imageHeight, 1, clear.Format,
                          D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, 1, &clear))
    return;
  // GL_RGB's texture (RQES2Texture.cpp's 565 target) samples an alpha of 1
  MakeView(texture->image,
           target->GetColorType() == TCT_RGB_565
               ? D3D12_ENCODE_SHADER_4_COMPONENT_MAPPING(0, 1, 2, 5)
               : D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING);
  texture->image.rtv = d12::AllocateDescriptor(d12::HEAP_RTV);
  d12::device->CreateRenderTargetView(
      texture->image.resource, nullptr,
      d12::CpuDescriptor(d12::HEAP_RTV, texture->image.rtv));
  d12::ReportResource(texture->image); // #6241
  static const float transparent[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  d12::Cmd()->ClearRenderTargetView(
      d12::CpuDescriptor(d12::HEAP_RTV, texture->image.rtv), transparent, 0,
      nullptr);
}

// the target's own depth and stencil at its image's size, cleared
static void MakeTargetDepth(D12RenderTarget *target) {
  d12::DestroyResource(target->depth);
  if (target->GetSharedDepth() || target->GetDepthType() == TDT_None)
    return;
  D3D12_CLEAR_VALUE depthClear = {};
  depthClear.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
  depthClear.DepthStencil.Depth = 1.0f;
  if (!d12::CreateTexture(target->depth, target->imageWidth,
                          target->imageHeight, 1, DXGI_FORMAT_D24_UNORM_S8_UINT,
                          D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL |
                              D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE,
                          1, &depthClear))
    return;
  target->depth.dsv = d12::AllocateDescriptor(d12::HEAP_DSV);
  d12::device->CreateDepthStencilView(
      target->depth.resource, nullptr,
      d12::CpuDescriptor(d12::HEAP_DSV, target->depth.dsv));
  d12::ReportResource(target->depth); // #6241
  d12::Cmd()->ClearDepthStencilView(
      d12::CpuDescriptor(d12::HEAP_DSV, target->depth.dsv),
      D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);
}

void RQ_Command_rqTargetCreate(char *&qData) {
  D12RenderTarget *target = RQ_PopFromQueue<D12RenderTarget *>(qData);
  MakeTargetColour(target);
  MakeTargetDepth(target);
  liveTargets.push_back(target);
}

namespace d12 {

void TargetsSetFormat(DXGI_FORMAT format) {
  for (size_t i = 0; i < liveTargets.size(); i++) {
    D12Texture *texture = liveTargets[i]->Texture();
    if (!texture->image.resource || texture->image.format != format)
      MakeTargetColour(liveTargets[i]);
  }
  TargetChanged();
}

void TargetScale(D12RenderTarget *target, float &x, float &y) {
  x = y = 1.0f;
  if (!target) {
    // the scene back buffer's (#5816); the video mode's is its own size
    if (SceneActive()) {
      unsigned width, height;
      TargetSize(nullptr, width, height);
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

void RescaleTarget(D12RenderTarget *target, unsigned width, unsigned height) {
  if (target->imageWidth == width && target->imageHeight == height)
    return;
  target->imageWidth = width;
  target->imageHeight = height;
  MakeTargetColour(target);
  MakeTargetDepth(target);
  if (target == currentTarget)
    SetViewport(0, 0, width, height);
  TargetChanged();
}

} // namespace d12

// Render Scale (#5816): a rectangle of the game's numbers in a target of
// another size (TargetScale's)
static void ScaleRect(D12RenderTarget *target, int &x, int &y, unsigned &width,
                      unsigned &height) {
  float sx, sy;
  d12::TargetScale(target, sx, sy);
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
  D12RenderTarget *target = RQ_PopFromQueue<D12RenderTarget *>(qData);
  d12::currentTarget = target;
  unsigned width, height;
  d12::TargetSize(target, width, height);
  // RQES2Texture.cpp's: the back buffer's viewport is the video mode's (Render
  // Scale's scene back buffer's whole, #5816)
  if (!target && d12::SceneActive())
    d12::SetViewport(0, 0, width, height);
  else if (!target)
    d12::SetViewport(0, 0, OS_ScreenGetWidth(), OS_ScreenGetHeight());
  else
    d12::SetViewport(0, 0, width, height);
  d12::TargetChanged();
}

void RQ_Command_rqTargetDelete(char *&qData) {
  D12RenderTarget *target = RQ_PopFromQueue<D12RenderTarget *>(qData);
  for (size_t i = 0; i < liveTargets.size(); i++)
    if (liveTargets[i] == target) {
      liveTargets.erase(liveTargets.begin() + i);
      break;
    }
  if (target == d12::currentTarget) {
    d12::currentTarget = nullptr;
    d12::TargetChanged();
  }
  if (target->GetTexture())
    delete target->GetTexture();
  d12::DestroyResource(target->depth);
  delete target;
}

// one axis of a blit's two rectangles clipped to their images' sizes
// (0..srcSize and 0..dstSize), as glBlitFramebuffer's: a cut from one cuts the
// matching length from the other, in their ratio. Either rectangle may run
// backwards (a flip). False when nothing is left (rq/vulkan's)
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

// the camera's copy of the back buffer into a texture (basprigl.cpp),
// glBlitFramebuffer's rectangles: the back buffer's and the texture's top
// mip's, either upside down by its corners' order. Direct3D 12 has no blit: a
// strip of the rectangle's four corners is drawn into the texture with the
// shared copy shaders (RQVKGLSL.h's copyVertex and copyPixel, #6018), the back
// buffer sampled at their matching points, as Direct3D 11's
void RQ_Command_rqTextureFromBackBuffer(char *&qData) {
  D12Texture *texture = RQ_PopFromQueue<D12Texture *>(qData);
  int rect[8];
  for (int i = 0; i < 8; i++)
    rect[i] = RQ_PopFromQueue<int>(qData);
  // Render Scale (#5816): a render target that copies the scene (CPostEffects'
  // front buffer) is made at the frame's scale (as far as the device's
  // largest texture allows), so the post effects keep the scene's pixels; the
  // copy's rectangles are the game's numbers in each image's own scale (as
  // Direct3D 11's)
  if (texture->isTarget) {
    D12RenderTarget *target = (D12RenderTarget *)texture->GetTarget();
    float scale = d12::SceneFrameScale();
    const float largest = (float)d12::LargestTexture();
    if (target->GetWidth() * scale > largest)
      scale = largest / target->GetWidth();
    if (target->GetHeight() * scale > largest)
      scale = largest / target->GetHeight();
    unsigned width = target->GetWidth(), height = target->GetHeight();
    if (d12::SceneFrameScale() != 1.0f)
      PortRendererScaledSize(scale < 1.0f ? 1.0f : scale, target->GetWidth(),
                             target->GetHeight(), width, height);
    d12::RescaleTarget(target, width, height);
  }
  D12Resource &image = texture->image;
  // an RGBA8 texture, or a render target's colour (16 bits with Smooth
  // Gradients', #5614)
  const bool wide = image.format == DXGI_FORMAT_R16G16B16A16_UNORM;
  if (!image.resource ||
      (image.format != DXGI_FORMAT_R8G8B8A8_UNORM && !wide) ||
      !(image.resource->GetDesc().Flags &
        D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET))
    return;
  // a 565 target's alpha stays as it is (GL_RGB's: its view reads 1)
  const bool rgb =
      texture->isTarget && texture->GetTarget()->GetColorType() == TCT_RGB_565;
  static ID3D12PipelineState *pipelines[2][2];
  static bool tried[2][2];
  if (!tried[wide][rgb]) {
    tried[wide][rgb] = true;
    pipelines[wide][rgb] = d12::UtilityPipeline(vk::copyVertex, vk::copyPixel,
                                                image.format, rgb ? 0x7 : 0xf);
    if (!pipelines[wide][rgb])
      PortLogWarn("renderer: Direct3D 12: no copy shaders: the camera's "
                  "copies of the back buffer are left out\n");
  }
  ID3D12PipelineState *pipeline = pipelines[wide][rgb];
  if (!pipeline)
    return;
  if (image.rtv == ~0u) {
    image.rtv = d12::AllocateDescriptor(d12::HEAP_RTV);
    D3D12_RENDER_TARGET_VIEW_DESC view = {};
    view.Format = image.format;
    view.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
    d12::device->CreateRenderTargetView(
        image.resource, &view, d12::CpuDescriptor(d12::HEAP_RTV, image.rtv));
  }
  d12::ResolveBack();
  D12Resource *back = d12::BackColor();
  const unsigned backWidth = back->width, backHeight = back->height;
  const unsigned dstWidth = image.width, dstHeight = image.height;
  float srcX, srcY;
  d12::TargetScale(nullptr, srcX, srcY);
  const float dstX = (float)dstWidth / texture->GetWidth(),
              dstY = (float)dstHeight / texture->GetHeight();
  int32_t sx0 = (int32_t)floorf(rect[0] * srcX + 0.5f),
          sy0 = (int32_t)floorf(rect[1] * srcY + 0.5f),
          sx1 = (int32_t)floorf(rect[2] * srcX + 0.5f),
          sy1 = (int32_t)floorf(rect[3] * srcY + 0.5f);
  int32_t dx0 = (int32_t)floorf(rect[4] * dstX + 0.5f),
          dy0 = (int32_t)floorf(rect[5] * dstY + 0.5f),
          dx1 = (int32_t)floorf(rect[6] * dstX + 0.5f),
          dy1 = (int32_t)floorf(rect[7] * dstY + 0.5f);
  if (!ClipBlit(sx0, sx1, dx0, dx1, (int32_t)backWidth, (int32_t)dstWidth) ||
      !ClipBlit(sy0, sy1, dy0, dy1, (int32_t)backHeight, (int32_t)dstHeight))
    return;
  // the corners in a strip's order, each a texture row as a row (the shader
  // flips y as every vertex shader of the table does: RQDXBC.h), each sampled
  // at the back buffer's matching point
  struct {
    float position[4][4];
    float uv[4][4];
  } corners;
  for (int i = 0; i < 4; i++) {
    float x = (float)((i & 1) ? dx1 : dx0), y = (float)((i & 2) ? dy1 : dy0);
    float u = (float)((i & 1) ? sx1 : sx0), v = (float)((i & 2) ? sy1 : sy0);
    corners.position[i][0] = x / dstWidth * 2.0f - 1.0f;
    corners.position[i][1] = -(1.0f - y / dstHeight * 2.0f);
    corners.position[i][2] = 0.0f;
    corners.position[i][3] = 1.0f;
    corners.uv[i][0] = u / backWidth;
    corners.uv[i][1] = v / backHeight;
    corners.uv[i][2] = corners.uv[i][3] = 0.0f;
  }
  D12Slice slice = d12::Allocate(
      sizeof(corners), D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT);
  memcpy(slice.mapped, &corners, sizeof(corners));
  d12::Transition(*back, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
  d12::Transition(image, D3D12_RESOURCE_STATE_RENDER_TARGET);
  d12::FlushBarriers();
  ID3D12GraphicsCommandList *cmd = d12::Cmd();
  D3D12_CPU_DESCRIPTOR_HANDLE rtv =
      d12::CpuDescriptor(d12::HEAP_RTV, image.rtv);
  cmd->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
  D3D12_VIEWPORT viewport = {0.0f, 0.0f, (float)dstWidth, (float)dstHeight,
                             0.0f, 1.0f};
  D3D12_RECT scissor = {0, 0, (LONG)dstWidth, (LONG)dstHeight};
  cmd->RSSetViewports(1, &viewport);
  cmd->RSSetScissorRects(1, &scissor);
  cmd->SetGraphicsRootSignature(d12::rootSignature);
  cmd->SetPipelineState(pipeline);
  cmd->SetGraphicsRootConstantBufferView(d12::ROOT_UNIFORMS, slice.gpu);
  const bool same = (sx1 - sx0) == (dx1 - dx0) && (sy1 - sy0) == (dy1 - dy0);
  cmd->SetGraphicsRootDescriptorTable(
      d12::ROOT_TEXTURES, d12::GpuDescriptor(d12::HEAP_SRV, back->srv));
  cmd->SetGraphicsRootDescriptorTable(
      d12::ROOT_SAMPLERS,
      d12::GpuDescriptor(d12::HEAP_SAMPLER,
                         same ? d12::NearestSampler() : d12::LinearSampler()));
  for (unsigned slot = 1; slot < 3; slot++) {
    cmd->SetGraphicsRootDescriptorTable(d12::ROOT_TEXTURES + slot,
                                        d12::TextureView(slot));
    cmd->SetGraphicsRootDescriptorTable(d12::ROOT_SAMPLERS + slot,
                                        d12::TextureSampler(slot));
  }
  const float unscaled[d12::SCALE_COUNT] = {};
  cmd->SetGraphicsRoot32BitConstants(d12::ROOT_SCALES, d12::SCALE_COUNT,
                                     unscaled, 0);
  cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
  cmd->DrawInstanced(4, 1, 0, 0);
  // the draws after it set their state again
  d12::InvalidateState();
  d12::TargetChanged();
}

// #6241: ReShade's effects' image to and from the back buffer's row order
// (RQD3D12Effects.cpp), as rqTextureFromBackBuffer's copy: a strip of four
// corners with the copy shaders, nearest, every channel
bool d12::CopyTurnedOver(D12Resource &source, D12Resource &target,
                         D3D12_CPU_DESCRIPTOR_HANDLE targetView) {
  // a pipeline state for each format and count of samples the targets have
  static std::map<std::pair<unsigned, unsigned>, ID3D12PipelineState *>
      pipelines;
  const std::pair<unsigned, unsigned> key((unsigned)target.format,
                                          target.samples ? target.samples : 1);
  std::map<std::pair<unsigned, unsigned>, ID3D12PipelineState *>::iterator
      found = pipelines.find(key);
  if (found == pipelines.end())
    found = pipelines
                .insert(std::make_pair(
                    key, d12::UtilityPipeline(vk::copyVertex, vk::copyPixel,
                                              target.format, 0xf, key.second)))
                .first;
  ID3D12PipelineState *pipeline = found->second;
  if (!pipeline || source.srv == ~0u)
    return false;
  // (x0, y0), (x1, y0), (x0, y1), (x1, y1): the target's top row samples the
  // source's bottom one (the vertex shaders flip y, RQDXBC.h)
  struct {
    float position[4][4];
    float uv[4][4];
  } corners;
  for (int i = 0; i < 4; i++) {
    const float x = (i & 1) ? 1.0f : 0.0f, y = (i & 2) ? 1.0f : 0.0f;
    corners.position[i][0] = x * 2.0f - 1.0f;
    corners.position[i][1] = -(1.0f - y * 2.0f);
    corners.position[i][2] = 0.0f;
    corners.position[i][3] = 1.0f;
    corners.uv[i][0] = x;
    corners.uv[i][1] = 1.0f - y;
    corners.uv[i][2] = corners.uv[i][3] = 0.0f;
  }
  D12Slice slice = d12::Allocate(
      sizeof(corners), D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT);
  memcpy(slice.mapped, &corners, sizeof(corners));
  d12::Transition(source, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
  d12::Transition(target, D3D12_RESOURCE_STATE_RENDER_TARGET);
  d12::FlushBarriers();
  ID3D12GraphicsCommandList *cmd = d12::Cmd();
  cmd->OMSetRenderTargets(1, &targetView, FALSE, nullptr);
  D3D12_VIEWPORT viewport = {
      0.0f, 0.0f, (float)target.width, (float)target.height, 0.0f, 1.0f};
  D3D12_RECT scissor = {0, 0, (LONG)target.width, (LONG)target.height};
  cmd->RSSetViewports(1, &viewport);
  cmd->RSSetScissorRects(1, &scissor);
  cmd->SetGraphicsRootSignature(d12::rootSignature);
  cmd->SetPipelineState(pipeline);
  cmd->SetGraphicsRootConstantBufferView(d12::ROOT_UNIFORMS, slice.gpu);
  cmd->SetGraphicsRootDescriptorTable(
      d12::ROOT_TEXTURES, d12::GpuDescriptor(d12::HEAP_SRV, source.srv));
  cmd->SetGraphicsRootDescriptorTable(
      d12::ROOT_SAMPLERS,
      d12::GpuDescriptor(d12::HEAP_SAMPLER, d12::NearestSampler()));
  for (unsigned slot = 1; slot < 3; slot++) {
    cmd->SetGraphicsRootDescriptorTable(d12::ROOT_TEXTURES + slot,
                                        d12::TextureView(slot));
    cmd->SetGraphicsRootDescriptorTable(d12::ROOT_SAMPLERS + slot,
                                        d12::TextureSampler(slot));
  }
  const float unscaled[d12::SCALE_COUNT] = {};
  cmd->SetGraphicsRoot32BitConstants(d12::ROOT_SCALES, d12::SCALE_COUNT,
                                     unscaled, 0);
  cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
  cmd->DrawInstanced(4, 1, 0, 0);
  // the draws after it set their state again
  d12::InvalidateState();
  d12::TargetChanged();
  return true;
}

void RQ_Command_rqTargetViewport(char *&qData) {
  int x = RQ_PopFromQueue<int>(qData);
  int y = RQ_PopFromQueue<int>(qData);
  unsigned int width = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int height = RQ_PopFromQueue<unsigned int>(qData);
  ScaleRect(d12::currentTarget, x, y, width, height);
  d12::SetViewport(x, y, width, height);
}

void RQ_Command_rqTargetScissor(char *&qData) {
  int x = RQ_PopFromQueue<int>(qData);
  int y = RQ_PopFromQueue<int>(qData);
  unsigned int width = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int height = RQ_PopFromQueue<unsigned int>(qData);
  // RQES2Texture.cpp's: an empty rectangle turns the scissor test off; y counts
  // from the top, GL's from the bottom
  if (x + y + width + height == 0)
    d12::SetScissor(false, 0, 0, 0, 0);
  else {
    int targetHeight = d12::currentTarget ? (int)d12::currentTarget->GetHeight()
                                          : (int)OS_ScreenGetHeight();
    y = targetHeight - (int)(y + height);
    ScaleRect(d12::currentTarget, x, y, width, height);
    d12::SetScissor(true, x, y, width, height);
  }
}

// glClear's: inside the scissor when it's on, depth only while it's written
// (glDepthMask), stencil while its write mask has bits. The rectangle is GL's
// (from the bottom), which is the resource's own rows here (RQD3D12.h)
void RQ_Command_rqTargetClear(char *&qData) {
  unsigned int flags = RQ_PopFromQueue<unsigned int>(qData);
  const RQVector *clearColor = RQ_GetFromQueue<RQVector>(qData);
  float clearDepth = RQ_PopFromQueue<float>(qData);
  int stencil = RQ_PopFromQueue<int>(qData);
  D12Resource *color = d12::TargetColor(d12::currentTarget);
  D12Resource *depth = d12::TargetDepth(d12::currentTarget);
  if (!color->resource)
    return;
  D3D12_CLEAR_FLAGS depthFlags = (D3D12_CLEAR_FLAGS)0;
  if (depth && (flags & CC_Depth) && d12::DepthWriteEnabled())
    depthFlags |= D3D12_CLEAR_FLAG_DEPTH;
  if (depth && (flags & CC_Stencil) && d12::StencilWriteMask())
    depthFlags |= D3D12_CLEAR_FLAG_STENCIL;
  if (!(flags & CC_Color) && !depthFlags)
    return;
  unsigned width, height;
  d12::TargetSize(d12::currentTarget, width, height);
  D3D12_RECT rect = {0, 0, (LONG)width, (LONG)height};
  int sx, sy, sw, sh;
  if (d12::ClearRect(sx, sy, sw, sh)) {
    rect.left = RQMax(sx, 0);
    rect.top = RQMax(sy, 0);
    rect.right = RQMin(sx + sw, (int)width);
    rect.bottom = RQMin(sy + sh, (int)height);
    if (rect.right <= rect.left || rect.bottom <= rect.top)
      return;
  }
  d12::BindTarget();
#if defined(GTASA_PORT_RESHADE)
  // #6241: the add-ons' clear_render_target_view and clear_depth_stencil_view
  if (d12::reshadeActive) {
    if (flags & CC_Color)
      PortReShadeD3D12ClearColour(
          d12::Cmd(), d12::CpuDescriptor(d12::HEAP_RTV, color->rtv).ptr,
          clearColor->arr);
    if (depthFlags) {
      const uint8_t stencilValue = (uint8_t)stencil;
      PortReShadeD3D12ClearDepth(
          d12::Cmd(), d12::CpuDescriptor(d12::HEAP_DSV, depth->dsv).ptr,
          (depthFlags & D3D12_CLEAR_FLAG_DEPTH) ? &clearDepth : nullptr,
          (depthFlags & D3D12_CLEAR_FLAG_STENCIL) ? &stencilValue : nullptr);
    }
  }
#endif
  if (flags & CC_Color)
    d12::Cmd()->ClearRenderTargetView(
        d12::CpuDescriptor(d12::HEAP_RTV, color->rtv), clearColor->arr, 1,
        &rect);
  if (depthFlags)
    d12::Cmd()->ClearDepthStencilView(
        d12::CpuDescriptor(d12::HEAP_DSV, depth->dsv), depthFlags, clearDepth,
        (UINT8)stencil, 1, &rect);
}
