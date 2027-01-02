// PC: the Direct3D 11 backend's device (#6018), after rq/metal/RQMTLDevice.mm:
// the device and its immediate context, a DXGI swap chain of the flip model on
// PC's window (never DXGI's exclusive full screen: the window layer covers the
// monitor, window_win32.cpp's CoverMonitor), the frames' rings (dynamic
// buffers written without overwriting what the GPU still reads, discarded when
// full), the back buffer (a texture at the game's video mode, as
// rwmbr_gl.cpp's framebuffer) and the swap: the back buffer drawn to the
// window, the right way up, scaled with its aspect kept, through PC's gamma
// ramp (rwmbr_os.cpp's table), as the other backends' swaps do. Also the
// render queue's device commands (rqInit, rqSwapBuffers, rqReadPixels ...), as
// rq/es2/RQES2Misc.cpp's.
//
// Nothing of d3d11.dll or dxgi.dll is imported: D3D11CreateDevice is looked up
// when the renderer opens, so a start on another renderer never loads them,
// and DXGI's factory is the device's adapter's.
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "../../../../../../../src/Game/Core/Screenshot.h" // F12's screenshots (#5829): the writer
#include "../../../../../platform/platform.h"
#include "../../../../../platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../../../../OSWrapper/OS_BASE/OS/OSSystem.h"
#include "../../../../glue/renderer_glue.h"
#include "../dx/RQDXPacing.h"
#include "RQD3D11.h"
#if defined(GTASA_PORT_RESHADE)
#include "../../../../../reshade/reshade_host.h" // #6241: ReShade (embedded)
#endif

// defined in rq/RenderQueue.cpp
unsigned long long RQ_Nanoseconds();

