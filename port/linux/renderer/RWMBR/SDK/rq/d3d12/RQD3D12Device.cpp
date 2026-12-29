// PC: the Direct3D 12 backend's device (#6019), after rq/vulkan/RQVKDevice.cpp:
// d3d12.dll and dxgi.dll loaded at run time, the device on DXGI's first
// adapter (the one NVIDIA's profile and Windows' graphics settings put first:
// gta_sa.exe's GPU) or $GTASA_PORT_D3D12_ADAPTER's, its queue and fence, the
// frames (two in flight, each with its command allocators, a fence value and a
// ring of upload memory for its data), the descriptor heaps, the swap chain
// (flip model on the game's window, with tearing where DXGI allows it), the
// back buffer (the game's video mode, as rwmbr_gl.cpp's framebuffer), and the
// swap. Also the render queue's device commands (rqInit, rqSwapBuffers,
// rqReadPixels ...), as rq/es2/RQES2Misc.cpp's.
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include "../../../../../../../src/Game/Core/Screenshot.h" // F12's screenshots (#5829): the writer
#include "../../../../../platform/platform.h"
#include "../../../../../platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../../../../OSWrapper/OS_BASE/OS/OSSystem.h"
#include "../../../../glue/renderer_glue.h"
#include "../vulkan/RQVKGLSL.h"
#include "RQD3D12.h"

unsigned d12FrameSerial = 1;

// defined in rq/RenderQueue.cpp
unsigned long long RQ_Nanoseconds();

