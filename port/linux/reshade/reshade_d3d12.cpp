// Not PC's (#6241): ReShade's runtime on the Direct3D 12 renderer's own device
// (rq/d3d12, the Windows exes), with no hook: what ReShade's d3d12/ and dxgi/
// hooks do when they see an application's D3D12CreateDevice, its command
// queue and lists, its swap chain's creation, resize and present, and its
// resources, views, targets, clears and draws, done here for the objects the
// backend made and reports (reshade_host.h). ReShade's own Direct3D 12 backend
// (d3d12_impl_*.cpp) does the rest: the effects' resources, pipelines and
// descriptor heaps, the overlay on its own command list, the add-ons' API.
//
// Add-on events: init_device, init_command_queue, init_command_list,
// init_swapchain, init_resource and init_resource_view (and their destroy_
// events), present, bind_render_targets_and_depth_stencil,
// clear_render_target_view, clear_depth_stencil_view, draw and draw_indexed
// from the render queue's work; the runtime's own reshade_* events
// (docs/reshade.md#add-on-events).
#include "reshade_host_internal.h"

#include <algorithm>
#include <mutex>
#include <shared_mutex>
#include <vector>

// the device's header first: ReShade's other Direct3D 12 headers need its
// declarations (as its own units include them)
#include <d3d12.h>

#include "d3d12/d3d12_impl_device.hpp"

#include "d3d12/d3d12_impl_command_list.hpp"
#include "d3d12/d3d12_impl_command_queue.hpp"
#include "d3d12/d3d12_impl_swapchain.hpp"
#include "d3d12/d3d12_impl_type_convert.hpp"

#include "addon_manager.hpp"
#include "dll_log.hpp"
#include "runtime.hpp"
#include "runtime_manager.hpp"

#include "../platform/portlog.h"

// runtime_manager.cpp's
extern std::shared_mutex g_runtimes_mutex;
extern std::vector<reshade::runtime *> g_runtimes;

using reshade::d3d12::command_queue_impl;
using reshade::d3d12::device_impl;
using reshade::d3d12::swapchain_impl;
using reshade::d3d12::to_handle;

// the device, as ReShade's D3D12Device is one: what its hooks of
// CreateCommittedResource, CreateRenderTargetView and CreateDepthStencilView
// do (the resources' and the views' records, for the add-ons' queries) done
// for the backend's
class CReShadeD3D12Device : public device_impl {
public:
  using device_impl::device_impl;
  void Register(ID3D12Resource *resource) { register_resource(resource, false); }
  void Unregister(ID3D12Resource *resource) { unregister_resource(resource); }
  void RegisterView(D3D12_CPU_DESCRIPTOR_HANDLE handle, ID3D12Resource *resource,
                    const reshade::api::resource_view_desc &desc) {
    register_resource_view(handle, resource, desc);
  }
};

// a command list of the backend's, as ReShade's D3D12GraphicsCommandList
// wraps one: the descriptor heaps and root signatures it last bound are
// forgotten before ReShade records into it (the backend binds its own between,
// which ReShade doesn't see)
class CReShadeD3D12List : public reshade::d3d12::command_list_impl {
public:
  // the backend's list as it gave it (the twin keeps its newest interface)
  void *m_pList;

  CReShadeD3D12List(device_impl *device, ID3D12GraphicsCommandList *list)
      : command_list_impl(device, list), m_pList(list) {}
  void Forget() {
    _current_root_signature[0] = _current_root_signature[1] = nullptr;
    _current_descriptor_heaps[0] = _current_descriptor_heaps[1] = nullptr;
#if RESHADE_ADDON >= 2
    _previous_descriptor_heaps[0] = _previous_descriptor_heaps[1] = nullptr;
#endif
  }
};