namespace d11 {

// #6075: the adapter's memory figures (PortRendererVideoMemory): its
// IDXGIAdapter3 (null before Windows 10) and dedicated memory
IDXGIAdapter3 *adapter3;
SIZE_T dedicatedVideoMemory;

ID3D11Device *device;
ID3D11DeviceContext1 *context;
D3D_FEATURE_LEVEL featureLevel;
bool trace;
D11RenderTarget *currentTarget;
bool reshadeActive;

namespace {

// the rings' discards so far (D11Slice's generation)
unsigned ringGeneration = 1;

// a dynamic buffer the frames' data goes into: written from its head on with
// D3D11_MAP_WRITE_NO_OVERWRITE (what the GPU reads is before it), and
// discarded when it's full (the driver gives a fresh one while the GPU reads
// the old)
struct Ring {
  ID3D11Buffer *buffer = nullptr;
  UINT size = 0, head = 0;
  UINT bind = 0;
  bool Make(UINT bytes, UINT bindFlags) {
    D3D11_BUFFER_DESC desc = {};
    desc.ByteWidth = bytes;
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = bindFlags;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    size = bytes;
    // full: its first map is a discard, as a dynamic buffer's first must be
    // on some drivers (#6213)
    head = bytes;
    bind = bindFlags;
    return SUCCEEDED(device->CreateBuffer(&desc, nullptr, &buffer));
  }
  // #6213: the ring discarded now (at offset 0 of a fresh buffer, made
  // larger if bytes need it) unless bytes fit after its head
  void Reserve(UINT bytes, UINT alignment) {
    UINT at = (head + alignment - 1) & ~(alignment - 1);
    if (at + bytes <= size)
      return;
    if (bytes > size) {
      UINT grown = size;
      while (grown < bytes)
        grown *= 2;
      D11Release(buffer);
      if (!Make(grown, bind))
        return;
    }
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(context->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
      context->Unmap(buffer, 0);
    head = 0;
    ringGeneration++;
  }
  D11Slice Write(const void *data, UINT bytes, UINT alignment) {
    D11Slice slice;
    UINT at = (head + alignment - 1) & ~(alignment - 1);
    D3D11_MAP map = D3D11_MAP_WRITE_NO_OVERWRITE;
    if (at + bytes > size) {
      if (bytes > size) {
        // larger than the ring: a ring of its own size from now on
        UINT grown = size;
        while (grown < bytes)
          grown *= 2;
        D11Release(buffer);
        if (!Make(grown, bind))
          return slice;
      }
      at = 0;
      map = D3D11_MAP_WRITE_DISCARD;
      ringGeneration++;
    }
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (FAILED(context->Map(buffer, 0, map, 0, &mapped)))
      return slice;
    memcpy((char *)mapped.pData + at, data, bytes);
    context->Unmap(buffer, 0);
    head = at + bytes;
    slice.buffer = buffer;
    slice.offset = at;
    slice.generation = ringGeneration;
    return slice;
  }
};

Ring geometry, constants;

// a texture of the back buffer's set: its colour (sampled, copied and read),
// its multisampled image (drawn into when PC's Antialiasing has samples, then
// resolved into the colour) and its depth and stencil
struct BackSet {
  ID3D11Texture2D *color = nullptr, *multisampled = nullptr, *depth = nullptr;
  ID3D11ShaderResourceView *colorView = nullptr;
  ID3D11RenderTargetView *colorTarget = nullptr, *multisampledTarget = nullptr;
  ID3D11DepthStencilView *depthView = nullptr;
  unsigned width = 0, height = 0, samples = 1;
  DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
  bool unresolved = false; // drawn into multisampled since its last resolve
  void Release() {
#if defined(GTASA_PORT_RESHADE)
    // #6241: add-ons see the back buffer's images (and Render Scale's)
    if (reshadeActive) {
      for (ID3D11View *view :
           {(ID3D11View *)colorView, (ID3D11View *)colorTarget,
            (ID3D11View *)multisampledTarget, (ID3D11View *)depthView})
        PortReShadeD3D11View(view, false);
      for (ID3D11Texture2D *texture : {color, multisampled, depth})
        PortReShadeD3D11Resource(texture, false);
    }
#endif
    D11Release(colorView);
    D11Release(colorTarget);
    D11Release(multisampledTarget);
    D11Release(depthView);
    D11Release(color);
    D11Release(multisampled);
    D11Release(depth);
    width = height = 0;
  }
};

IDXGIFactory2 *factory;
IDXGISwapChain1 *swapChain;
ID3D11RenderTargetView *swapTarget;
UINT swapWidth, swapHeight;
bool tearing;   // DXGI_FEATURE_PRESENT_ALLOW_TEARING
bool flipModel; // FLIP_DISCARD (Windows 10), else FLIP_SEQUENTIAL
UINT swapFlags; // the swap chain's flags, which ResizeBuffers takes again
// Frame Pacing (#5588, ../dx/RQDXPacing.h) on the swap chain's frame-latency
// object (FLIP_DISCARD's, with a frame queued at most), which the swap also
// waits for before it draws into the swap chain's buffer
dx::FramePacing pacing;
HMODULE d3d11;
BackSet back, scene;
bool sceneActive;
float frameScale = 1.0f;
bool scaleFailed;
unsigned frameSerial = 1;
int frameNumber;
// the swap's pass (dxbc.py's present shaders) and the gamma ramp's table
ID3D11VertexShader *presentVertex;
ID3D11PixelShader *presentPixel, *presentFxaaPixel, *presentSmoothPixel,
    *presentSmoothFxaaPixel, *scalePixel;
ID3D11Texture2D *gammaTexture, *smoothTexture;
ID3D11ShaderResourceView *gammaView, *smoothView;
unsigned gammaSeen = ~0u, smoothSeen = ~0u;
bool smooth, highPrecision;
ID3D11SamplerState *nearestSampler, *linearSampler;
ID3D11RasterizerState *plainRaster;
ID3D11BlendState *plainBlend;
ID3D11DepthStencilState *noDepth;
char openFailure[256];

bool Fail(const char *format, ...) {
  va_list args;
  va_start(args, format);
  vsnprintf(openFailure, sizeof(openFailure), format, args);
  va_end(args);
  PortLogError("renderer: Direct3D 11: %s\n", openFailure);
  PortRendererFailed("%s", openFailure);
  return false;
}

ID3D11SamplerState *MakeSampler(D3D11_FILTER filter) {
  D3D11_SAMPLER_DESC desc = {};
  desc.Filter = filter;
  desc.AddressU = desc.AddressV = desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
  desc.MaxLOD = D3D11_FLOAT32_MAX;
  desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
  ID3D11SamplerState *sampler = nullptr;
  device->CreateSamplerState(&desc, &sampler);
  return sampler;
}

ID3D11Texture2D *MakeTexture(unsigned width, unsigned height,
                             DXGI_FORMAT format, unsigned samples, UINT bind) {
  D3D11_TEXTURE2D_DESC desc = {};
  desc.Width = width;
  desc.Height = height;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = format;
  desc.SampleDesc.Count = samples;
  desc.Usage = D3D11_USAGE_DEFAULT;
  desc.BindFlags = bind;
  ID3D11Texture2D *texture = nullptr;
  device->CreateTexture2D(&desc, nullptr, &texture);
  return texture;
}

// a back buffer's set at a size, format and samples, cleared
bool MakeBackSet(BackSet &set, unsigned width, unsigned height,
                 unsigned samples) {
  set.Release();
  set.width = width;
  set.height = height;
  set.samples = samples;
  set.format = ColourFormat();
  set.color =
      MakeTexture(width, height, set.format, 1,
                  D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
  if (samples > 1)
    set.multisampled = MakeTexture(width, height, set.format, samples,
                                   D3D11_BIND_RENDER_TARGET);
  set.depth = MakeTexture(width, height, DXGI_FORMAT_D24_UNORM_S8_UINT, samples,
                          D3D11_BIND_DEPTH_STENCIL);
  if (!set.color || (samples > 1 && !set.multisampled) || !set.depth) {
    set.Release();
    return false;
  }
  device->CreateShaderResourceView(set.color, nullptr, &set.colorView);
  device->CreateRenderTargetView(set.color, nullptr, &set.colorTarget);
  if (set.multisampled)
    device->CreateRenderTargetView(set.multisampled, nullptr,
                                   &set.multisampledTarget);
  device->CreateDepthStencilView(set.depth, nullptr, &set.depthView);
#if defined(GTASA_PORT_RESHADE)
  if (reshadeActive) {
    for (ID3D11Texture2D *texture : {set.color, set.multisampled, set.depth})
      PortReShadeD3D11Resource(texture, true);
    for (ID3D11View *view :
         {(ID3D11View *)set.colorView, (ID3D11View *)set.colorTarget,
          (ID3D11View *)set.multisampledTarget, (ID3D11View *)set.depthView})
      PortReShadeD3D11View(view, true);
  }
#endif
  const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
  context->ClearRenderTargetView(set.colorTarget, black);
  if (set.multisampledTarget)
    context->ClearRenderTargetView(set.multisampledTarget, black);
  context->ClearDepthStencilView(
      set.depthView, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
  set.unresolved = false;
  return true;
}

void Resolve(BackSet &set) {
  if (set.multisampled && set.unresolved)
    context->ResolveSubresource(set.color, 0, set.multisampled, 0, set.format);
  set.unresolved = false;
}

// the back buffer at the game's video mode, with the samples PC's
// Antialiasing chose
void MakeBackBuffer() {
  unsigned width = OS_ScreenGetWidth(), height = OS_ScreenGetHeight();
  unsigned samples = PortRendererSamples();
  if (samples < 1)
    samples = 1;
  if (back.color && back.width == width && back.height == height &&
      back.samples == samples && back.format == ColourFormat())
    return;
  context->OMSetRenderTargets(0, nullptr, nullptr);
  if (!MakeBackSet(back, width, height, samples) && samples > 1)
    MakeBackSet(back, width, height, 1);
  TargetChanged();
  if (trace)
    PortLogInfo("renderer: back buffer %ux%u, %u sample%s%s\n", width, height,
                back.samples, back.samples > 1 ? "s" : "",
                highPrecision ? ", RGBA16_UNORM (smooth gradients)" : "");
}

// Smooth Gradients (#5614): the row's state as the swap takes it (as the
// device opens, then at each present)
void TakeSmoothGradients() {
  bool wanted = PortRendererSmoothGradients();
  if (wanted != smooth && trace)
    PortLogInfo("renderer: smooth gradients %s\n",
                wanted ? "on: 16-bit targets (RGBA16_UNORM), the swap dithered"
                       : "off: 8-bit targets, no dither");
  smooth = wanted;
  if (wanted != highPrecision) {
    highPrecision = wanted;
    TargetsSetFormat(ColourFormat());
  }
}

ID3D11ShaderResourceView *Table(ID3D11Texture2D *&texture, unsigned height,
                                ID3D11ShaderResourceView *&view) {
  if (!texture) {
    texture = MakeTexture(256, height, DXGI_FORMAT_R8G8B8A8_UNORM, 1,
                          D3D11_BIND_SHADER_RESOURCE);
    if (texture)
      device->CreateShaderResourceView(texture, nullptr, &view);
  }
  return view;
}

// the gamma ramp's table into its texture when it has changed
void UpdateGammaTable() {
  unsigned char table[256 * 3];
  bool identity;
  unsigned version = PortRendererGetGammaRamp(table, &identity);
  if (version == gammaSeen && gammaTexture)
    return;
  if (!Table(gammaTexture, 1, gammaView))
    return;
  gammaSeen = version;
  unsigned char texels[256 * 4];
  for (int i = 0; i < 256; i++) {
    for (int c = 0; c < 3; c++)
      texels[i * 4 + c] = identity ? i : table[i * 3 + c];
    texels[i * 4 + 3] = 255;
  }
  context->UpdateSubresource(gammaTexture, 0, nullptr, texels, 256 * 4, 0);
}

// Smooth Gradients' (#5614): the ramp's 16-bit table (a 256x2 RGBA8)
void UpdateSmoothTable() {
  unsigned char texels[256 * 2 * 4];
  unsigned version = PortRendererGetGammaRamp16(texels);
  if (version == smoothSeen && smoothTexture)
    return;
  if (!Table(smoothTexture, 2, smoothView))
    return;
  smoothSeen = version;
  context->UpdateSubresource(smoothTexture, 0, nullptr, texels, 256 * 4, 0);
}

// the sample counts the back buffer can have, for the menu (render_null.cpp's
// RwD3D9EngineGetMaxMultiSamplingLevels): those both its formats have
void FindSampleCounts() {
  unsigned counts = 1;
  for (unsigned samples = 2; samples <= 16; samples *= 2) {
    UINT colour = 0, wide = 0, depth = 0;
    device->CheckMultisampleQualityLevels(DXGI_FORMAT_R8G8B8A8_UNORM, samples,
                                          &colour);
    device->CheckMultisampleQualityLevels(DXGI_FORMAT_R16G16B16A16_UNORM,
                                          samples, &wide);
    device->CheckMultisampleQualityLevels(DXGI_FORMAT_D24_UNORM_S8_UINT,
                                          samples, &depth);
    if (colour && wide && depth)
      counts |= samples;
  }
  PortRendererSetSampleCounts(counts);
}

// the swap's pass's pixel shader: the gamma ramp's, with FXAA, or Smooth
// Gradients' (the table to bind with it in table)
ID3D11PixelShader *PresentPass(bool &fxaa, ID3D11ShaderResourceView *&table) {
  fxaa = PortRendererFxaa();
  if (fxaa && !presentFxaaPixel) {
    presentFxaaPixel = PixelShader(vk::presentFxaaPixel);
    if (!presentFxaaPixel) {
      PortLogWarn("renderer: Direct3D 11: no FXAA pass: no FXAA\n");
      fxaa = false;
    }
  }
  fxaa = fxaa && presentFxaaPixel;
  UpdateGammaTable();
  table = gammaView;
  if (smooth) {
    ID3D11PixelShader *&pass =
        fxaa ? presentSmoothFxaaPixel : presentSmoothPixel;
    if (!pass)
      pass = PixelShader(fxaa ? vk::presentSmoothFxaaPixel
                              : vk::presentSmoothPixel);
    if (pass) {
      UpdateSmoothTable();
      table = smoothView;
      return pass;
    }
  }
  return fxaa ? presentFxaaPixel : presentPixel;
}

// a pass of presentVertex's triangle: the state of the backend's own draws
void FullScreenPass(ID3D11RenderTargetView *target, float x, float y,
                    float width, float height, ID3D11PixelShader *pixel) {
  context->OMSetRenderTargets(1, &target, nullptr);
  D3D11_VIEWPORT viewport = {x, y, width, height, 0.0f, 1.0f};
  context->RSSetViewports(1, &viewport);
  context->RSSetState(plainRaster);
  context->OMSetBlendState(plainBlend, nullptr, 0xffffffff);
  context->OMSetDepthStencilState(noDepth, 0);
  context->IASetInputLayout(nullptr);
  context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  context->VSSetShader(presentVertex, nullptr, 0);
  context->PSSetShader(pixel, nullptr, 0);
  context->Draw(3, 0);
}

void BindPresentResources(ID3D11ShaderResourceView *scene, bool linear,
                          ID3D11ShaderResourceView *table) {
  // the back buffer out of the output first: Direct3D won't bind a texture
  // for sampling while it's a target, and leaves the slot empty
  context->OMSetRenderTargets(0, nullptr, nullptr);
  ID3D11ShaderResourceView *views[2] = {scene, table};
  ID3D11SamplerState *samplers[2] = {linear ? linearSampler : nearestSampler,
                                     nearestSampler};
  context->PSSetShaderResources(dx::DX_TEXTURE_REGISTER, 2, views);
  context->PSSetSamplers(dx::DX_TEXTURE_REGISTER, 2, samplers);
}

void UnbindResources() {
  ID3D11ShaderResourceView *none[D11_TEXTURE_SLOTS] = {};
  context->PSSetShaderResources(dx::DX_TEXTURE_REGISTER, D11_TEXTURE_SLOTS,
                                none);
  context->VSSetShaderResources(dx::DX_TEXTURE_REGISTER, D11_TEXTURE_SLOTS,
                                none);
}

// the swap chain's buffers at the window's size, its view made again
void SizeSwapChain() {
  int width = 0, height = 0;
  PortWindowGetDrawableSize(&width, &height);
  if (width <= 0 || height <= 0)
    return;
  if (swapTarget && (UINT)width == swapWidth && (UINT)height == swapHeight)
    return;
  context->OMSetRenderTargets(0, nullptr, nullptr);
  D11Release(swapTarget);
#if defined(GTASA_PORT_RESHADE)
  // #6241: the runtime's views of the buffers go first (DXGI's ResizeBuffers
  // fails while any is held), and come back with the new ones
  if (reshadeActive)
    PortReShadeD3D11SwapchainReset();
#endif
  if (FAILED(swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN,
                                      swapFlags)))
    return;
#if defined(GTASA_PORT_RESHADE)
  if (reshadeActive)
    PortReShadeD3D11Swapchain(swapChain);
#endif
  ID3D11Texture2D *buffer = nullptr;
  if (SUCCEEDED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D),
                                     (void **)&buffer))) {
    device->CreateRenderTargetView(buffer, nullptr, &swapTarget);
    buffer->Release();
  }
  swapWidth = width;
  swapHeight = height;
  TargetChanged();
  if (trace)
    PortLogInfo("renderer: Direct3D 11 swap chain %dx%d\n", width, height);
}

// the window's shot ($GTASA_PORT_SCREENSHOT_WINDOW's), or the back buffer's
void TestScreenshot() {
  char name[1024];
  if (!PortRendererScreenshotName(frameNumber, name, sizeof(name)))
    return;
  Resolve(back);
  std::vector<unsigned char> pixels((size_t)back.width * back.height * 4);
  ReadBack(back.color, 0, 0, back.width, back.height, D11Data(pixels));
  PortRendererWriteScreenshot(name, frameNumber, "back buffer", back.width,
                              back.height, D11Data(pixels));
}

// ---- #6075: the performance overlay's GPU times ----
//
// While the overlay is shown (RQStatsWanted()), each frame is
// bracketed by a disjoint query and two timestamps, in a ring of TIMER_FRAMES,
// with two more for each of the shadow map's caster passes (rq/vulkan's, at
// most TIMER_SHADOW_PASSES a frame): a frame's are read TIMER_FRAMES - 1
// frames later without a flush, and if the GPU hasn't got there yet the
// frame's time is left out (nothing waits).

const unsigned TIMER_FRAMES = 4;
const unsigned TIMER_SHADOW_PASSES = 2;
struct TimerFrame {
  ID3D11Query *disjoint, *begin, *end;
  ID3D11Query *shadow[2 * TIMER_SHADOW_PASSES]; // #6223
  unsigned shadowMarks;
  bool issued;
  // stagetimes: a timestamp at each stage's mark of the detailed overlay
  // (rqGpuMark's RQGM_Stage), made the first time the stages are wanted
  ID3D11Query *stageMarks[PORT_STAGE_MARKS];
  RQStageFrame stages;
};
TimerFrame timerFrames[TIMER_FRAMES];
unsigned timerNext;
bool timerTried, timerOk, timerOpen;
bool stageTried, stageOk; // stagetimes

bool TimerReady() {
  if (!timerTried) {
    timerTried = true;
    timerOk = true;
    for (unsigned i = 0; i < TIMER_FRAMES && timerOk; i++) {
      D3D11_QUERY_DESC desc = {};
      desc.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
      timerOk = SUCCEEDED(device->CreateQuery(&desc, &timerFrames[i].disjoint));
      desc.Query = D3D11_QUERY_TIMESTAMP;
      timerOk = timerOk &&
                SUCCEEDED(device->CreateQuery(&desc, &timerFrames[i].begin)) &&
                SUCCEEDED(device->CreateQuery(&desc, &timerFrames[i].end));
      for (unsigned j = 0; j < 2 * TIMER_SHADOW_PASSES && timerOk; j++)
        timerOk =
            SUCCEEDED(device->CreateQuery(&desc, &timerFrames[i].shadow[j]));
    }
  }
  return timerOk;
}

// stagetimes: the stages' marks' queries, while the stages are wanted
bool TimerStagesReady() {
  if (!RQStatsStagesWanted())
    return false;
  if (!stageTried) {
    stageTried = true;
    stageOk = true;
    D3D11_QUERY_DESC desc = {};
    desc.Query = D3D11_QUERY_TIMESTAMP;
    for (unsigned i = 0; i < TIMER_FRAMES && stageOk; i++)
      for (unsigned j = 0; j < PORT_STAGE_MARKS && stageOk; j++)
        stageOk = SUCCEEDED(
            device->CreateQuery(&desc, &timerFrames[i].stageMarks[j]));
  }
  return stageOk;
}

// the oldest frame's, if the GPU has done it
void TimerRead(TimerFrame &frame) {
  if (!frame.issued)
    return;
  D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint;
  UINT64 begin, end;
  const UINT flags = D3D11_ASYNC_GETDATA_DONOTFLUSH;
  if (context->GetData(frame.disjoint, &disjoint, sizeof(disjoint), flags) !=
          S_OK ||
      context->GetData(frame.begin, &begin, sizeof(begin), flags) != S_OK ||
      context->GetData(frame.end, &end, sizeof(end), flags) != S_OK)
    return; // not yet: dropped, the slot is used again
  UINT64 shadow[2 * TIMER_SHADOW_PASSES] = {};
  for (unsigned i = 0; i < frame.shadowMarks; i++)
    if (context->GetData(frame.shadow[i], &shadow[i], sizeof(shadow[i]),
                         flags) != S_OK)
      return;
  // stagetimes
  unsigned long long marks[PORT_STAGE_MARKS];
  for (unsigned i = 0; frame.stages.timed && i < frame.stages.count; i++)
    if (context->GetData(frame.stageMarks[i], &marks[i], sizeof(marks[i]),
                         flags) != S_OK)
      return;
  frame.issued = false;
  if (disjoint.Disjoint || !disjoint.Frequency)
    return;
  const double toNs = 1e9 / (double)disjoint.Frequency;
  if (end > begin)
    RQStatsGpuFrame((unsigned long long)((double)(end - begin) * toNs));
  if (frame.shadowMarks >= 2) {
    unsigned long long shadowNs = 0;
    for (unsigned i = 0; i + 1 < frame.shadowMarks; i += 2)
      if (shadow[i + 1] > shadow[i])
        shadowNs +=
            (unsigned long long)((double)(shadow[i + 1] - shadow[i]) * toNs);
    RQStatsGpuShadow(shadowNs);
  }
  RQStatsGpuStages(frame.stages, begin, marks, end, toNs); // stagetimes
}

// #6223: a shadow map caster pass's mark (rqGpuMark), rq/vulkan's
// TimerShadowMark: its begin and end timestamps, at most TIMER_SHADOW_PASSES
// passes a frame
void TimerShadowMark(RQGpuMark mark) {
  if (!timerOpen)
    return;
  TimerFrame &frame = timerFrames[timerNext];
  const bool begin = mark == RQGM_ShadowBegin;
  if ((frame.shadowMarks % 2 == 0) != begin ||
      frame.shadowMarks >= 2 * TIMER_SHADOW_PASSES)
    return;
  context->End(frame.shadow[frame.shadowMarks++]);
}

// stagetimes: a stage's mark (rqGpuMark's RQGM_Stage), at most
// PORT_STAGE_MARKS a frame
void TimerStageMark(unsigned stage) {
  if (!timerOpen)
    return;
  TimerFrame &frame = timerFrames[timerNext];
  const int index = frame.stages.Mark(stage);
  if (index >= 0)
    context->End(frame.stageMarks[index]);
}

// the frame's end, before the swap's present, then the next frame's start
void TimerFrameEnd() {
  if (timerOpen) {
    TimerFrame &frame = timerFrames[timerNext];
    context->End(frame.end);
    context->End(frame.disjoint);
    frame.shadowMarks &= ~1u; // a caster pass begun and not ended: nothing
    frame.issued = true;
    timerOpen = false;
    timerNext = (timerNext + 1) % TIMER_FRAMES;
  }
  if (!RQStatsWanted() || !TimerReady())
    return;
  TimerFrame &next = timerFrames[timerNext];
  TimerRead(next);
  next.issued = false;
  next.shadowMarks = 0;
  next.stages.Begin(TimerStagesReady()); // stagetimes
  context->Begin(next.disjoint);
  context->End(next.begin);
  timerOpen = true;
}

void Present() {
  SizeSwapChain();
  TestScreenshot();
  frameNumber++;
  Resolve(back);
  UnbindResources();
  // a buffer of the swap chain free to draw into (the frame-latency object,
  // at most a second, or already: Frame Pacing's wait after the last
  // present); none, and the frame isn't shown
  bool present = pacing.BeforePass();
  if (present && swapTarget && back.colorView) {
    const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    context->ClearRenderTargetView(swapTarget, black);
    bool fxaa;
    ID3D11ShaderResourceView *table;
    ID3D11PixelShader *pixel = PresentPass(fxaa, table);
    // the largest rectangle of the back buffer's aspect, centred
    // (rwmbr_gl.cpp's)
    long long extentWidth = swapWidth, extentHeight = swapHeight;
    long long width = extentWidth, height = extentHeight;
    if (extentWidth * back.height > extentHeight * back.width)
      width = extentHeight * back.width / back.height;
    else
      height = extentWidth * back.height / back.width;
    // FXAA's taps are bilinear
    bool nearest = !fxaa && width == (long long)back.width &&
                   height == (long long)back.height;
    BindPresentResources(back.colorView, !nearest, table);
    FullScreenPass(swapTarget, (float)((extentWidth - width) / 2),
                   (float)((extentHeight - height) / 2), (float)width,
                   (float)height, pixel);
    UnbindResources();
#if defined(GTASA_PORT_RESHADE)
    // #6241: the present's event and ReShade's overlay, on the swap chain's
    // buffer; its draws leave the context's state as they like
    if (reshadeActive) {
      PortReShadeD3D11Present();
      InvalidateState();
    }
#endif
  }
  // the flip's vsync, and the mailbox the frame limit above the refresh asks
  // for: the flip model's interval 0 without tearing shows the newest frame
  // at each refresh (DWM's), with tearing (where DXGI allows it) as soon as
  // it's done; a paced swap below the refresh shows each frame for its whole
  // number of refreshes (Frame Pacing, ../dx/RQDXPacing.h)
  if (present) {
    bool vsync = PortRendererSwapVsync();
    UINT interval =
        vsync ? pacing.Interval((void *)PortWindowNativeHandle()) : 0;
    UINT flags = 0;
    if (!vsync && tearing && !PortRendererSwapMailbox())
      flags = DXGI_PRESENT_ALLOW_TEARING;
    TimerFrameEnd(); // #6075
    PortWaitNote("the GPU: IDXGISwapChain::Present");
    HRESULT result = swapChain->Present(interval, flags);
    PortWaitNote(NULL);
    if (result == DXGI_ERROR_DEVICE_REMOVED ||
        result == DXGI_ERROR_DEVICE_RESET)
      PortLogError("renderer: Direct3D 11: the device was lost (0x%08lx, "
                   "reason 0x%08lx)\n",
                   (unsigned long)result,
                   (unsigned long)device->GetDeviceRemovedReason());
    present = SUCCEEDED(result);
  }
  // Frame Pacing (#5588): a paced swap waits until its frame is on screen
  pacing.AfterPresent(present);
  // the flip model unbinds the swap chain's buffer
  TargetChanged();
  frameSerial++;
  // a new video mode's back buffer, or antialiasing's count, or Smooth
  // Gradients' targets (#5614), from the next frame on
  TakeSmoothGradients();
  MakeBackBuffer();
}

} // namespace