namespace d12 {

ID3D12Device *device;
ID3D12CommandQueue *queue;
IDXGIFactory2 *factory;
DXGI_ADAPTER_DESC1 adapterDesc;
char adapterName[128];
D3D_FEATURE_LEVEL featureLevel;
bool uma, cacheCoherentUma;
D12RenderTarget *currentTarget;
PFN_D3D12_SERIALIZE_ROOT_SIGNATURE serializeRootSignature;
Stats stats;
bool statsEnabled;

namespace {

const unsigned FRAMES = 2;
const UINT64 CHUNK_SIZE = 8 << 20;
// the swap chain's buffers: one on screen, one queued, one drawn
const UINT SWAP_BUFFERS = 3;

// an 8 MiB buffer of the upload heap, mapped for its life
struct Chunk {
  ID3D12Resource *buffer;
  void *mapped;
  D3D12_GPU_VIRTUAL_ADDRESS gpu;
};

struct Frame {
  ID3D12CommandAllocator *allocator;
  UINT64 fenceValue; // signalled when the frame's commands have run
  std::vector<Chunk> chunks;
  size_t chunk;
  UINT64 used;
  std::vector<DeferredBase *> deletes;
};

// d3d12.dll's and dxgi.dll's entries, looked up at the start
PFN_D3D12_CREATE_DEVICE createDevice;
PFN_D3D12_GET_DEBUG_INTERFACE getDebugInterface;
typedef HRESULT(WINAPI *CreateFactory2)(UINT, REFIID, void **);
CreateFactory2 createFactory2;

ID3D12Fence *fence;
HANDLE fenceEvent;
UINT64 fenceNext = 1; // the next value the queue signals
Frame frames[FRAMES];
unsigned frameIndex;
ID3D12GraphicsCommandList *list;
bool recording;
std::vector<D3D12_RESOURCE_BARRIER> pendingBarriers;
bool trace;
bool opening; // Open runs: a failure is the start's (Fail)
char openFailure[512];

// the descriptor heaps (HeapKind's): a heap, its descriptors' size, its free
// slots, and the slots freed by a frame, given back when it's done
struct Heap {
  ID3D12DescriptorHeap *heap;
  UINT increment;
  unsigned capacity;
  unsigned next; // the first slot never used
  std::vector<unsigned> free;
};
Heap heaps[HEAP_COUNT];

IDXGISwapChain3 *swapChain;
HANDLE latencyWaitable;
bool tearing; // DXGI_FEATURE_PRESENT_ALLOW_TEARING
UINT swapWidth, swapHeight;
bool swapStale;
ID3D12Resource *swapBuffers[SWAP_BUFFERS];

D12Resource backColor, backDepth;
// PC's Antialiasing: the multisampled back buffer the draws go to, and whether
// it's been drawn to since its last resolve into backColor (MakeBackBuffer)
D12Resource backMultisampled;
bool backUnresolved;
int frameNumber;

// the swap's pass (rq/vulkan's): the back buffer drawn to the window's buffer,
// the right way up, scaled with its aspect kept, through PC's gamma ramp
// (rwmbr_os.cpp's table); its pipeline state (NULL: the table hasn't its
// shaders, and the back buffer is copied instead), the buffers' views, the
// ramp's texture and the samplers
ID3D12PipelineState *presentPipeline;
bool presentTried;
// the port's FXAA (docs/linux-port.md#antialiasing): its pass, made the first
// time it's on
ID3D12PipelineState *presentFxaaPipeline;
bool presentFxaaTried;
// Smooth Gradients (#5614, ../../../../glue/smooth_glsl.h): the swap's pass
// with the ramp read at 16 bits and the dither (without and with FXAA, made
// when first wanted) and its table. The 16-bit targets are #6019's later step:
// for now the dither alone, as rq/vulkan's on a device without them
ID3D12PipelineState *presentSmoothPipelines[2];
bool presentSmoothTried[2];
D12Resource smoothImage;
unsigned smoothSeen = ~0u;
unsigned swapViews[SWAP_BUFFERS] = {~0u, ~0u, ~0u};
D12Resource gammaImage;
unsigned gammaSeen = ~0u;
unsigned nearestSampler = ~0u, linearSampler = ~0u;

// what's said of a failed call while Open runs (#4745): the backend doesn't
// start, and the game says why; once it runs, the game can't go on without it
bool Fail(const char *format, ...) {
  va_list args;
  va_start(args, format);
  vsnprintf(openFailure, sizeof(openFailure), format, args);
  va_end(args);
  PortLogError("renderer: Direct3D 12: %s\n", openFailure);
  if (opening)
    PortRendererFailed("Direct3D 12: %s", openFailure);
  return false;
}

bool Check(HRESULT result, const char *what) {
  if (SUCCEEDED(result))
    return true;
  if (!opening) {
    PortLogError("renderer: Direct3D 12: %s failed: %s\n", what,
                 ResultText(result));
    // a lost device (a driver reset, a removed GPU) can't be drawn on again
    if (result == DXGI_ERROR_DEVICE_REMOVED ||
        result == DXGI_ERROR_DEVICE_RESET)
      PortLogError("renderer: Direct3D 12: the device was removed: %s\n",
                   ResultText(device->GetDeviceRemovedReason()));
    return false;
  }
  return Fail("%s failed: %s", what, ResultText(result));
}

void WaitFor(UINT64 value) {
  if (fence->GetCompletedValue() >= value)
    return;
  PortWaitNote("a frame's commands on the GPU (ID3D12Fence)");
  fence->SetEventOnCompletion(value, fenceEvent);
  WaitForSingleObject(fenceEvent, INFINITE);
  PortWaitNote(nullptr);
}

void RunDeletes(Frame &frame) {
  for (size_t i = 0; i < frame.deletes.size(); i++) {
    frame.deletes[i]->Run();
    delete frame.deletes[i];
  }
  frame.deletes.clear();
}

void BeginFrame() {
  Frame &frame = frames[frameIndex];
  WaitFor(frame.fenceValue);
  RunDeletes(frame);
  frame.chunk = 0;
  frame.used = 0;
  Check(frame.allocator->Reset(), "ID3D12CommandAllocator::Reset");
  Check(list->Reset(frame.allocator, nullptr),
        "ID3D12GraphicsCommandList::Reset");
  ID3D12DescriptorHeap *shaderHeaps[2] = {heaps[HEAP_SRV].heap,
                                          heaps[HEAP_SAMPLER].heap};
  list->SetDescriptorHeaps(2, shaderHeaps);
  recording = true;
  InvalidateState();
  TargetChanged();
}

// the frame's commands closed and run; the frame's fence value signalled after
// them
void Submit() {
  Frame &frame = frames[frameIndex];
  FlushBarriers();
  Check(list->Close(), "ID3D12GraphicsCommandList::Close");
  ID3D12CommandList *lists[1] = {list};
  queue->ExecuteCommandLists(1, lists);
  frame.fenceValue = fenceNext++;
  Check(queue->Signal(fence, frame.fenceValue), "ID3D12CommandQueue::Signal");
  recording = false;
}

bool MakeHeap(HeapKind kind, unsigned capacity) {
  static const D3D12_DESCRIPTOR_HEAP_TYPE types[HEAP_COUNT] = {
      D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
      D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, D3D12_DESCRIPTOR_HEAP_TYPE_RTV,
      D3D12_DESCRIPTOR_HEAP_TYPE_DSV};
  D3D12_DESCRIPTOR_HEAP_DESC desc = {};
  desc.Type = types[kind];
  desc.NumDescriptors = capacity;
  desc.Flags = kind == HEAP_SRV || kind == HEAP_SAMPLER
                   ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE
                   : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
  Heap &heap = heaps[kind];
  if (!Check(device->CreateDescriptorHeap(&desc, __uuidof(ID3D12DescriptorHeap),
                                          (void **)&heap.heap),
             "CreateDescriptorHeap"))
    return false;
  heap.increment = device->GetDescriptorHandleIncrementSize(types[kind]);
  heap.capacity = capacity;
  heap.next = 0;
  return true;
}

// the sample counts the back buffer's colour and depth can both have (a bit a
// count: 1, 2, 4, 8), for the menu's Antialiasing (PortRendererSetSampleCounts)
unsigned sampleCounts = 1;

void FindSampleCounts() {
  sampleCounts = 1;
  for (UINT count = 2; count <= 8; count *= 2) {
    bool both = true;
    static const DXGI_FORMAT formats[2] = {DXGI_FORMAT_R8G8B8A8_UNORM,
                                           DXGI_FORMAT_D24_UNORM_S8_UINT};
    for (int i = 0; i < 2; i++) {
      D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS levels = {};
      levels.Format = formats[i];
      levels.SampleCount = count;
      both = both &&
             SUCCEEDED(device->CheckFeatureSupport(
                 D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS, &levels,
                 sizeof(levels))) &&
             levels.NumQualityLevels > 0;
    }
    if (both)
      sampleCounts |= count;
  }
  PortRendererSetSampleCounts(sampleCounts);
}

// the count of samples the back buffer takes: PC's Antialiasing's, or the
// largest the device has below it
unsigned WantedSamples() {
  unsigned samples = PortRendererSamples();
  while (samples > 1 && !(sampleCounts & samples))
    samples >>= 1;
  return samples ? samples : 1;
}

// a render target's colour or depth of that size and count of samples, with
// its views, cleared
bool MakeColour(D12Resource &image, unsigned width, unsigned height,
                unsigned samples, bool view) {
  D3D12_CLEAR_VALUE clear = {};
  clear.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  clear.Color[3] = 1.0f;
  if (!CreateTexture(image, width, height, 1, DXGI_FORMAT_R8G8B8A8_UNORM,
                     D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, samples, &clear))
    return false;
  image.rtv = AllocateDescriptor(HEAP_RTV);
  device->CreateRenderTargetView(image.resource, nullptr,
                                 CpuDescriptor(HEAP_RTV, image.rtv));
  if (view) {
    image.srv = AllocateDescriptor(HEAP_SRV);
    device->CreateShaderResourceView(image.resource, nullptr,
                                     CpuDescriptor(HEAP_SRV, image.srv));
  }
  static const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
  Cmd()->ClearRenderTargetView(CpuDescriptor(HEAP_RTV, image.rtv), black, 0,
                               nullptr);
  return true;
}

// the back buffer's resources at the game's video mode and PC's Antialiasing,
// cleared to black: with more than one sample the draws go to backMultisampled
// (and a multisampled depth), and backColor is its resolve, made when
// something reads it (ResolveBack: the swap, the camera's copies, a read of
// its pixels), as D3D9's StretchRect resolves a multisampled surface
void MakeBackBuffer() {
  unsigned width = OS_ScreenGetWidth(), height = OS_ScreenGetHeight();
  if (width == 0 || height == 0) {
    width = 640;
    height = 480;
  }
  const unsigned samples = WantedSamples();
  if (backColor.resource && backColor.width == width &&
      backColor.height == height && backDepth.samples == samples)
    return;
  DestroyResource(backColor);
  DestroyResource(backMultisampled);
  DestroyResource(backDepth);
  backUnresolved = false;
  if (!MakeColour(backColor, width, height, 1, true))
    return;
  if (samples > 1 &&
      !MakeColour(backMultisampled, width, height, samples, false))
    return;
  D3D12_CLEAR_VALUE depthClear = {};
  depthClear.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
  depthClear.DepthStencil.Depth = 1.0f;
  if (!CreateTexture(backDepth, width, height, 1, DXGI_FORMAT_D24_UNORM_S8_UINT,
                     D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL |
                         D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE,
                     samples, &depthClear))
    return;
  backDepth.dsv = AllocateDescriptor(HEAP_DSV);
  device->CreateDepthStencilView(backDepth.resource, nullptr,
                                 CpuDescriptor(HEAP_DSV, backDepth.dsv));
  Cmd()->ClearDepthStencilView(
      CpuDescriptor(HEAP_DSV, backDepth.dsv),
      D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);
  if (samples > 1)
    PortLogInfo("renderer: Direct3D 12: the back buffer has %u samples\n",
                samples);
  TargetChanged();
}

void ReleaseSwapBuffers() {
  for (UINT i = 0; i < SWAP_BUFFERS; i++)
    if (swapBuffers[i]) {
      swapBuffers[i]->Release();
      swapBuffers[i] = nullptr;
    }
}

// the swap chain on the game's window at its drawable size, made or resized
// with nothing of it on the GPU
bool MakeSwapChain() {
  int width, height;
  PortWindowGetDrawableSize(&width, &height);
  if (width <= 0 || height <= 0)
    return true; // a minimised window: made at the first present it has a size
  UINT flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT |
               (tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);
  if (swapChain) {
    ReleaseSwapBuffers();
    if (!Check(swapChain->ResizeBuffers(SWAP_BUFFERS, width, height,
                                        DXGI_FORMAT_R8G8B8A8_UNORM, flags),
               "IDXGISwapChain::ResizeBuffers"))
      return false;
  } else {
    HWND window = (HWND)PortWindowNativeHandle();
    if (!window)
      return Fail("the game's window has no handle");
    DXGI_SWAP_CHAIN_DESC1 desc = {};
    desc.Width = width;
    desc.Height = height;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = SWAP_BUFFERS;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    desc.Flags = flags;
    IDXGISwapChain1 *made = nullptr;
    if (!Check(factory->CreateSwapChainForHwnd(queue, window, &desc, nullptr,
                                               nullptr, &made),
               "IDXGIFactory2::CreateSwapChainForHwnd"))
      return false;
    HRESULT result =
        made->QueryInterface(__uuidof(IDXGISwapChain3), (void **)&swapChain);
    made->Release();
    if (!Check(result, "IDXGISwapChain3"))
      return false;
    // the window layer's full screen is its own (window_win32.cpp's
    // CoverMonitor, as Vulkan's): no DXGI full-screen state, no Alt+Enter
    factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER |
                                               DXGI_MWA_NO_WINDOW_CHANGES);
    // a frame queued at most: Frame Pacing's wait (#5588) is this object's
    swapChain->SetMaximumFrameLatency(1);
    latencyWaitable = swapChain->GetFrameLatencyWaitableObject();
  }
  for (UINT i = 0; i < SWAP_BUFFERS; i++) {
    if (!Check(swapChain->GetBuffer(i, __uuidof(ID3D12Resource),
                                    (void **)&swapBuffers[i]),
               "IDXGISwapChain::GetBuffer"))
      return false;
    if (swapViews[i] == ~0u)
      swapViews[i] = AllocateDescriptor(HEAP_RTV);
    device->CreateRenderTargetView(swapBuffers[i], nullptr,
                                   CpuDescriptor(HEAP_RTV, swapViews[i]));
  }
  swapWidth = width;
  swapHeight = height;
  swapStale = false;
  return true;
}

// the swap's pass's pipeline state, made the first time; none when the shader
// table lacks its shaders (the back buffer is copied then)
void MakePresentPipeline() {
  presentTried = true;
  presentPipeline = UtilityPipeline(vk::presentVertex, vk::presentPixel,
                                    DXGI_FORMAT_R8G8B8A8_UNORM, 0xf);
  if (!presentPipeline)
    PortLogWarn("renderer: Direct3D 12: no shaders for the swap's pass: the "
                "back buffer is copied to the window as it is\n");
}

// Smooth Gradients' 16-bit ramp (PortRendererGetGammaRamp16's 256x2 RGBA8)
// into its texture when it has changed, made the first time
void UpdateSmoothTable() {
  if (!smoothImage.resource) {
    if (!CreateTexture(smoothImage, 256, 2, 1, DXGI_FORMAT_R8G8B8A8_UNORM,
                       D3D12_RESOURCE_FLAG_NONE))
      return;
    smoothImage.srv = AllocateDescriptor(HEAP_SRV);
    device->CreateShaderResourceView(smoothImage.resource, nullptr,
                                     CpuDescriptor(HEAP_SRV, smoothImage.srv));
  }
  unsigned char texels[256 * 2 * 4];
  unsigned version = PortRendererGetGammaRamp16(texels);
  if (version == smoothSeen)
    return;
  smoothSeen = version;
  D12Slice slice =
      Allocate(sizeof(texels), D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
  memcpy(slice.mapped, texels, sizeof(texels));
  D3D12_TEXTURE_COPY_LOCATION dst = {}, src = {};
  dst.pResource = smoothImage.resource;
  dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  src.pResource = slice.buffer;
  src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
  src.PlacedFootprint.Offset = slice.offset;
  src.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  src.PlacedFootprint.Footprint.Width = 256;
  src.PlacedFootprint.Footprint.Height = 2;
  src.PlacedFootprint.Footprint.Depth = 1;
  src.PlacedFootprint.Footprint.RowPitch = 256 * 4;
  Transition(smoothImage, D3D12_RESOURCE_STATE_COPY_DEST);
  FlushBarriers();
  Cmd()->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
}

// the swap's pass for the settings now: Smooth Gradients' and FXAA's where
// they're on and can be made; smooth says whether it reads the 16-bit table
ID3D12PipelineState *PresentPipeline(bool &fxaa, bool &smooth) {
  fxaa = false;
  smooth = false;
  if (PortRendererSmoothGradients()) {
    const int f = PortRendererFxaa() ? 1 : 0;
    if (!presentSmoothTried[f]) {
      presentSmoothTried[f] = true;
      presentSmoothPipelines[f] = UtilityPipeline(
          vk::presentVertex,
          f ? vk::presentSmoothFxaaPixel : vk::presentSmoothPixel,
          DXGI_FORMAT_R8G8B8A8_UNORM, 0xf);
      if (!presentSmoothPipelines[f])
        PortLogWarn("renderer: Direct3D 12: the smooth gradients pass can't "
                    "be made: the 8-bit pass\n");
    }
    if (presentSmoothPipelines[f]) {
      fxaa = f != 0;
      smooth = true;
      return presentSmoothPipelines[f];
    }
  }
  if (PortRendererFxaa()) {
    if (!presentFxaaTried) {
      presentFxaaTried = true;
      presentFxaaPipeline =
          UtilityPipeline(vk::presentVertex, vk::presentFxaaPixel,
                          DXGI_FORMAT_R8G8B8A8_UNORM, 0xf);
      if (!presentFxaaPipeline)
        PortLogWarn("renderer: Direct3D 12: the FXAA pass can't be made: no "
                    "FXAA\n");
    }
    if (presentFxaaPipeline) {
      fxaa = true;
      return presentFxaaPipeline;
    }
  }
  return presentPipeline;
}

unsigned MakeSampler(D3D12_FILTER filter) {
  D3D12_SAMPLER_DESC desc = {};
  desc.Filter = filter;
  desc.AddressU = desc.AddressV = desc.AddressW =
      D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
  desc.MaxLOD = 0.0f;
  unsigned slot = AllocateDescriptor(HEAP_SAMPLER);
  device->CreateSampler(&desc, CpuDescriptor(HEAP_SAMPLER, slot));
  return slot;
}

// the gamma ramp's table into its texture when it has changed (the identity's
// when it's the identity), as rq/vulkan's UpdateGammaTable
void UpdateGammaTable() {
  if (!gammaImage.resource) {
    if (!CreateTexture(gammaImage, 256, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM,
                       D3D12_RESOURCE_FLAG_NONE))
      return;
    gammaImage.srv = AllocateDescriptor(HEAP_SRV);
    device->CreateShaderResourceView(gammaImage.resource, nullptr,
                                     CpuDescriptor(HEAP_SRV, gammaImage.srv));
  }
  unsigned char table[256 * 3];
  bool identity;
  unsigned version = PortRendererGetGammaRamp(table, &identity);
  if (version == gammaSeen)
    return;
  gammaSeen = version;
  D12Slice slice = Allocate(256 * 4, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
  unsigned char *texels = (unsigned char *)slice.mapped;
  for (int i = 0; i < 256; i++) {
    for (int c = 0; c < 3; c++)
      texels[i * 4 + c] = identity ? (unsigned char)i : table[i * 3 + c];
    texels[i * 4 + 3] = 255;
  }
  D3D12_TEXTURE_COPY_LOCATION dst = {}, src = {};
  dst.pResource = gammaImage.resource;
  dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  src.pResource = slice.buffer;
  src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
  src.PlacedFootprint.Offset = slice.offset;
  src.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  src.PlacedFootprint.Footprint.Width = 256;
  src.PlacedFootprint.Footprint.Height = 1;
  src.PlacedFootprint.Footprint.Depth = 1;
  src.PlacedFootprint.Footprint.RowPitch = 256 * 4;
  Transition(gammaImage, D3D12_RESOURCE_STATE_COPY_DEST);
  FlushBarriers();
  Cmd()->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
}

// the swap's pass into a target of that size (the window's buffer, or F12's
// image), its view rtv (rq/vulkan's Present's)
void DrawPresentPass(D12Resource &target, D3D12_CPU_DESCRIPTOR_HANDLE rtv,
                     UINT swapWidth, UINT swapHeight) {
  UpdateGammaTable();
  Transition(backColor, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
  Transition(gammaImage, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
  Transition(target, D3D12_RESOURCE_STATE_RENDER_TARGET);
  FlushBarriers();
  static const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
  list->ClearRenderTargetView(rtv, black, 0, nullptr);
  list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
  // the largest rectangle of the back buffer's aspect, centred
  // (rwmbr_gl.cpp's)
  int width = swapWidth, height = swapHeight;
  if ((long long)swapWidth * backColor.height >
      (long long)swapHeight * backColor.width)
    width = (int)((long long)swapHeight * backColor.width / backColor.height);
  else
    height = (int)((long long)swapWidth * backColor.height / backColor.width);
  D3D12_VIEWPORT viewport = {(float)((swapWidth - width) / 2),
                             (float)((swapHeight - height) / 2),
                             (float)width,
                             (float)height,
                             0.0f,
                             1.0f};
  D3D12_RECT scissor = {0, 0, (LONG)swapWidth, (LONG)swapHeight};
  list->RSSetViewports(1, &viewport);
  list->RSSetScissorRects(1, &scissor);
  list->SetGraphicsRootSignature(rootSignature);
  bool fxaa, smooth;
  list->SetPipelineState(PresentPipeline(fxaa, smooth));
  D12Resource &table = smooth ? smoothImage : gammaImage;
  if (smooth) {
    UpdateSmoothTable();
    Transition(smoothImage, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    FlushBarriers();
  }
  NearestSampler();
  bool same = (unsigned)width == backColor.width &&
              (unsigned)height == backColor.height;
  list->SetGraphicsRootDescriptorTable(ROOT_TEXTURES,
                                       GpuDescriptor(HEAP_SRV, backColor.srv));
  list->SetGraphicsRootDescriptorTable(ROOT_TEXTURES + 1,
                                       GpuDescriptor(HEAP_SRV, table.srv));
  list->SetGraphicsRootDescriptorTable(ROOT_TEXTURES + 2,
                                       GpuDescriptor(HEAP_SRV, table.srv));
  list->SetGraphicsRootDescriptorTable(
      ROOT_SAMPLERS,
      // FXAA's taps are bilinear
      GpuDescriptor(HEAP_SAMPLER,
                    same && !fxaa ? nearestSampler : linearSampler));
  list->SetGraphicsRootDescriptorTable(
      ROOT_SAMPLERS + 1, GpuDescriptor(HEAP_SAMPLER, nearestSampler));
  list->SetGraphicsRootDescriptorTable(
      ROOT_SAMPLERS + 2, GpuDescriptor(HEAP_SAMPLER, nearestSampler));
  const float unscaled[SCALE_COUNT] = {};
  list->SetGraphicsRoot32BitConstants(ROOT_SCALES, SCALE_COUNT, unscaled, 0);
  list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  list->DrawInstanced(3, 1, 0, 0);
  InvalidateState();
  TargetChanged();
}

// the adapter Open takes: $GTASA_PORT_D3D12_ADAPTER's index, else the first
// that isn't Microsoft's software one
IDXGIAdapter1 *FindAdapter() {
  const char *wanted = getenv("GTASA_PORT_D3D12_ADAPTER");
  IDXGIAdapter1 *adapter = nullptr;
  for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND;
       i++) {
    DXGI_ADAPTER_DESC1 desc;
    adapter->GetDesc1(&desc);
    bool take =
        wanted ? (UINT)atoi(wanted) == i
               : !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) &&
                     SUCCEEDED(createDevice(adapter, D3D_FEATURE_LEVEL_11_0,
                                            __uuidof(ID3D12Device), nullptr));
    if (trace)
      PortLogInfo("renderer: Direct3D 12: adapter %u: %ls%s\n", i,
                  desc.Description, take ? " (taken)" : "");
    if (take)
      return adapter;
    adapter->Release();
  }
  return nullptr;
}

bool Open() {
  opening = true;
  openFailure[0] = 0;
  trace = getenv("GTASA_PORT_TRACE") != nullptr;
  statsEnabled = getenv("GTASA_PORT_D3D12_STATS") != nullptr;
  HMODULE d3d12 = LoadLibraryA("d3d12.dll");
  HMODULE dxgi = LoadLibraryA("dxgi.dll");
  if (!d3d12 || !dxgi)
    return Fail("this Windows has no Direct3D 12 (d3d12.dll, dxgi.dll)");
  createDevice = (PFN_D3D12_CREATE_DEVICE)(void *)GetProcAddress(
      d3d12, "D3D12CreateDevice");
  getDebugInterface = (PFN_D3D12_GET_DEBUG_INTERFACE)(void *)GetProcAddress(
      d3d12, "D3D12GetDebugInterface");
  createFactory2 =
      (CreateFactory2)(void *)GetProcAddress(dxgi, "CreateDXGIFactory2");
  serializeRootSignature =
      (PFN_D3D12_SERIALIZE_ROOT_SIGNATURE)(void *)GetProcAddress(
          d3d12, "D3D12SerializeRootSignature");
  if (!createDevice || !createFactory2 || !serializeRootSignature)
    return Fail("d3d12.dll or dxgi.dll lacks D3D12CreateDevice or "
                "CreateDXGIFactory2");
  // $GTASA_PORT_D3D12_DEBUG=1: the debug layer, =2 with the GPU's validation
  const char *debug = getenv("GTASA_PORT_D3D12_DEBUG");
  if (debug && atoi(debug) > 0 && getDebugInterface) {
    ID3D12Debug *layer = nullptr;
    if (SUCCEEDED(getDebugInterface(__uuidof(ID3D12Debug), (void **)&layer))) {
      layer->EnableDebugLayer();
      ID3D12Debug1 *layer1 = nullptr;
      if (atoi(debug) > 1 && SUCCEEDED(layer->QueryInterface(
                                 __uuidof(ID3D12Debug1), (void **)&layer1))) {
        layer1->SetEnableGPUBasedValidation(TRUE);
        layer1->Release();
      }
      layer->Release();
    } else
      PortLogWarn("renderer: Direct3D 12: no debug layer (the Graphics Tools "
                  "aren't installed)\n");
  }
  if (!Check(createFactory2(debug && atoi(debug) > 0 ? DXGI_CREATE_FACTORY_DEBUG
                                                     : 0,
                            __uuidof(IDXGIFactory2), (void **)&factory),
             "CreateDXGIFactory2"))
    return false;
  IDXGIAdapter1 *adapter = FindAdapter();
  if (!adapter)
    return Fail("no GPU has Direct3D 12 at feature level 11_0");
  adapter->GetDesc1(&adapterDesc);
  WideCharToMultiByte(CP_UTF8, 0, adapterDesc.Description, -1, adapterName,
                      sizeof(adapterName), nullptr, nullptr);
  HRESULT made = createDevice(adapter, D3D_FEATURE_LEVEL_11_0,
                              __uuidof(ID3D12Device), (void **)&device);
  adapter->Release();
  if (!Check(made, "D3D12CreateDevice"))
    return false;
  static const D3D_FEATURE_LEVEL levels[] = {
      D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0, D3D_FEATURE_LEVEL_11_1,
      D3D_FEATURE_LEVEL_11_0};
  D3D12_FEATURE_DATA_FEATURE_LEVELS levelData = {};
  levelData.NumFeatureLevels = sizeof(levels) / sizeof(levels[0]);
  levelData.pFeatureLevelsRequested = levels;
  featureLevel = D3D_FEATURE_LEVEL_11_0;
  if (SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_FEATURE_LEVELS,
                                            &levelData, sizeof(levelData))))
    featureLevel = levelData.MaxSupportedFeatureLevel;
  D3D12_FEATURE_DATA_ARCHITECTURE architecture = {};
  if (SUCCEEDED(device->CheckFeatureSupport(
          D3D12_FEATURE_ARCHITECTURE, &architecture, sizeof(architecture)))) {
    uma = architecture.UMA != FALSE;
    cacheCoherentUma = architecture.CacheCoherentUMA != FALSE;
  }
  IDXGIFactory5 *factory5 = nullptr;
  if (SUCCEEDED(factory->QueryInterface(__uuidof(IDXGIFactory5),
                                        (void **)&factory5))) {
    BOOL allow = FALSE;
    tearing = SUCCEEDED(factory5->CheckFeatureSupport(
                  DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allow, sizeof(allow))) &&
              allow;
    factory5->Release();
  }
  PortLogInfo("renderer: Direct3D 12: %s, feature level %x_%x%s%s\n",
              adapterName, (featureLevel >> 12) & 15, (featureLevel >> 8) & 15,
              uma ? ", UMA" : "", tearing ? ", tearing" : "");
  PortRendererSetDescription("Direct3D 12 (%s)", adapterName);

  D3D12_COMMAND_QUEUE_DESC queueDesc = {};
  queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
  if (!Check(device->CreateCommandQueue(
                 &queueDesc, __uuidof(ID3D12CommandQueue), (void **)&queue),
             "CreateCommandQueue") ||
      !Check(device->CreateFence(0, D3D12_FENCE_FLAG_NONE,
                                 __uuidof(ID3D12Fence), (void **)&fence),
             "CreateFence"))
    return false;
  fenceEvent = CreateEventA(nullptr, FALSE, FALSE, nullptr);
  for (unsigned i = 0; i < FRAMES; i++) {
    if (!Check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                              __uuidof(ID3D12CommandAllocator),
                                              (void **)&frames[i].allocator),
               "CreateCommandAllocator"))
      return false;
    frames[i].fenceValue = 0;
  }
  if (!Check(device->CreateCommandList(
                 0, D3D12_COMMAND_LIST_TYPE_DIRECT, frames[0].allocator,
                 nullptr, __uuidof(ID3D12GraphicsCommandList), (void **)&list),
             "CreateCommandList"))
    return false;
  list->Close();
  // a texture's view lives as long as the texture (RQD3D12.h): 64K of them;
  // the samplers are each state's once (a few dozen)
  if (!MakeHeap(HEAP_SRV, 65536) || !MakeHeap(HEAP_SAMPLER, 2048) ||
      !MakeHeap(HEAP_RTV, 1024) || !MakeHeap(HEAP_DSV, 256))
    return false;
  if (!MakeRootSignature())
    return Fail("the root signature can't be made");
  PipelineCacheInit();
  if (!MakeSwapChain())
    return false;
  FindSampleCounts();
  PortRendererSetSmoothGradientsSupport(
      false, "Direct3D 12's 16-bit targets aren't made yet (#6019)");
  MakeBackBuffer();
  TexturesInit();
  SubmitAndWait();
  if (openFailure[0])
    return false;
  opening = false;
  return true;
}

} // namespace

