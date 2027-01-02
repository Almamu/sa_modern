// Not PC's (#6241): ReShade's runtime on the Direct3D 11 renderer's own device
// (rq/d3d11, the Windows exes), with no hook: what ReShade's d3d11/ and dxgi/
// hooks do when they see an application's D3D11CreateDevice, its swap chain's
// creation, resize and present, and its textures, views, targets, clears and
// draws, done here for the device the backend made and the objects it reports
// (reshade_host.h). ReShade's own Direct3D 11 backend (d3d11_impl_*.cpp) does
// the rest: the effects' resources and pipelines, the overlay, the add-ons'
// API.
//
// The device's immediate context is the command queue and the command list
// add-ons see (as ReShade's D3D11DeviceContext is for the immediate one).
// Add-on events: init_device, init_command_queue, init_command_list,
// init_swapchain, init_resource and init_resource_view (and their destroy_
// events), present, bind_render_targets_and_depth_stencil,
// clear_render_target_view, clear_depth_stencil_view, draw and draw_indexed
// from the render queue's work; the runtime's own reshade_* events
// (docs/reshade.md#add-on-events).
#include "reshade_host_internal.h"

#include <shared_mutex>
#include <vector>

// the device's header first: ReShade's other Direct3D 11 headers need its
// declarations (as its own units include them)
#include "d3d11/d3d11_impl_device.hpp"

#include "d3d11/d3d11_impl_device_context.hpp"
#include "d3d11/d3d11_impl_swapchain.hpp"
#include "d3d11/d3d11_impl_type_convert.hpp"

#include "addon_manager.hpp"
#include "dll_log.hpp"
#include "runtime.hpp"
#include "runtime_manager.hpp"

#include "../platform/portlog.h"

// runtime_manager.cpp's
extern std::shared_mutex g_runtimes_mutex;
extern std::vector<reshade::runtime *> g_runtimes;

using reshade::d3d11::device_context_impl;
using reshade::d3d11::device_impl;
using reshade::d3d11::swapchain_impl;
using reshade::d3d11::to_handle;

// the Direct3D 11 side's state: the device's, its immediate context's and the
// swap chain's ReShade twins, and the effects' images
class CReShadeD3D11 {
public:
  static device_impl *ms_pDevice;
  static device_context_impl *ms_pContext;
  static swapchain_impl *ms_pSwapchain;
  // the swap chain's buffer is the runtime's (init_swapchain sent, not yet
  // destroy_swapchain)
  static bool ms_bSwapchainLive;
  static reshade::api::resource ms_EffectsColour, ms_EffectsDepth;
  static reshade::api::resource_view ms_EffectsTarget, ms_EffectsTargetSrgb,
      ms_EffectsView, ms_EffectsDepthView;
  static uint32_t ms_nEffectsWidth, ms_nEffectsHeight;
  static DXGI_FORMAT ms_EffectsFormat;

  static void DestroyEffectsImages();
};
device_impl *CReShadeD3D11::ms_pDevice;
device_context_impl *CReShadeD3D11::ms_pContext;
swapchain_impl *CReShadeD3D11::ms_pSwapchain;
bool CReShadeD3D11::ms_bSwapchainLive;
reshade::api::resource CReShadeD3D11::ms_EffectsColour,
    CReShadeD3D11::ms_EffectsDepth;
reshade::api::resource_view CReShadeD3D11::ms_EffectsTarget,
    CReShadeD3D11::ms_EffectsTargetSrgb, CReShadeD3D11::ms_EffectsView,
    CReShadeD3D11::ms_EffectsDepthView;
uint32_t CReShadeD3D11::ms_nEffectsWidth, CReShadeD3D11::ms_nEffectsHeight;
DXGI_FORMAT CReShadeD3D11::ms_EffectsFormat;

// ---- the device ----