// ---- what the other units ask of the device ----

D11Slice Geometry(const void *data, UINT size) {
  return geometry.Write(data, size, 16);
}

void GeometryReserve(UINT bytes) { geometry.Reserve(bytes, 16); }

D11Slice Constants(const void *data, UINT size) {
  // whole 256 bytes (16 constants), as VSSetConstantBuffers1 binds them
  static std::vector<unsigned char> padded;
  UINT bytes = (size + 255) & ~255u;
  if (bytes != size) {
    padded.assign(bytes, 0);
    memcpy(D11Data(padded), data, size);
    data = D11Data(padded);
  }
  return constants.Write(data, bytes, 256);
}

bool SliceCurrent(const D11Slice &slice) {
  return slice.buffer && slice.generation == ringGeneration;
}

ID3D11Texture2D *BackColor() { return back.color; }
ID3D11ShaderResourceView *BackColorView() { return back.colorView; }
ID3D11RenderTargetView *BackTarget() {
  return back.multisampledTarget ? back.multisampledTarget : back.colorTarget;
}
ID3D11DepthStencilView *BackDepth() { return back.depthView; }
ID3D11Texture2D *BackDepthTexture() { return back.depth; }
unsigned BackSamples() { return back.samples; }
void ResolveBack() { Resolve(back); }
void BackDrawn() { back.unresolved = back.multisampled != nullptr; }
unsigned FrameSerial() { return frameSerial; }