ID3D12PipelineState *UtilityPipeline(const char *vertexSource,
                                     const char *pixelSource,
                                     DXGI_FORMAT format, UINT8 writeMask) {
  const void *vertexCode, *pixelCode;
  size_t vertexSize, pixelSize;
  if (!ShaderBytecode(vk::SPIRVKey(vertexSource, true), vertexCode,
                      vertexSize) ||
      !ShaderBytecode(vk::SPIRVKey(pixelSource, false), pixelCode, pixelSize))
    return nullptr;
  D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};
  desc.pRootSignature = rootSignature;
  desc.VS.pShaderBytecode = vertexCode;
  desc.VS.BytecodeLength = vertexSize;
  desc.PS.pShaderBytecode = pixelCode;
  desc.PS.BytecodeLength = pixelSize;
  D3D12_RENDER_TARGET_BLEND_DESC &blend = desc.BlendState.RenderTarget[0];
  blend.RenderTargetWriteMask = writeMask;
  blend.SrcBlend = blend.SrcBlendAlpha = D3D12_BLEND_ONE;
  blend.DestBlend = blend.DestBlendAlpha = D3D12_BLEND_ZERO;
  blend.BlendOp = blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
  blend.LogicOp = D3D12_LOGIC_OP_NOOP;
  desc.SampleMask = 0xffffffff;
  desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
  desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
  desc.RasterizerState.DepthClipEnable = TRUE;
  desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
  desc.NumRenderTargets = 1;
  desc.RTVFormats[0] = format;
  desc.SampleDesc.Count = 1;
  ID3D12PipelineState *pipeline = nullptr;
  if (!Check(device->CreateGraphicsPipelineState(
                 &desc, __uuidof(ID3D12PipelineState), (void **)&pipeline),
             "CreateGraphicsPipelineState (a utility pass)"))
    return nullptr;
  return pipeline;
}