// the Direct3D 12 side's state: the device's, its queue's, the command lists'
// and the swap chain's ReShade twins, and the effects' images
class CReShadeD3D12 {
public:
  static CReShadeD3D12Device *ms_pDevice;
  static command_queue_impl *ms_pQueue;
  static swapchain_impl *ms_pSwapchain;
  static bool ms_bSwapchainLive;
  static std::vector<CReShadeD3D12List *> ms_Lists;
  static reshade::api::resource ms_EffectsColour, ms_EffectsDepth;
  static reshade::api::resource_view ms_EffectsTarget, ms_EffectsTargetSrgb,
      ms_EffectsDepthView;
  static uint32_t ms_nEffectsWidth, ms_nEffectsHeight;
  static DXGI_FORMAT ms_EffectsFormat;

  static void DestroyEffectsImages();
  static CReShadeD3D12List *List(void *list);
};
CReShadeD3D12Device *CReShadeD3D12::ms_pDevice;
command_queue_impl *CReShadeD3D12::ms_pQueue;
swapchain_impl *CReShadeD3D12::ms_pSwapchain;
bool CReShadeD3D12::ms_bSwapchainLive;
std::vector<CReShadeD3D12List *> CReShadeD3D12::ms_Lists;
reshade::api::resource CReShadeD3D12::ms_EffectsColour,
    CReShadeD3D12::ms_EffectsDepth;
reshade::api::resource_view CReShadeD3D12::ms_EffectsTarget,
    CReShadeD3D12::ms_EffectsTargetSrgb, CReShadeD3D12::ms_EffectsDepthView;
uint32_t CReShadeD3D12::ms_nEffectsWidth, CReShadeD3D12::ms_nEffectsHeight;
DXGI_FORMAT CReShadeD3D12::ms_EffectsFormat;

CReShadeD3D12List *CReShadeD3D12::List(void *list) {
  for (CReShadeD3D12List *impl : ms_Lists)
    if (impl->m_pList == list)
      return impl;
  return nullptr;
}

// ---- the device ----

bool PortReShadeD3D12Open(void *device, void *queue, void *window) {
  if (!PortReShadeWanted() || CReShadeD3D12::ms_pDevice)
    return CReShadeD3D12::ms_pDevice != nullptr;
  CReShadeHost::ms_pWindow = window;
  auto *impl = new CReShadeD3D12Device(static_cast<ID3D12Device *>(device));
  CReShadeD3D12::ms_pDevice = impl;
  reshade::load_addons();
  reshade::invoke_addon_event<reshade::addon_event::init_device>(impl);
  auto *queueImpl =
      new command_queue_impl(impl, static_cast<ID3D12CommandQueue *>(queue));
  CReShadeD3D12::ms_pQueue = queueImpl;
  reshade::invoke_addon_event<reshade::addon_event::init_command_queue>(
      queueImpl);
  const size_t numAddons = CReShadeHost::AddonCount();
  PortLogInfo("reshade: ReShade (embedded) on the Direct3D 12 device, %zu "
              "add-on%s loaded\n",
              numAddons, numAddons == 1 ? "" : "s");
  return true;
}

void PortReShadeD3D12Close() {
  CReShadeD3D12Device *impl = CReShadeD3D12::ms_pDevice;
  if (!impl)
    return;
  PortReShadeD3D12Swapchain(nullptr);
  CReShadeD3D12::DestroyEffectsImages();
  while (!CReShadeD3D12::ms_Lists.empty())
    PortReShadeD3D12CommandList(CReShadeD3D12::ms_Lists.back()->m_pList, false);
  reshade::invoke_addon_event<reshade::addon_event::destroy_command_queue>(
      CReShadeD3D12::ms_pQueue);
  delete CReShadeD3D12::ms_pQueue;
  CReShadeD3D12::ms_pQueue = nullptr;
  reshade::invoke_addon_event<reshade::addon_event::destroy_device>(impl);
  reshade::unload_addons();
  delete impl;
  CReShadeD3D12::ms_pDevice = nullptr;
}