DXGI_FORMAT ColourFormat() {
  return highPrecision ? DXGI_FORMAT_R16G16B16A16_UNORM
                       : DXGI_FORMAT_R8G8B8A8_UNORM;
}

void ReadBack(ID3D11Texture2D *texture, int x, int y, unsigned width,
              unsigned height, void *pixels) {
  if (!width || !height || !texture)
    return;
  D3D11_TEXTURE2D_DESC desc;
  texture->GetDesc(&desc);
  if (x < 0 || y < 0 || x + width > desc.Width || y + height > desc.Height ||
      desc.SampleDesc.Count != 1)
    return;
  const bool wide = desc.Format == DXGI_FORMAT_R16G16B16A16_UNORM;
  D3D11_TEXTURE2D_DESC staging = {};
  staging.Width = width;
  staging.Height = height;
  staging.MipLevels = 1;
  staging.ArraySize = 1;
  staging.Format = desc.Format;
  staging.SampleDesc.Count = 1;
  staging.Usage = D3D11_USAGE_STAGING;
  staging.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  ID3D11Texture2D *copy = nullptr;
  if (FAILED(device->CreateTexture2D(&staging, nullptr, &copy)))
    return;
  D3D11_BOX box = {(UINT)x, (UINT)y, 0, (UINT)x + width, (UINT)y + height, 1};
  context->CopySubresourceRegion(copy, 0, 0, 0, 0, texture, 0, &box);
  D3D11_MAPPED_SUBRESOURCE mapped;
  PortWaitNote("the GPU: a read-back (ID3D11DeviceContext::Map)");
  HRESULT result = context->Map(copy, 0, D3D11_MAP_READ, 0, &mapped);
  PortWaitNote(NULL);
  if (SUCCEEDED(result)) {
    for (unsigned row = 0; row < height; row++) {
      const unsigned char *from =
          (const unsigned char *)mapped.pData + (size_t)row * mapped.RowPitch;
      unsigned char *to = (unsigned char *)pixels + (size_t)row * width * 4;
      if (wide) {
        const uint16_t *wideFrom = (const uint16_t *)from;
        for (unsigned i = 0; i < width * 4; i++)
          to[i] = (unsigned char)((wideFrom[i] * 255u + 32767u) / 65535u);
      } else if (desc.Format == DXGI_FORMAT_B8G8R8A8_UNORM) {
        for (unsigned i = 0; i < width; i++) {
          to[i * 4] = from[i * 4 + 2];
          to[i * 4 + 1] = from[i * 4 + 1];
          to[i * 4 + 2] = from[i * 4];
          to[i * 4 + 3] = from[i * 4 + 3];
        }
      } else
        memcpy(to, from, (size_t)width * 4);
    }
    context->Unmap(copy, 0);
  }
  copy->Release();
}