const char *ResultText(HRESULT result) {
  static char text[32];
  switch ((unsigned)result) {
  case (unsigned)E_OUTOFMEMORY:
    return "E_OUTOFMEMORY";
  case (unsigned)E_INVALIDARG:
    return "E_INVALIDARG";
  case (unsigned)E_NOTIMPL:
    return "E_NOTIMPL";
  case (unsigned)DXGI_ERROR_DEVICE_REMOVED:
    return "DXGI_ERROR_DEVICE_REMOVED";
  case (unsigned)DXGI_ERROR_DEVICE_HUNG:
    return "DXGI_ERROR_DEVICE_HUNG";
  case (unsigned)DXGI_ERROR_DEVICE_RESET:
    return "DXGI_ERROR_DEVICE_RESET";
  case (unsigned)DXGI_ERROR_DRIVER_INTERNAL_ERROR:
    return "DXGI_ERROR_DRIVER_INTERNAL_ERROR";
  case (unsigned)DXGI_ERROR_INVALID_CALL:
    return "DXGI_ERROR_INVALID_CALL";
  case (unsigned)DXGI_ERROR_UNSUPPORTED:
    return "DXGI_ERROR_UNSUPPORTED";
  default:
    snprintf(text, sizeof(text), "0x%08x", (unsigned)result);
    return text;
  }
}