bool PortReShadeD3D11Open(void *device, void *context, void *window) {
  if (!PortReShadeWanted() || CReShadeD3D11::ms_pDevice)
    return CReShadeD3D11::ms_pDevice != nullptr;
  CReShadeHost::ms_pWindow = window;
  auto *impl = new device_impl(static_cast<ID3D11Device *>(device));
  CReShadeD3D11::ms_pDevice = impl;
  reshade::load_addons();
  reshade::invoke_addon_event<reshade::addon_event::init_device>(impl);
  // the immediate context, as D3D11DeviceContext's for it
  auto *contextImpl = new device_context_impl(
      impl, static_cast<ID3D11DeviceContext *>(context));
  CReShadeD3D11::ms_pContext = contextImpl;
  reshade::invoke_addon_event<reshade::addon_event::init_command_list>(
      contextImpl);
  reshade::invoke_addon_event<reshade::addon_event::init_command_queue>(
      contextImpl);
  const size_t numAddons = CReShadeHost::AddonCount();
  PortLogInfo("reshade: ReShade (embedded) on the Direct3D 11 device, %zu "
              "add-on%s loaded\n",
              numAddons, numAddons == 1 ? "" : "s");
  return true;
}

void PortReShadeD3D11Close() {
  device_impl *impl = CReShadeD3D11::ms_pDevice;
  if (!impl)
    return;
  PortReShadeD3D11Swapchain(nullptr);
  CReShadeD3D11::DestroyEffectsImages();
  reshade::invoke_addon_event<reshade::addon_event::destroy_command_queue>(
      CReShadeD3D11::ms_pContext);
  reshade::invoke_addon_event<reshade::addon_event::destroy_command_list>(
      CReShadeD3D11::ms_pContext);
  delete CReShadeD3D11::ms_pContext;
  CReShadeD3D11::ms_pContext = nullptr;
  reshade::invoke_addon_event<reshade::addon_event::destroy_device>(impl);
  reshade::unload_addons();
  delete impl;
  CReShadeD3D11::ms_pDevice = nullptr;
}

// ---- the swap chain: the overlay's ----

void PortReShadeD3D11Swapchain(void *swapChain) {
  device_impl *impl = CReShadeD3D11::ms_pDevice;
  if (!impl)
    return;
  PortReShadeD3D11SwapchainReset();
  swapchain_impl *swapchainImpl = CReShadeD3D11::ms_pSwapchain;
  if (!swapChain) {
    if (swapchainImpl) {
      CReShadeHost::ms_pRuntime = nullptr;
      reshade::destroy_effect_runtime(swapchainImpl);
      delete swapchainImpl;
      CReShadeD3D11::ms_pSwapchain = nullptr;
    }
    return;
  }
  // DXGISwapChain's on_init: the runtime made with the swap chain, then (and
  // after each resize) its buffer's
  const bool resize = swapchainImpl != nullptr;
  if (!swapchainImpl) {
    swapchainImpl =
        new swapchain_impl(impl, static_cast<IDXGISwapChain *>(swapChain));
    CReShadeD3D11::ms_pSwapchain = swapchainImpl;
    size_t before;
    {
      const std::shared_lock<std::shared_mutex> lock(g_runtimes_mutex);
      before = g_runtimes.size();
    }
    reshade::create_effect_runtime(swapchainImpl, CReShadeD3D11::ms_pContext);
    const std::shared_lock<std::shared_mutex> lock(g_runtimes_mutex);
    if (g_runtimes.size() > before)
      CReShadeHost::ms_pRuntime = g_runtimes.back();
  }
  reshade::invoke_addon_event<reshade::addon_event::init_swapchain>(
      swapchainImpl, resize);
  reshade::init_effect_runtime(swapchainImpl);
  CReShadeD3D11::ms_bSwapchainLive = true;
}

void PortReShadeD3D11SwapchainReset() {
  swapchain_impl *swapchainImpl = CReShadeD3D11::ms_pSwapchain;
  if (!swapchainImpl || !CReShadeD3D11::ms_bSwapchainLive)
    return;
  // DXGISwapChain's on_reset: the runtime's views of the buffer go
  reshade::reset_effect_runtime(swapchainImpl);
  reshade::invoke_addon_event<reshade::addon_event::destroy_swapchain>(
      swapchainImpl, true);
  CReShadeD3D11::ms_bSwapchainLive = false;
}

// ---- the backend's objects ----