void PortReShadeD3D12CommandList(void *list, bool created) {
  device_impl *impl = CReShadeD3D12::ms_pDevice;
  if (!impl || !list)
    return;
  if (created) {
    auto *listImpl = new CReShadeD3D12List(
        impl, static_cast<ID3D12GraphicsCommandList *>(list));
    CReShadeD3D12::ms_Lists.push_back(listImpl);
    reshade::invoke_addon_event<reshade::addon_event::init_command_list>(
        listImpl);
    return;
  }
  CReShadeD3D12List *listImpl = CReShadeD3D12::List(list);
  if (!listImpl)
    return;
  reshade::invoke_addon_event<reshade::addon_event::destroy_command_list>(
      listImpl);
  CReShadeD3D12::ms_Lists.erase(std::find(CReShadeD3D12::ms_Lists.begin(),
                                          CReShadeD3D12::ms_Lists.end(),
                                          listImpl));
  delete listImpl;
}

// ---- the swap chain: the overlay's ----

void PortReShadeD3D12Swapchain(void *swapChain) {
  device_impl *impl = CReShadeD3D12::ms_pDevice;
  if (!impl)
    return;
  PortReShadeD3D12SwapchainReset();
  swapchain_impl *swapchainImpl = CReShadeD3D12::ms_pSwapchain;
  if (!swapChain) {
    if (swapchainImpl) {
      CReShadeHost::ms_pRuntime = nullptr;
      reshade::destroy_effect_runtime(swapchainImpl);
      delete swapchainImpl;
      CReShadeD3D12::ms_pSwapchain = nullptr;
    }
    return;
  }
  // DXGISwapChain's on_init: the runtime made with the swap chain, then (and
  // after each resize) its buffers'
  const bool resize = swapchainImpl != nullptr;
  if (!swapchainImpl) {
    swapchainImpl =
        new swapchain_impl(impl, static_cast<IDXGISwapChain3 *>(swapChain));
    CReShadeD3D12::ms_pSwapchain = swapchainImpl;
    size_t before;
    {
      const std::shared_lock<std::shared_mutex> lock(g_runtimes_mutex);
      before = g_runtimes.size();
    }
    reshade::create_effect_runtime(swapchainImpl, CReShadeD3D12::ms_pQueue);
    const std::shared_lock<std::shared_mutex> lock(g_runtimes_mutex);
    if (g_runtimes.size() > before)
      CReShadeHost::ms_pRuntime = g_runtimes.back();
  }
  const std::unique_lock<std::recursive_mutex> lock(
      CReShadeD3D12::ms_pQueue->_mutex);
  reshade::invoke_addon_event<reshade::addon_event::init_swapchain>(
      swapchainImpl, resize);
  reshade::init_effect_runtime(swapchainImpl);
  CReShadeD3D12::ms_bSwapchainLive = true;
}

void PortReShadeD3D12SwapchainReset() {
  swapchain_impl *swapchainImpl = CReShadeD3D12::ms_pSwapchain;
  if (!swapchainImpl || !CReShadeD3D12::ms_bSwapchainLive)
    return;
  // DXGISwapChain's on_reset: the runtime's views of the buffers go
  const std::unique_lock<std::recursive_mutex> lock(
      CReShadeD3D12::ms_pQueue->_mutex);
  reshade::reset_effect_runtime(swapchainImpl);
  reshade::invoke_addon_event<reshade::addon_event::destroy_swapchain>(
      swapchainImpl, true);
  CReShadeD3D12::ms_bSwapchainLive = false;
}

// ---- the backend's objects ----