ID3D11VertexShader *VertexShader(const std::string &source) {
  size_t bytes = 0;
  const void *code = dx::FindDXBC(vk::SPIRVKey(source, true), &bytes);
  ID3D11VertexShader *shader = nullptr;
  if (!code ||
      FAILED(device->CreateVertexShader(code, bytes, nullptr, &shader)))
    PortLogWarn("renderer: Direct3D 11: a vertex shader of the backend's own "
                "isn't in the DXBC table (tools/dxbc.py)\n");
  return shader;
}

ID3D11PixelShader *PixelShader(const std::string &source) {
  size_t bytes = 0;
  const void *code = dx::FindDXBC(vk::SPIRVKey(source, false), &bytes);
  ID3D11PixelShader *shader = nullptr;
  if (!code || FAILED(device->CreatePixelShader(code, bytes, nullptr, &shader)))
    PortLogWarn("renderer: Direct3D 11: a pixel shader of the backend's own "
                "isn't in the DXBC table (tools/dxbc.py)\n");
  return shader;
}

// ---- Render Scale (#5816, docs/linux-port.md#render-scale) ----

bool SceneActive() { return sceneActive; }
float SceneFrameScale() { return frameScale; }
unsigned LargestTexture() {
  return featureLevel >= D3D_FEATURE_LEVEL_11_0 ? 16384 : 8192;
}