void PortReShadeD3D11Resource(void *texture, bool created) {
  device_impl *impl = CReShadeD3D11::ms_pDevice;
  if (!impl || !texture)
    return;
  auto *handle = static_cast<ID3D11Texture2D *>(texture);
  if (!created) {
    reshade::invoke_addon_event<reshade::addon_event::destroy_resource>(
        impl, to_handle(handle));
    return;
  }
  D3D11_TEXTURE2D_DESC desc;
  handle->GetDesc(&desc);
  reshade::invoke_addon_event<reshade::addon_event::init_resource>(
      impl, reshade::d3d11::convert_resource_desc(desc), nullptr,
      reshade::api::resource_usage::undefined, to_handle(handle));
}

void PortReShadeD3D11View(void *view, bool created) {
  device_impl *impl = CReShadeD3D11::ms_pDevice;
  if (!impl || !view)
    return;
  auto *handle = static_cast<ID3D11View *>(view);
  if (!created) {
    reshade::invoke_addon_event<reshade::addon_event::destroy_resource_view>(
        impl, to_handle(handle));
    return;
  }
  ID3D11Resource *resource = nullptr;
  handle->GetResource(&resource);
  if (!resource)
    return;
  resource->Release(); // the view keeps it
  reshade::api::resource_usage usage = reshade::api::resource_usage::undefined;
  reshade::api::resource_view_desc desc;
  ID3D11RenderTargetView *target = nullptr;
  ID3D11DepthStencilView *depth = nullptr;
  ID3D11ShaderResourceView *shaderView = nullptr;
  if (SUCCEEDED(handle->QueryInterface(IID_PPV_ARGS(&target)))) {
    D3D11_RENDER_TARGET_VIEW_DESC internal;
    target->GetDesc(&internal);
    target->Release();
    usage = reshade::api::resource_usage::render_target;
    desc = reshade::d3d11::convert_resource_view_desc(internal);
  } else if (SUCCEEDED(handle->QueryInterface(IID_PPV_ARGS(&depth)))) {
    D3D11_DEPTH_STENCIL_VIEW_DESC internal;
    depth->GetDesc(&internal);
    depth->Release();
    usage = reshade::api::resource_usage::depth_stencil;
    desc = reshade::d3d11::convert_resource_view_desc(internal);
  } else if (SUCCEEDED(handle->QueryInterface(IID_PPV_ARGS(&shaderView)))) {
    D3D11_SHADER_RESOURCE_VIEW_DESC internal;
    shaderView->GetDesc(&internal);
    shaderView->Release();
    usage = reshade::api::resource_usage::shader_resource;
    desc = reshade::d3d11::convert_resource_view_desc(resource, internal);
  } else {
    return;
  }
  reshade::invoke_addon_event<reshade::addon_event::init_resource_view>(
      impl, to_handle(resource), usage, desc, to_handle(handle));
}

// ---- the render queue's events ----

void PortReShadeD3D11BindTargets(unsigned numColour, void *const *colourViews,
                                 void *depthView) {
  if (!CReShadeD3D11::ms_pContext ||
      !reshade::has_addon_event<
          reshade::addon_event::bind_render_targets_and_depth_stencil>())
    return;
  reshade::api::resource_view views[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT];
  if (numColour > D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT)
    numColour = D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT;
  for (unsigned i = 0; i < numColour; i++)
    views[i] = to_handle(static_cast<ID3D11View *>(colourViews[i]));
  reshade::invoke_addon_event<
      reshade::addon_event::bind_render_targets_and_depth_stencil>(
      CReShadeD3D11::ms_pContext, numColour, views,
      to_handle(static_cast<ID3D11View *>(depthView)));
}

bool PortReShadeD3D11Draw(uint32_t vertices, uint32_t instances,
                          uint32_t firstVertex, uint32_t firstInstance) {
  return CReShadeD3D11::ms_pContext &&
         reshade::has_addon_event<reshade::addon_event::draw>() &&
         reshade::invoke_addon_event<reshade::addon_event::draw>(
             CReShadeD3D11::ms_pContext, vertices, instances, firstVertex,
             firstInstance);
}

bool PortReShadeD3D11DrawIndexed(uint32_t indices, uint32_t instances,
                                 uint32_t firstIndex, int32_t vertexOffset,
                                 uint32_t firstInstance) {
  return CReShadeD3D11::ms_pContext &&
         reshade::has_addon_event<reshade::addon_event::draw_indexed>() &&
         reshade::invoke_addon_event<reshade::addon_event::draw_indexed>(
             CReShadeD3D11::ms_pContext, indices, instances, firstIndex,
             vertexOffset, firstInstance);
}