void PortReShadeD3D12Resource(void *resource, bool created,
                              uint32_t initialState) {
  CReShadeD3D12Device *impl = CReShadeD3D12::ms_pDevice;
  if (!impl || !resource)
    return;
  auto *handle = static_cast<ID3D12Resource *>(resource);
  if (!created) {
    reshade::invoke_addon_event<reshade::addon_event::destroy_resource>(
        impl, to_handle(handle));
    impl->Unregister(handle);
    return;
  }
  impl->Register(handle);
  reshade::invoke_addon_event<reshade::addon_event::init_resource>(
      impl, reshade::d3d12::convert_resource_desc(handle->GetDesc()), nullptr,
      reshade::d3d12::convert_resource_states_to_usage(
          static_cast<D3D12_RESOURCE_STATES>(initialState)),
      to_handle(handle));
}

void PortReShadeD3D12TargetView(void *resource, uintptr_t descriptor,
                                bool depth, bool created) {
  CReShadeD3D12Device *impl = CReShadeD3D12::ms_pDevice;
  if (!impl || !resource || !descriptor)
    return;
  const D3D12_CPU_DESCRIPTOR_HANDLE handle = {descriptor};
  if (!created) {
    reshade::invoke_addon_event<reshade::addon_event::destroy_resource_view>(
        impl, to_handle(handle));
    return;
  }
  auto *image = static_cast<ID3D12Resource *>(resource);
  // the views the backend makes are the whole resource's (no description)
  const reshade::api::resource_view_desc desc =
      reshade::d3d12::convert_resource_view_desc(image->GetDesc());
  impl->RegisterView(handle, image, desc);
  reshade::invoke_addon_event<reshade::addon_event::init_resource_view>(
      impl, to_handle(image),
      depth ? reshade::api::resource_usage::depth_stencil
            : reshade::api::resource_usage::render_target,
      desc, to_handle(handle));
}

// ---- the render queue's events ----

void PortReShadeD3D12BindTargets(void *list, unsigned numColour,
                                 const uintptr_t *colourViews,
                                 uintptr_t depthView) {
  if (!CReShadeD3D12::ms_pDevice ||
      !reshade::has_addon_event<
          reshade::addon_event::bind_render_targets_and_depth_stencil>())
    return;
  CReShadeD3D12List *listImpl = CReShadeD3D12::List(list);
  if (!listImpl)
    return;
  reshade::api::resource_view views[D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT];
  if (numColour > D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT)
    numColour = D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT;
  for (unsigned i = 0; i < numColour; i++)
    views[i] = {colourViews[i]};
  reshade::invoke_addon_event<
      reshade::addon_event::bind_render_targets_and_depth_stencil>(
      listImpl, numColour, views, reshade::api::resource_view{depthView});
}

bool PortReShadeD3D12Draw(void *list, uint32_t vertices, uint32_t instances,
                          uint32_t firstVertex, uint32_t firstInstance) {
  if (!CReShadeD3D12::ms_pDevice ||
      !reshade::has_addon_event<reshade::addon_event::draw>())
    return false;
  CReShadeD3D12List *listImpl = CReShadeD3D12::List(list);
  return listImpl && reshade::invoke_addon_event<reshade::addon_event::draw>(
                         listImpl, vertices, instances, firstVertex,
                         firstInstance);
}

bool PortReShadeD3D12DrawIndexed(void *list, uint32_t indices,
                                 uint32_t instances, uint32_t firstIndex,
                                 int32_t vertexOffset, uint32_t firstInstance) {
  if (!CReShadeD3D12::ms_pDevice ||
      !reshade::has_addon_event<reshade::addon_event::draw_indexed>())
    return false;
  CReShadeD3D12List *listImpl = CReShadeD3D12::List(list);
  return listImpl &&
         reshade::invoke_addon_event<reshade::addon_event::draw_indexed>(
             listImpl, indices, instances, firstIndex, vertexOffset,
             firstInstance);
}