void SceneBegin(float wanted) {
  if (sceneActive)
    return;
  const unsigned width = back.width, height = back.height;
  unsigned samples = back.samples;
  if (!scalePixel && !scaleFailed) {
    scalePixel = PixelShader(vk::scalePixel);
    scaleFailed = !scalePixel;
    if (scaleFailed)
      PortLogWarn("renderer: Direct3D 11: the render scale's filter can't be "
                  "made: the scene at the video mode's size\n");
  }
  // a colour and a resolve of 8 (16-bit: 16) bytes, depth and stencil of 4,
  // a GPU's own memory's half
  float scale =
      scaleFailed
          ? 1.0f
          : PortRendererFitRenderScale(wanted, width, height, LargestTexture(),
                                       samples, highPrecision ? 8.0 : 4.0, 4.0,
                                       0.0, 0.0, "Direct3D 11");
  frameScale = scale;
  if (scale == 1.0f) {
    scene.Release();
    return;
  }
  unsigned sceneWidth, sceneHeight;
  PortRendererScaledSize(scale, width, height, sceneWidth, sceneHeight);
  if (scene.width != sceneWidth || scene.height != sceneHeight ||
      scene.samples != samples || scene.format != ColourFormat() ||
      !scene.color) {
    if (!MakeBackSet(scene, sceneWidth, sceneHeight, samples)) {
      frameScale = 1.0f;
      return;
    }
    if (trace)
      PortLogInfo("renderer: Direct3D 11: render scale %.2f: the scene %ux%u, "
                  "%u sample%s\n",
                  scale, sceneWidth, sceneHeight, samples,
                  samples > 1 ? "s" : "");
  }
  std::swap(back, scene);
  sceneActive = true;
  if (!currentTarget)
    SetViewport(0, 0, sceneWidth, sceneHeight);
  TargetChanged();
}

void SceneEnd() {
  if (!sceneActive)
    return;
  sceneActive = false;
  std::swap(back, scene); // the video mode's back buffer again; scene has the
                          // scene
  Resolve(scene);
  UnbindResources();
  if (scalePixel) {
    const float block[4] = {(float)scene.width / back.width,
                            (float)scene.height / back.height,
                            (float)scene.width, (float)scene.height};
    D11Slice slice = Constants(block, sizeof(block));
    UINT first = slice.offset / 16, count = 16;
    context->PSSetConstantBuffers1(dx::DX_UNIFORM_REGISTER, 1, &slice.buffer,
                                   &first, &count);
    ID3D11ShaderResourceView *view = scene.colorView;
    // the scene out of the output first (BindPresentResources')
    context->OMSetRenderTargets(0, nullptr, nullptr);
    context->PSSetShaderResources(dx::DX_TEXTURE_REGISTER, 1, &view);
    context->PSSetSamplers(dx::DX_TEXTURE_REGISTER, 1, &linearSampler);
    FullScreenPass(BackTarget(), 0.0f, 0.0f, (float)back.width,
                   (float)back.height, scalePixel);
    BackDrawn();
    UnbindResources();
  }
  // the video mode's depth and stencil cleared for the HUD (the frame's clear
  // was the scene's)
  context->ClearDepthStencilView(
      back.depthView, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
  if (!currentTarget)
    SetViewport(0, 0, back.width, back.height);
  TargetChanged();
}

// F12's screenshot (#5829, src/Game/Core/Screenshot.h), at rqScreenshot
// (before Render Scale's scene ends): the back buffer as it is now (the
// scene's while it's open) drawn through the swap's pass at its own size into
// a BGRA8 texture, read back and given to the screenshot's writer
void Screenshot() {
  Resolve(back);
  UnbindResources();
  const unsigned width = back.width, height = back.height;
  unsigned char *pixels = (unsigned char *)malloc((size_t)width * height * 4);
  bool fxaa;
  ID3D11ShaderResourceView *table;
  ID3D11PixelShader *pixel = PresentPass(fxaa, table);
  ID3D11Texture2D *shot =
      pixels && width && height
          ? MakeTexture(width, height, DXGI_FORMAT_B8G8R8A8_UNORM, 1,
                        D3D11_BIND_RENDER_TARGET)
          : nullptr;
  ID3D11RenderTargetView *shotTarget = nullptr;
  if (shot)
    device->CreateRenderTargetView(shot, nullptr, &shotTarget);
  if (!pixel || !shotTarget) {
    D11Release(shotTarget);
    D11Release(shot);
    PortScreenshotSave(pixels, 0, 0, 0, NULL);
    return;
  }
  BindPresentResources(back.colorView, fxaa, table);
  FullScreenPass(shotTarget, 0.0f, 0.0f, (float)width, (float)height, pixel);
  UnbindResources();
  ReadBack(shot, 0, 0, width, height, pixels); // as RGBA
  D11Release(shotTarget);
  D11Release(shot);
  TargetChanged();
  PortScreenshotSave(pixels, width, height, 0, NULL);
}

namespace {

// the device on PC's window, the rings, the back buffer and the swap's pass.
// Every step is checked: a failure says why and returns false, which the game
// reports (#4745)
bool Open() {
  trace = getenv("GTASA_PORT_TRACE") != NULL;
  openFailure[0] = 0;
  HWND window = (HWND)PortWindowNativeHandle();
  if (!window)
    return Fail("no window to draw on");
  d3d11 = LoadLibraryA("d3d11.dll");
  PFN_D3D11_CREATE_DEVICE create =
      d3d11
          ? (PFN_D3D11_CREATE_DEVICE)GetProcAddress(d3d11, "D3D11CreateDevice")
          : nullptr;
  if (!create)
    return Fail("no d3d11.dll (Direct3D 11)");
  // $GTASA_PORT_D3D11_DEBUG: the debug layer (the Windows SDK's, or the
  // Graphics Tools feature's), its messages in the debugger's output
  UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
  if (getenv("GTASA_PORT_D3D11_DEBUG"))
    flags |= D3D11_CREATE_DEVICE_DEBUG;
  const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1,
                                      D3D_FEATURE_LEVEL_11_0};
  ID3D11DeviceContext *immediate = nullptr;
  // the default adapter: the one Windows' graphics settings (and NVIDIA's
  // Optimus profiles) give the game
  HRESULT result =
      create(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 2,
             D3D11_SDK_VERSION, &device, &featureLevel, &immediate);
  if (result == E_INVALIDARG) // the 11.0 runtime, which hasn't got 11_1
    result =
        create(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels + 1, 1,
               D3D11_SDK_VERSION, &device, &featureLevel, &immediate);
  if (FAILED(result))
    return Fail("no Direct3D 11 device of feature level 11_0 (0x%08lx)",
                (unsigned long)result);
  result = immediate->QueryInterface(__uuidof(ID3D11DeviceContext1),
                                     (void **)&context);
  immediate->Release();
  if (FAILED(result))
    return Fail("the Direct3D 11.1 runtime is missing (Windows 8 or later)");
  D3D11_FEATURE_DATA_D3D11_OPTIONS options = {};
  device->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &options,
                              sizeof(options));
  if (!options.ConstantBufferOffsetting)
    return Fail("the driver can't bind constant buffers at an offset");

  // DXGI: the device's adapter's factory
  IDXGIDevice *dxgiDevice = nullptr;
  IDXGIAdapter *adapter = nullptr;
  DXGI_ADAPTER_DESC adapterDesc = {};
  if (SUCCEEDED(device->QueryInterface(__uuidof(IDXGIDevice),
                                       (void **)&dxgiDevice))) {
    if (SUCCEEDED(dxgiDevice->GetAdapter(&adapter))) {
      adapter->GetDesc(&adapterDesc);
      adapter->GetParent(__uuidof(IDXGIFactory2), (void **)&factory);
      // #6075
      dedicatedVideoMemory = adapterDesc.DedicatedVideoMemory;
      if (FAILED(adapter->QueryInterface(__uuidof(IDXGIAdapter3),
                                         (void **)&adapter3)))
        adapter3 = nullptr;
      adapter->Release();
    }
    dxgiDevice->Release();
  }
  if (!factory)
    return Fail("no DXGI 1.2 factory (Windows 8 or later)");
  IDXGIFactory5 *factory5 = nullptr;
  if (SUCCEEDED(factory->QueryInterface(__uuidof(IDXGIFactory5),
                                        (void **)&factory5))) {
    BOOL allow = FALSE;
    if (SUCCEEDED(factory5->CheckFeatureSupport(
            DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allow, sizeof(allow))))
      tearing = allow != FALSE;
    factory5->Release();
  }
  char name[128];
  WideCharToMultiByte(CP_UTF8, 0, adapterDesc.Description, -1, name,
                      sizeof(name), nullptr, nullptr);
  int windowWidth = 0, windowHeight = 0;
  PortWindowGetDrawableSize(&windowWidth, &windowHeight);
  DXGI_SWAP_CHAIN_DESC1 desc = {};
  desc.Width = windowWidth > 0 ? windowWidth : OS_ScreenGetWidth();
  desc.Height = windowHeight > 0 ? windowHeight : OS_ScreenGetHeight();
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  desc.BufferCount = 3;
  desc.Scaling = DXGI_SCALING_STRETCH;
  desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
  // the frame-latency object: the swap waits for a free buffer, and Frame
  // Pacing for each frame on screen (Windows 8.1's, as FLIP_DISCARD's 10)
  swapFlags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT |
              (tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);
  desc.Flags = swapFlags;
  result = factory->CreateSwapChainForHwnd(device, window, &desc, nullptr,
                                           nullptr, &swapChain);
  flipModel = SUCCEEDED(result);
  if (FAILED(result)) {
    // Windows 8's flip model
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.Flags = swapFlags = 0;
    tearing = false;
    result = factory->CreateSwapChainForHwnd(device, window, &desc, nullptr,
                                             nullptr, &swapChain);
  }
  if (FAILED(result))
    return Fail("no swap chain on the window (0x%08lx)", (unsigned long)result);
  // the window layer's: no alt-enter, no DXGI full screen
  factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER |
                                             DXGI_MWA_NO_WINDOW_CHANGES);
  // a frame queued at most, and its object (Frame Pacing's)
  HANDLE waitable = nullptr;
  IDXGISwapChain2 *swapChain2 = nullptr;
  if ((swapFlags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) &&
      SUCCEEDED(swapChain->QueryInterface(__uuidof(IDXGISwapChain2),
                                          (void **)&swapChain2))) {
    swapChain2->SetMaximumFrameLatency(1);
    waitable = swapChain2->GetFrameLatencyWaitableObject();
    swapChain2->Release();
  }
  pacing.Attach(waitable, "Direct3D 11");