void PortReShadeD3D11ClearColour(void *view, const float colour[4]) {
  if (CReShadeD3D11::ms_pContext &&
      reshade::has_addon_event<
          reshade::addon_event::clear_render_target_view>())
    reshade::invoke_addon_event<reshade::addon_event::clear_render_target_view>(
        CReShadeD3D11::ms_pContext, to_handle(static_cast<ID3D11View *>(view)),
        colour, 0, nullptr);
}

void PortReShadeD3D11ClearDepth(void *view, const float *depth,
                                const uint8_t *stencil) {
  if (CReShadeD3D11::ms_pContext &&
      reshade::has_addon_event<
          reshade::addon_event::clear_depth_stencil_view>())
    reshade::invoke_addon_event<reshade::addon_event::clear_depth_stencil_view>(
        CReShadeD3D11::ms_pContext, to_handle(static_cast<ID3D11View *>(view)),
        depth, stencil, 0, nullptr);
}

// ---- the effects ----

void CReShadeD3D11::DestroyEffectsImages() {
  if (!ms_EffectsColour.handle && !ms_EffectsDepth.handle)
    return;
  if (reshade::runtime *runtime = CReShadeHost::ms_pRuntime)
    runtime->update_texture_bindings("DEPTH", {0}, {0});
  CReShadeHost::ms_nBoundDepth = 0;
  for (reshade::api::resource_view *view :
       {&ms_EffectsTarget, &ms_EffectsTargetSrgb, &ms_EffectsView,
        &ms_EffectsDepthView}) {
    if (view->handle)
      ms_pDevice->destroy_resource_view(*view);
    *view = {0};
  }
  for (reshade::api::resource *resource :
       {&ms_EffectsColour, &ms_EffectsDepth}) {
    if (resource->handle)
      ms_pDevice->destroy_resource(*resource);
    *resource = {0};
  }
  ms_nEffectsWidth = ms_nEffectsHeight = 0;
}