void PortReShadeD3D12ClearColour(void *list, uintptr_t view,
                                 const float colour[4]) {
  if (!CReShadeD3D12::ms_pDevice ||
      !reshade::has_addon_event<
          reshade::addon_event::clear_render_target_view>())
    return;
  if (CReShadeD3D12List *listImpl = CReShadeD3D12::List(list))
    reshade::invoke_addon_event<reshade::addon_event::clear_render_target_view>(
        listImpl, reshade::api::resource_view{view}, colour, 0, nullptr);
}

void PortReShadeD3D12ClearDepth(void *list, uintptr_t view, const float *depth,
                                const uint8_t *stencil) {
  if (!CReShadeD3D12::ms_pDevice ||
      !reshade::has_addon_event<
          reshade::addon_event::clear_depth_stencil_view>())
    return;
  if (CReShadeD3D12List *listImpl = CReShadeD3D12::List(list))
    reshade::invoke_addon_event<reshade::addon_event::clear_depth_stencil_view>(
        listImpl, reshade::api::resource_view{view}, depth, stencil, 0,
        nullptr);
}

// ---- the effects ----

void CReShadeD3D12::DestroyEffectsImages() {
  if (!ms_EffectsColour.handle && !ms_EffectsDepth.handle)
    return;
  // the frames in flight may still read them
  ms_pQueue->wait_idle();
  if (reshade::runtime *runtime = CReShadeHost::ms_pRuntime)
    runtime->update_texture_bindings("DEPTH", {0}, {0});
  CReShadeHost::ms_nBoundDepth = 0;
  for (reshade::api::resource_view *view :
       {&ms_EffectsTarget, &ms_EffectsTargetSrgb, &ms_EffectsDepthView}) {
    if (view->handle)
      ms_pDevice->destroy_resource_view(*view);
    *view = {0};
  }
  for (reshade::api::resource *resource : {&ms_EffectsColour, &ms_EffectsDepth}) {
    if (resource->handle)
      ms_pDevice->destroy_resource(*resource);
    *resource = {0};
  }
  ms_nEffectsWidth = ms_nEffectsHeight = 0;
}

bool PortReShadeD3D12EffectsImages(uint32_t width, uint32_t height,
                                   uint32_t colourFormat,
                                   PortReShadeD3D12Images *images) {
  device_impl *impl = CReShadeD3D12::ms_pDevice;
  if (!impl)
    return false;
  using reshade::api::format;
  using reshade::api::memory_heap;
  using reshade::api::resource_desc;
  using reshade::api::resource_usage;
  using reshade::api::resource_view_desc;
  const DXGI_FORMAT colour = static_cast<DXGI_FORMAT>(colourFormat);
  if (CReShadeD3D12::ms_EffectsColour.handle &&
      (CReShadeD3D12::ms_nEffectsWidth != width ||
       CReShadeD3D12::ms_nEffectsHeight != height ||
       CReShadeD3D12::ms_EffectsFormat != colour))
    CReShadeD3D12::DestroyEffectsImages();
  if (!CReShadeD3D12::ms_EffectsColour.handle) {
    const format colourBase = reshade::d3d12::convert_format(colour);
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
            &CReShadeD3D12::ms_EffectsColour) ||
        !impl->create_resource_view(
            CReShadeD3D12::ms_EffectsColour, resource_usage::render_target,
            resource_view_desc(
                reshade::api::format_to_default_typed(colourBase, 0)),
            &CReShadeD3D12::ms_EffectsTarget) ||
        !impl->create_resource(
            resource_desc(width, height, 1, 1, format::r24_g8_typeless, 1,
                          memory_heap::default_,
                          resource_usage::depth_stencil |
                              resource_usage::copy_dest |
                              resource_usage::shader_resource),
            nullptr, resource_usage::shader_resource,
            &CReShadeD3D12::ms_EffectsDepth) ||
        !impl->create_resource_view(
            CReShadeD3D12::ms_EffectsDepth, resource_usage::shader_resource,
            resource_view_desc(format::r24_unorm_x8_uint),
            &CReShadeD3D12::ms_EffectsDepthView)) {
      reshade::log::message(reshade::log::level::error,
                            "The effects' images (%ux%u) can't be made.", width,
                            height);
      CReShadeD3D12::DestroyEffectsImages();
      return false;
    }
    if (reshade::api::format_to_default_typed(colourBase, 1) !=
        reshade::api::format_to_default_typed(colourBase, 0))
      impl->create_resource_view(
          CReShadeD3D12::ms_EffectsColour, resource_usage::render_target,
          resource_view_desc(
              reshade::api::format_to_default_typed(colourBase, 1)),
          &CReShadeD3D12::ms_EffectsTargetSrgb);
    impl->set_resource_name(CReShadeD3D12::ms_EffectsColour,
                            "gtasa-pc effects colour");
    impl->set_resource_name(CReShadeD3D12::ms_EffectsDepth,
                            "gtasa-pc effects depth");
    CReShadeD3D12::ms_nEffectsWidth = width;
    CReShadeD3D12::ms_nEffectsHeight = height;
    CReShadeD3D12::ms_EffectsFormat = colour;
  }
  images->colour = reinterpret_cast<void *>(
      static_cast<uintptr_t>(CReShadeD3D12::ms_EffectsColour.handle));
  images->colourTarget =
      static_cast<uintptr_t>(CReShadeD3D12::ms_EffectsTarget.handle);
  images->depth = reinterpret_cast<void *>(
      static_cast<uintptr_t>(CReShadeD3D12::ms_EffectsDepth.handle));
  return true;
}