ID3D12GraphicsCommandList *Cmd() {
  if (!recording)
    BeginFrame();
  return list;
}

void Transition(D12Resource &resource, D3D12_RESOURCE_STATES state) {
  if (!resource.resource || resource.state == state)
    return;
  D3D12_RESOURCE_BARRIER barrier = {};
  barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  barrier.Transition.pResource = resource.resource;
  barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
  barrier.Transition.StateBefore = resource.state;
  barrier.Transition.StateAfter = state;
  // a resource queued twice since the last flush: one barrier from its first
  // state to its last
  for (size_t i = 0; i < pendingBarriers.size(); i++)
    if (pendingBarriers[i].Transition.pResource == resource.resource) {
      pendingBarriers[i].Transition.StateAfter = state;
      if (pendingBarriers[i].Transition.StateBefore == state)
        pendingBarriers.erase(pendingBarriers.begin() + i);
      resource.state = state;
      return;
    }
  pendingBarriers.push_back(barrier);
  resource.state = state;
}

void FlushBarriers() {
  if (pendingBarriers.empty())
    return;
  if (!recording)
    BeginFrame();
  list->ResourceBarrier((UINT)pendingBarriers.size(), &pendingBarriers[0]);
  stats.barriers += (unsigned)pendingBarriers.size();
  pendingBarriers.clear();
}