bool PortReShadeD3D11EffectsImages(uint32_t width, uint32_t height,
                                   uint32_t colourFormat,
                                   PortReShadeD3D11Images *images) {
  device_impl *impl = CReShadeD3D11::ms_pDevice;
  if (!impl)
    return false;
  using reshade::api::format;
  using reshade::api::memory_heap;
  using reshade::api::resource_desc;
  using reshade::api::resource_usage;
  using reshade::api::resource_view_desc;
  const DXGI_FORMAT colour = static_cast<DXGI_FORMAT>(colourFormat);
  if (CReShadeD3D11::ms_EffectsColour.handle &&
      (CReShadeD3D11::ms_nEffectsWidth != width ||
       CReShadeD3D11::ms_nEffectsHeight != height ||
       CReShadeD3D11::ms_EffectsFormat != colour))
    CReShadeD3D11::DestroyEffectsImages();
  if (!CReShadeD3D11::ms_EffectsColour.handle) {
    const format colourBase = reshade::d3d11::convert_format(colour);
    // typeless, so that its sRGB view can be made too (RGBA8); the depth
    // typeless too, for its shader resource view
    if (!impl->create_resource(
            resource_desc(width, height, 1, 1,
                          reshade::api::format_to_typeless(colourBase), 1,
                          memory_heap::default_,
                          resource_usage::render_target |
                              resource_usage::copy_source |
                              resource_usage::copy_dest |
                              resource_usage::shader_resource),
            nullptr, resource_usage::render_target,
            &CReShadeD3D11::ms_EffectsColour) ||
        !impl->create_resource_view(
            CReShadeD3D11::ms_EffectsColour, resource_usage::render_target,
            resource_view_desc(
                reshade::api::format_to_default_typed(colourBase, 0)),
            &CReShadeD3D11::ms_EffectsTarget) ||
        !impl->create_resource_view(
            CReShadeD3D11::ms_EffectsColour, resource_usage::shader_resource,
            resource_view_desc(
                reshade::api::format_to_default_typed(colourBase, 0)),
            &CReShadeD3D11::ms_EffectsView) ||
        !impl->create_resource(
            resource_desc(width, height, 1, 1, format::r24_g8_typeless, 1,
                          memory_heap::default_,
                          resource_usage::depth_stencil |
                              resource_usage::copy_dest |
                              resource_usage::shader_resource),
            nullptr, resource_usage::shader_resource,
            &CReShadeD3D11::ms_EffectsDepth) ||
        !impl->create_resource_view(
            CReShadeD3D11::ms_EffectsDepth, resource_usage::shader_resource,
            resource_view_desc(format::r24_unorm_x8_uint),
            &CReShadeD3D11::ms_EffectsDepthView)) {
      reshade::log::message(reshade::log::level::error,
                            "The effects' images (%ux%u) can't be made.", width,
                            height);
      CReShadeD3D11::DestroyEffectsImages();
      return false;
    }
    if (reshade::api::format_to_default_typed(colourBase, 1) !=
        reshade::api::format_to_default_typed(colourBase, 0))
      impl->create_resource_view(
          CReShadeD3D11::ms_EffectsColour, resource_usage::render_target,
          resource_view_desc(
              reshade::api::format_to_default_typed(colourBase, 1)),
          &CReShadeD3D11::ms_EffectsTargetSrgb);
    impl->set_resource_name(CReShadeD3D11::ms_EffectsColour,
                            "gtasa-pc effects colour");
    impl->set_resource_name(CReShadeD3D11::ms_EffectsDepth,
                            "gtasa-pc effects depth");
    CReShadeD3D11::ms_nEffectsWidth = width;
    CReShadeD3D11::ms_nEffectsHeight = height;
    CReShadeD3D11::ms_EffectsFormat = colour;
  }
  images->colour = reinterpret_cast<void *>(
      static_cast<uintptr_t>(CReShadeD3D11::ms_EffectsColour.handle));
  images->colourTarget = reinterpret_cast<void *>(
      static_cast<uintptr_t>(CReShadeD3D11::ms_EffectsTarget.handle));
  images->colourView = reinterpret_cast<void *>(
      static_cast<uintptr_t>(CReShadeD3D11::ms_EffectsView.handle));
  images->depth = reinterpret_cast<void *>(
      static_cast<uintptr_t>(CReShadeD3D11::ms_EffectsDepth.handle));
  images->depthView = reinterpret_cast<void *>(
      static_cast<uintptr_t>(CReShadeD3D11::ms_EffectsDepthView.handle));
  return true;
}

bool PortReShadeD3D11RenderEffects(void *depthView) {
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (!runtime || !CReShadeD3D11::ms_EffectsTarget.handle)
    return false;
  // the scene's depth, as the game hands it over (no Generic Depth add-on)
  CReShadeHost::BindDepth(runtime, reinterpret_cast<uintptr_t>(depthView));
  runtime->render_effects(CReShadeD3D11::ms_pContext,
                          CReShadeD3D11::ms_EffectsTarget,
                          CReShadeD3D11::ms_EffectsTargetSrgb.handle
                              ? CReShadeD3D11::ms_EffectsTargetSrgb
                              : CReShadeD3D11::ms_EffectsTarget);
  CReShadeHost::ms_bEffectsDrawn = true;
  return true;
}

// ---- the present: the overlay's ----

void PortReShadeD3D11Present() {
  swapchain_impl *swapchainImpl = CReShadeD3D11::ms_pSwapchain;
  device_context_impl *context = CReShadeD3D11::ms_pContext;
  if (!swapchainImpl || !context || !CReShadeD3D11::ms_bSwapchainLive)
    return;
  // DXGISwapChain's on_present, for Direct3D 11: the immediate context is
  // as if flushed, then the present
  reshade::invoke_addon_event<reshade::addon_event::execute_command_list>(
      context, context);
  reshade::invoke_addon_event<reshade::addon_event::present>(
      context, swapchainImpl, nullptr, nullptr, 0, nullptr);
  // a frame with no scene (the menus, a loading screen) gets no effects: the
  // runtime is told they're done, so the present doesn't draw them over the
  // HUD and the menus
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (runtime && !CReShadeHost::ms_bEffectsDrawn)
    runtime->render_effects(context, {0}, {0});
  CReShadeHost::ms_bEffectsDrawn = false;
  reshade::present_effect_runtime(swapchainImpl);
}