bool PortReShadeD3D12RenderEffects(void *list, bool depth) {
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  CReShadeD3D12List *listImpl = CReShadeD3D12::List(list);
  if (!runtime || !listImpl || !CReShadeD3D12::ms_EffectsTarget.handle)
    return false;
  // the scene's depth, as the game hands it over (no Generic Depth add-on)
  CReShadeHost::BindDepth(runtime, depth
                                       ? CReShadeD3D12::ms_EffectsDepthView.handle
                                       : 0);
  // ReShade binds its own descriptor heaps and root signatures
  listImpl->Forget();
  runtime->render_effects(listImpl, CReShadeD3D12::ms_EffectsTarget,
                          CReShadeD3D12::ms_EffectsTargetSrgb.handle
                              ? CReShadeD3D12::ms_EffectsTargetSrgb
                              : CReShadeD3D12::ms_EffectsTarget);
  listImpl->Forget();
  CReShadeHost::ms_bEffectsDrawn = true;
  return true;
}

// ---- the present: the overlay's ----

void PortReShadeD3D12Present(unsigned backBufferIndex) {
  swapchain_impl *swapchainImpl = CReShadeD3D12::ms_pSwapchain;
  command_queue_impl *queueImpl = CReShadeD3D12::ms_pQueue;
  if (!swapchainImpl || !queueImpl || !CReShadeD3D12::ms_bSwapchainLive)
    return;
  (void)backBufferIndex; // the swap chain's own (GetCurrentBackBufferIndex)
  // DXGISwapChain's on_present, for Direct3D 12: the queue's lock held while
  // its immediate command list is recorded and flushed
  const std::unique_lock<std::recursive_mutex> lock(queueImpl->_mutex);
  reshade::invoke_addon_event<reshade::addon_event::present>(
      queueImpl, swapchainImpl, nullptr, nullptr, 0, nullptr);
  // a frame with no scene (the menus, a loading screen) gets no effects: the
  // runtime is told they're done, so the present doesn't draw them over the
  // HUD and the menus
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (runtime && !CReShadeHost::ms_bEffectsDrawn)
    runtime->render_effects(queueImpl->get_immediate_command_list(), {0}, {0});
  CReShadeHost::ms_bEffectsDrawn = false;
  reshade::present_effect_runtime(swapchainImpl);
  queueImpl->flush_immediate_command_list();
}