D12Slice Allocate(UINT64 size, UINT64 alignment) {
  Cmd();
  Frame &frame = frames[frameIndex];
  stats.ringBytes += size;
  while (true) {
    if (frame.chunk < frame.chunks.size()) {
      Chunk &chunk = frame.chunks[frame.chunk];
      UINT64 capacity = chunk.buffer->GetDesc().Width;
      UINT64 offset = (frame.used + alignment - 1) & ~(alignment - 1);
      if (offset + size <= capacity) {
        frame.used = offset + size;
        D12Slice slice = {chunk.buffer, offset, chunk.gpu + offset,
                          (char *)chunk.mapped + offset};
        return slice;
      }
      frame.chunk++;
      frame.used = 0;
      continue;
    }
    D3D12_HEAP_PROPERTIES heap = {};
    heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC desc = {};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = size > CHUNK_SIZE ? size : CHUNK_SIZE;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    Chunk chunk = {};
    if (!Check(device->CreateCommittedResource(
                   &heap, D3D12_HEAP_FLAG_NONE, &desc,
                   D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                   __uuidof(ID3D12Resource), (void **)&chunk.buffer),
               "CreateCommittedResource (the frame's ring)"))
      abort();
    D3D12_RANGE none = {0, 0};
    chunk.buffer->Map(0, &none, &chunk.mapped);
    chunk.gpu = chunk.buffer->GetGPUVirtualAddress();
    frame.chunks.push_back(chunk);
    frame.chunk = frame.chunks.size() - 1;
    frame.used = 0;
  }
}

// Between a frame's submission and the next frame's first command, what's
// destroyed may be in the frame just submitted: it waits for that frame's
// fence, as rq/vulkan's DeferRun (#4719)
void DeferRun(DeferredBase *deferred) {
  frames[recording ? frameIndex : (frameIndex + FRAMES - 1) % FRAMES]
      .deletes.push_back(deferred);
}

void Release(ID3D12Resource *resource) {
  if (resource)
    Defer([resource]() { resource->Release(); });
}

void SubmitAndWait() {
  if (!recording)
    return;
  Submit();
  WaitFor(frames[frameIndex].fenceValue);
  // the same frame records on: its ring's data so far is done with, and its
  // deletes can run
  RunDeletes(frames[frameIndex]);
  BeginFrame();
}

unsigned AllocateDescriptor(HeapKind kind) {
  Heap &heap = heaps[kind];
  if (!heap.free.empty()) {
    unsigned slot = heap.free.back();
    heap.free.pop_back();
    return slot;
  }
  if (heap.next >= heap.capacity) {
    PortLogError("renderer: Direct3D 12: descriptor heap %d is full (%u)\n",
                 (int)kind, heap.capacity);
    abort();
  }
  return heap.next++;
}

void FreeDescriptor(HeapKind kind, unsigned slot) {
  if (slot == ~0u)
    return;
  Defer([kind, slot]() { heaps[kind].free.push_back(slot); });
}

D3D12_CPU_DESCRIPTOR_HANDLE CpuDescriptor(HeapKind kind, unsigned slot) {
  D3D12_CPU_DESCRIPTOR_HANDLE handle =
      heaps[kind].heap->GetCPUDescriptorHandleForHeapStart();
  handle.ptr += (SIZE_T)slot * heaps[kind].increment;
  return handle;
}

D3D12_GPU_DESCRIPTOR_HANDLE GpuDescriptor(HeapKind kind, unsigned slot) {
  D3D12_GPU_DESCRIPTOR_HANDLE handle =
      heaps[kind].heap->GetGPUDescriptorHandleForHeapStart();
  handle.ptr += (UINT64)slot * heaps[kind].increment;
  return handle;
}