#if defined(GTASA_PORT_RESHADE)
  // #6241: ReShade's runtime on the device and the swap chain (its add-ons
  // loaded); off if it can't be, and the game goes on without it
  reshadeActive = PortReShadeD3D11Open(device, context, window);
  if (reshadeActive)
    PortReShadeD3D11Swapchain(swapChain);
  PortRendererSetEffects(reshadeActive);
#endif
  PortLogInfo("renderer: Direct3D 11, %s (feature level %u_%u)\n", name,
              (unsigned)featureLevel >> 12,
              ((unsigned)featureLevel >> 8) & 0xf);
  PortRendererSetDescription(
      "Direct3D 11, %s (feature level %u_%u, %s%s)", name,
      (unsigned)featureLevel >> 12, ((unsigned)featureLevel >> 8) & 0xf,
      desc.SwapEffect == DXGI_SWAP_EFFECT_FLIP_DISCARD ? "flip discard"
                                                       : "flip sequential",
      tearing ? ", tearing" : "");

  if (!geometry.Make(16 << 20,
                     D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_INDEX_BUFFER) ||
      !constants.Make(4 << 20, D3D11_BIND_CONSTANT_BUFFER))
    return Fail("no dynamic buffers");
  nearestSampler = MakeSampler(D3D11_FILTER_MIN_MAG_MIP_POINT);
  linearSampler = MakeSampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR);
  D3D11_RASTERIZER_DESC raster = {};
  raster.FillMode = D3D11_FILL_SOLID;
  raster.CullMode = D3D11_CULL_NONE;
  raster.DepthClipEnable = TRUE;
  device->CreateRasterizerState(&raster, &plainRaster);
  D3D11_BLEND_DESC blend = {};
  blend.RenderTarget[0].SrcBlend = blend.RenderTarget[0].SrcBlendAlpha =
      D3D11_BLEND_ONE;
  blend.RenderTarget[0].DestBlend = blend.RenderTarget[0].DestBlendAlpha =
      D3D11_BLEND_ZERO;
  blend.RenderTarget[0].BlendOp = blend.RenderTarget[0].BlendOpAlpha =
      D3D11_BLEND_OP_ADD;
  blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
  device->CreateBlendState(&blend, &plainBlend);
  D3D11_DEPTH_STENCIL_DESC depth = {};
  depth.DepthFunc = D3D11_COMPARISON_ALWAYS;
  device->CreateDepthStencilState(&depth, &noDepth);
  presentVertex = VertexShader(vk::presentVertex);
  presentPixel = PixelShader(vk::presentPixel);
  if (!presentVertex || !presentPixel)
    return Fail("the swap's shaders aren't in the DXBC table");
  UpdateGammaTable();
  FindSampleCounts();
  PortRendererSetSmoothGradientsSupport(true, "");
  TakeSmoothGradients();
  MakeBackBuffer();
  if (!back.color)
    return Fail("no back buffer of %ux%u", OS_ScreenGetWidth(),
                OS_ScreenGetHeight());
  TexturesInit();
  SizeSwapChain();
  return true;
}

} // namespace

} // namespace d11

// ---- the glue's backend functions (renderer_glue.h) ----

bool PortRendererCreateContext() {
  if (d11::device)
    return true;
  return d11::Open();
}

// the immediate context is the render queue's thread's (and, at the close,
// the main thread's: never both at once)
void PortRendererMakeCurrent(bool) {}
// the camera's copy into a texture is rqTextureFromBackBuffer's, on the GPU
// (RQD3D11Texture.cpp)
bool PortRendererCanBlit() { return true; }

// ---- the device's commands (rq/es2/RQES2Misc.cpp's) ----