ID3D12DescriptorHeap *ShaderHeap(HeapKind kind) { return heaps[kind].heap; }

bool CreateTexture(D12Resource &resource, unsigned width, unsigned height,
                   unsigned mips, DXGI_FORMAT format,
                   D3D12_RESOURCE_FLAGS flags, unsigned samples,
                   const D3D12_CLEAR_VALUE *clear) {
  D3D12_HEAP_PROPERTIES heap = {};
  heap.Type = D3D12_HEAP_TYPE_DEFAULT;
  D3D12_RESOURCE_DESC desc = {};
  desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
  desc.Width = width;
  desc.Height = height;
  desc.DepthOrArraySize = 1;
  desc.MipLevels = (UINT16)mips;
  desc.Format = format;
  desc.SampleDesc.Count = samples;
  desc.Flags = flags;
  D3D12_RESOURCE_STATES state =
      flags & D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL
          ? D3D12_RESOURCE_STATE_DEPTH_WRITE
      : flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET
          ? D3D12_RESOURCE_STATE_RENDER_TARGET
          : D3D12_RESOURCE_STATE_COPY_DEST;
  if (!Check(device->CreateCommittedResource(
                 &heap, D3D12_HEAP_FLAG_NONE, &desc, state, clear,
                 __uuidof(ID3D12Resource), (void **)&resource.resource),
             "CreateCommittedResource (a texture)")) {
    resource.resource = nullptr;
    return false;
  }
  resource.state = state;
  resource.format = format;
  resource.width = width;
  resource.height = height;
  resource.mips = mips;
  resource.samples = samples;
  resource.srv = resource.rtv = resource.dsv = ~0u;
  return true;
}

void DestroyResource(D12Resource &resource) {
  if (!resource.resource)
    return;
  // a barrier still queued for it goes with it
  for (size_t i = 0; i < pendingBarriers.size(); i++)
    if (pendingBarriers[i].Transition.pResource == resource.resource) {
      pendingBarriers.erase(pendingBarriers.begin() + i);
      break;
    }
  Release(resource.resource);
  FreeDescriptor(HEAP_SRV, resource.srv);
  FreeDescriptor(HEAP_RTV, resource.rtv);
  FreeDescriptor(HEAP_DSV, resource.dsv);
  resource = D12Resource();
}

D12Resource *BackColor() { return &backColor; }

D12Resource *BackDraw() {
  return backMultisampled.resource ? &backMultisampled : &backColor;
}

void BackDrawn() {
  if (backMultisampled.resource)
    backUnresolved = true;
}

void ResolveBack() {
  if (!backMultisampled.resource || !backUnresolved)
    return;
  Transition(backMultisampled, D3D12_RESOURCE_STATE_RESOLVE_SOURCE);
  Transition(backColor, D3D12_RESOURCE_STATE_RESOLVE_DEST);
  FlushBarriers();
  list->ResolveSubresource(backColor.resource, 0, backMultisampled.resource, 0,
                           DXGI_FORMAT_R8G8B8A8_UNORM);
  backUnresolved = false;
  // drawn to again after this: the target bound again
  TargetChanged();
}

void Screenshot() {
  Cmd();
  if (!presentTried)
    MakePresentPipeline();
  if (!presentPipeline || !backColor.resource)
    return;
  ResolveBack();
  const unsigned width = backColor.width, height = backColor.height;
  D12Resource shot;
  D3D12_CLEAR_VALUE clear = {};
  clear.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  if (!CreateTexture(shot, width, height, 1, DXGI_FORMAT_R8G8B8A8_UNORM,
                     D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, 1, &clear))
    return;
  shot.rtv = AllocateDescriptor(HEAP_RTV);
  device->CreateRenderTargetView(shot.resource, nullptr,
                                 CpuDescriptor(HEAP_RTV, shot.rtv));
  DrawPresentPass(shot, CpuDescriptor(HEAP_RTV, shot.rtv), width, height);
  std::vector<unsigned char> pixels((size_t)width * height * 4);
  ReadBack(shot, 0, 0, width, height, &pixels[0]);
  DestroyResource(shot);
  PortScreenshotSave(&pixels[0], width, height, 0, nullptr);
}

unsigned NearestSampler() {
  if (nearestSampler == ~0u) {
    nearestSampler = MakeSampler(D3D12_FILTER_MIN_MAG_MIP_POINT);
    linearSampler = MakeSampler(D3D12_FILTER_MIN_MAG_MIP_LINEAR);
  }
  return nearestSampler;
}

unsigned LinearSampler() {
  NearestSampler();
  return linearSampler;
}

// a rectangle of an RGBA8 resource read back into pixels, its first row first:
// copied into a buffer of the readback heap, then waited for
void ReadBack(D12Resource &image, unsigned x, unsigned y, unsigned width,
              unsigned height, void *pixels) {
  if (x >= image.width || y >= image.height || image.samples > 1)
    return;
  if (x + width > image.width)
    width = image.width - x;
  if (y + height > image.height)
    height = image.height - y;
  if (!width || !height || image.format != DXGI_FORMAT_R8G8B8A8_UNORM)
    return;
  UINT pitch = (width * 4 + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1) &
               ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1);
  D3D12_HEAP_PROPERTIES heap = {};
  heap.Type = D3D12_HEAP_TYPE_READBACK;
  D3D12_RESOURCE_DESC desc = {};
  desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
  desc.Width = (UINT64)pitch * height;
  desc.Height = 1;
  desc.DepthOrArraySize = 1;
  desc.MipLevels = 1;
  desc.SampleDesc.Count = 1;
  desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  ID3D12Resource *buffer = nullptr;
  if (!Check(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                             D3D12_RESOURCE_STATE_COPY_DEST,
                                             nullptr, __uuidof(ID3D12Resource),
                                             (void **)&buffer),
             "CreateCommittedResource (a read-back)"))
    return;
  D3D12_RESOURCE_STATES state = image.state;
  Transition(image, D3D12_RESOURCE_STATE_COPY_SOURCE);
  FlushBarriers();
  D3D12_TEXTURE_COPY_LOCATION dst = {}, src = {};
  dst.pResource = buffer;
  dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
  dst.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  dst.PlacedFootprint.Footprint.Width = width;
  dst.PlacedFootprint.Footprint.Height = height;
  dst.PlacedFootprint.Footprint.Depth = 1;
  dst.PlacedFootprint.Footprint.RowPitch = pitch;
  src.pResource = image.resource;
  src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  D3D12_BOX box = {x, y, 0, x + width, y + height, 1};
  list->CopyTextureRegion(&dst, 0, 0, 0, &src, &box);
  // back as it was, for what's recorded after
  Transition(image, state);
  SubmitAndWait();
  void *mapped = nullptr;
  D3D12_RANGE range = {0, (SIZE_T)desc.Width};
  if (SUCCEEDED(buffer->Map(0, &range, &mapped))) {
    for (unsigned row = 0; row < height; row++)
      memcpy((char *)pixels + (size_t)row * width * 4,
             (const char *)mapped + (size_t)row * pitch, (size_t)width * 4);
    D3D12_RANGE none = {0, 0};
    buffer->Unmap(0, &none);
  }
  buffer->Release();
}
D12Resource *BackDepth() { return &backDepth; }

void Present() {
  Cmd();
  if (statsEnabled) {
    PortLogInfo("d3d12stats: frame %d: %u draws, %u barriers, %u pipelines, "
                "%llu KiB of ring\n",
                frameNumber, stats.draws, stats.barriers, stats.pipelines,
                stats.ringBytes / 1024);
    memset(&stats, 0, sizeof(stats));
  }
  PipelineCacheSave(frameNumber, false);
  frameNumber++;
  int windowWidth, windowHeight;
  PortWindowGetDrawableSize(&windowWidth, &windowHeight);
  if (swapStale || !swapChain || (UINT)windowWidth != swapWidth ||
      (UINT)windowHeight != swapHeight) {
    // what's recorded goes first: the buffers are resized with the GPU idle
    SubmitAndWait();
    WaitFor(fenceNext - 1);
    if (!MakeSwapChain())
      swapStale = true;
  }
  ResolveBack();
  bool present = swapChain && swapBuffers[0];
  if (present) {
    UINT index = swapChain->GetCurrentBackBufferIndex();
    D12Resource target;
    target.resource = swapBuffers[index];
    target.state = D3D12_RESOURCE_STATE_PRESENT;
    if (!presentTried)
      MakePresentPipeline();
    if (presentPipeline) {
      DrawPresentPass(target, CpuDescriptor(HEAP_RTV, swapViews[index]),
                      swapWidth, swapHeight);
      Transition(target, D3D12_RESOURCE_STATE_PRESENT);
      FlushBarriers();
    } else {
      // no swap's pass: the back buffer copied into the window's buffer, its
      // corner (upside down: the back buffer keeps GL's rows)
      Transition(backColor, D3D12_RESOURCE_STATE_COPY_SOURCE);
      Transition(target, D3D12_RESOURCE_STATE_COPY_DEST);
      FlushBarriers();
      D3D12_TEXTURE_COPY_LOCATION dst = {}, src = {};
      dst.pResource = target.resource;
      dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
      src.pResource = backColor.resource;
      src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
      D3D12_BOX box = {0,
                       0,
                       0,
                       (std::min)(backColor.width, swapWidth),
                       (std::min)(backColor.height, swapHeight),
                       1};
      list->CopyTextureRegion(&dst, 0, 0, 0, &src, &box);
      Transition(target, D3D12_RESOURCE_STATE_PRESENT);
      FlushBarriers();
    }
  }
  Submit();
  if (present) {
    // vsync; else Vulkan's MAILBOX where the window is composed (a flip-model
    // present of interval 0 keeps the latest frame, and doesn't tear), else
    // IMMEDIATE's tearing where DXGI allows it (osw.cpp's swap flags)
    bool vsync = PortRendererSwapVsync();
    UINT flags = !vsync && !PortRendererSwapMailbox() && tearing
                     ? DXGI_PRESENT_ALLOW_TEARING
                     : 0;
    HRESULT result = swapChain->Present(vsync ? 1 : 0, flags);
    if (result == DXGI_ERROR_DEVICE_REMOVED ||
        result == DXGI_ERROR_DEVICE_RESET)
      Check(result, "IDXGISwapChain::Present");
    else if (FAILED(result))
      swapStale = true;
  }
  d12FrameSerial++;
  frameIndex = (frameIndex + 1) % FRAMES;
  // the game's next frame: the back buffer at its video mode (a mode change)
  MakeBackBuffer();
}

} // namespace d12

// ---- the glue's backend functions (renderer_glue.h) ----

bool PortRendererCreateContext() {
  if (d12::device)
    return true;
  return d12::Open();
}

void PortRendererMakeCurrent(bool current) {}
void PortRendererBindBackBuffer() {}
// the camera's copy into a texture is rqTextureFromBackBuffer's, on the GPU
bool PortRendererCanBlit() { return true; }
void PortRendererBlitFromBackBuffer(int, int, int, int, int, int, int, int,
                                    bool) {}

// ---- the device's commands (rq/es2/RQES2Misc.cpp's) ----

void RQ_Command_rqInit(char *&qData) {
  // a desktop GPU's caps, as rq/vulkan's: 24-bit depth and stencil, RGBA8
  // targets, DXT as BC1-3 (every feature level 11_0 device has them),
  // anisotropy
  RQCaps[RQC_Depth24] = true;
  RQCaps[RQC_PackedDepthStencil] = true;
  RQCaps[RQC_DXT] = true;
  RQCaps[RQC_RenderRGBA8] = true;
  RQCaps[RQC_Aniso] = true;
  RQCaps[RQC_VertexState] = false;
  // perf1 (#6005): instanced draws, the object matrix's columns a
  // per-instance input slot (RQD3D12State.cpp's input layout)
  RQCaps[RQC_Instancing] = true;
  RQMaxBones = 128;
}

void RQ_Command_rqShutdown(char *&qData) {
  d12::SubmitAndWait();
  d12::PipelineCacheSave(0, true);
}

const char *RQGetVendor() { return "Direct3D 12"; }
const char *RQGetRenderer() { return d12::adapterName; }

// GL's glReadPixels on the selected target: its first row is the bottom one,
// which is the resource's first row here (RQD3D12.h)
void RQ_Command_rqReadPixels(char *&qData) {
  unsigned int x = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int y = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int width = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int height = RQ_PopFromQueue<unsigned int>(qData);
  void *dst = RQ_PopFromQueue<void *>(qData);
  memset(dst, 0, (size_t)width * height * 4);
  if (!d12::currentTarget)
    d12::ResolveBack();
  D12Resource *color = d12::currentTarget ? d12::TargetColor(d12::currentTarget)
                                          : d12::BackColor();
  if (color->resource)
    d12::ReadBack(*color, x, y, width, height, dst);
}

// Render Scale (#5816): #6019's step 4
void RQ_Command_rqSceneBegin(char *&qData) { RQ_PopFromQueue<float>(qData); }
void RQ_Command_rqSceneEnd(char *&qData) {}

// F12's screenshot (#5829): the back buffer as it is drawn through the swap's
// pass (the gamma ramp, the right way up) at its own size, read back and given
// to the screenshot's writer
void RQ_Command_rqScreenshot(char *&qData) { d12::Screenshot(); }

// defined in rq/RenderQueue.cpp: $GTASA_PORT_RATE's time in the swap
extern unsigned long long rqRateSwap;

void RQ_Command_rqSwapBuffers(char *&qData) {
  unsigned long long start = RQ_Nanoseconds();
  d12::Present();
  rqRateSwap += RQ_Nanoseconds() - start;
}

void OS_ScreenSwapBuffers() { d12::Present(); }

void RQ_Command_rqDebugMarker(char *&qData) {}