void RQ_Command_rqInit(char *&qData) {
  // a desktop GPU's caps, as RQES2Misc.cpp's: 24-bit depth and stencil, RGBA8
  // targets, DXT as BC1-3 (feature level 11_0 has them all)
  RQCaps[RQC_Depth24] = true;
  RQCaps[RQC_PackedDepthStencil] = true;
  RQCaps[RQC_DXT] = true;
  RQCaps[RQC_RenderRGBA8] = true;
  RQCaps[RQC_Aniso] = true;
  RQCaps[RQC_VertexState] = false;
  // perf1 (#6005): instanced draws, a vertex buffer stepped per instance
  // (RQD3D11Buffer.cpp's rqDrawIndexedInstanced)
  RQCaps[RQC_Instancing] = true;
  // as many bones as RQES2Misc.cpp's at its most (128): 384 vectors in the
  // uniforms' block
  RQMaxBones = 128;
}

// #6075: the GPU's memory (RQBackend.h): the local segment's use and budget
// (IDXGIAdapter3::QueryVideoMemoryInfo), the adapter's dedicated memory as
// the total without it. DXGI's own call: nothing waits on the GPU
void PortRendererVideoMemory(unsigned long long *used,
                             unsigned long long *total) {
  *used = 0;
  *total = d11::dedicatedVideoMemory;
  DXGI_QUERY_VIDEO_MEMORY_INFO info = {};
  if (d11::adapter3 && SUCCEEDED(d11::adapter3->QueryVideoMemoryInfo(
                           0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info))) {
    *used = info.CurrentUsage;
    if (info.Budget)
      *total = info.Budget;
  }
}

void RQ_Command_rqShutdown(char *&qData) {
#if defined(GTASA_PORT_RESHADE)
  // #6241: ReShade's runtime, effects and add-ons, while the device is there
  if (d11::reshadeActive) {
    d11::EffectsClose();
    PortReShadeD3D11Close();
    d11::reshadeActive = false;
  }
#endif
  if (d11::context)
    d11::context->Flush();
  for (unsigned i = 0; i < d11::TIMER_FRAMES; i++) { // #6075
    d11::TimerFrame &frame = d11::timerFrames[i];
    ID3D11Query **queries[3 + 2 * d11::TIMER_SHADOW_PASSES] = {
        &frame.disjoint, &frame.begin, &frame.end};
    for (unsigned j = 0; j < 2 * d11::TIMER_SHADOW_PASSES; j++)
      queries[3 + j] = &frame.shadow[j];
    for (ID3D11Query **query : queries)
      if (*query) {
        (*query)->Release();
        *query = nullptr;
      }
    for (ID3D11Query *&query : frame.stageMarks) // stagetimes
      if (query) {
        query->Release();
        query = nullptr;
      }
  }
  d11::stageTried = d11::stageOk = false;
}

// GL's glReadPixels on the selected target: its first row is the bottom one
void RQ_Command_rqReadPixels(char *&qData) {
  unsigned int x = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int y = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int width = RQ_PopFromQueue<unsigned int>(qData);
  unsigned int height = RQ_PopFromQueue<unsigned int>(qData);
  void *dst = RQ_PopFromQueue<void *>(qData);
  if (!d11::currentTarget)
    d11::ResolveBack();
  ID3D11Texture2D *image = d11::currentTarget
                               ? d11::currentTarget->Texture()->texture
                               : d11::BackColor();
  float sx, sy;
  d11::TargetScale(d11::currentTarget, sx, sy);
  if (sx == 1.0f && sy == 1.0f) {
    d11::ReadBack(image, x, y, width, height, dst);
    return;
  }
  // Render Scale's scene (#5816: the camera's photos, RsGrabScreen in
  // CPostEffects::Render): the rectangle at the target's scale, each pixel of
  // the game's taken from the one at its centre
  unsigned imageWidth, imageHeight;
  d11::TargetSize(d11::currentTarget, imageWidth, imageHeight);
  unsigned x0 = (unsigned)(x * sx), y0 = (unsigned)(y * sy);
  unsigned x1 = (unsigned)ceilf((x + width) * sx),
           y1 = (unsigned)ceilf((y + height) * sy);
  x1 = RQMin(x1, imageWidth);
  y1 = RQMin(y1, imageHeight);
  if (x1 <= x0 || y1 <= y0)
    return;
  std::vector<unsigned char> scaled((size_t)(x1 - x0) * (y1 - y0) * 4);
  d11::ReadBack(image, x0, y0, x1 - x0, y1 - y0, D11Data(scaled));
  for (unsigned row = 0; row < height; row++) {
    unsigned sourceRow = (unsigned)((y + row + 0.5f) * sy) - y0;
    if (sourceRow >= y1 - y0)
      sourceRow = y1 - y0 - 1;
    for (unsigned column = 0; column < width; column++) {
      unsigned sourceColumn = (unsigned)((x + column + 0.5f) * sx) - x0;
      if (sourceColumn >= x1 - x0)
        sourceColumn = x1 - x0 - 1;
      memcpy((unsigned char *)dst + ((size_t)row * width + column) * 4,
             D11Data(scaled) +
                 ((size_t)sourceRow * (x1 - x0) + sourceColumn) * 4,
             4);
    }
  }
}

// Render Scale (#5816): the scene drawn at the scale from here (bawines2.cpp's
// PortRenderScaleBeginScene), and filtered into the video mode's back buffer
// at rqSceneEnd
void RQ_Command_rqSceneBegin(char *&qData) {
  float scale = RQ_PopFromQueue<float>(qData);
  d11::SceneBegin(scale);
}

void RQ_Command_rqSceneEnd(char *&qData) { d11::SceneEnd(); }

// F12's screenshot (#5829): the back buffer through the swap's pass, read
void RQ_Command_rqScreenshot(char *&qData) { d11::Screenshot(); }

// defined in rq/RenderQueue.cpp: $GTASA_PORT_RATE's time in the swap
extern unsigned long long rqRateSwap;

void RQ_Command_rqSwapBuffers(char *&qData) {
  unsigned long long start = RQ_Nanoseconds();
  d11::Present();
  rqRateSwap += RQ_Nanoseconds() - start;
}

void OS_ScreenSwapBuffers() { d11::Present(); }

void RQ_Command_rqDebugMarker(char *&qData) {}

// #6075: the performance overlay's GPU mark: Direct3D 11 has no shadow map
// yet, so only its frames are timed
// #6075: the performance overlay's GPU mark, a shadow map caster pass's
// begin or end (#6223)
void RQ_Command_rqGpuMark(char *&qData) {
  const unsigned mark = RQ_PopFromQueue<unsigned int>(qData);
  const int stage = RQStageOfMark(mark); // stagetimes
  if (stage >= 0)
    d11::TimerStageMark((unsigned)stage);
  else
    d11::TimerShadowMark((RQGpuMark)mark);
}

// #6241: ReShade (embedded)'s points (RenderQueue.h, RQD3D11Effects.cpp)
void RQ_Command_rqEffectsDepth(char *&qData) { d11::EffectsDepth(); }
void RQ_Command_rqEffects(char *&qData) { d11::EffectsRun(); }

const char *RQGetVendor() { return "Direct3D 11"; }
const char *RQGetRenderer() { return "Direct3D 11"; }
