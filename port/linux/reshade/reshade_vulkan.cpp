// Not PC's (#6241): ReShade's runtime on the Vulkan renderer's own device
// (rq/vulkan), with no layer and no hook: what ReShade's vulkan_hooks_*.cpp
// do when they see an application's vkCreateDevice, vkCreateSwapchainKHR,
// vkCreateImage and vkQueuePresentKHR, done here for the device the backend
// made and the objects it reports (reshade_host.h). ReShade's own Vulkan
// backend (vulkan_impl_*.cpp) does the rest: the effects' resources and
// pipelines, the overlay, the add-ons' API.
//
// Its device's functions are a glad table loaded from the game's loader
// (vkGetInstanceProcAddr), as the layer loads its own, with the extensions
// marked as the device was made with them. Add-on events: init_device,
// init_command_queue, init_swapchain, init_command_list, init_resource and
// init_resource_view (and their destroy_ events), present,
// bind_render_targets_and_depth_stencil, clear_render_target_view,
// clear_depth_stencil_view, draw and draw_indexed from the render queue's work;
// the runtime's own reshade_* events (docs/reshade.md#add-on-events).
#include "reshade_host_internal.h"

#include <algorithm>
#include <cstring>
#include <shared_mutex>
#include <type_traits>
#include <vector>

// the device's header first: ReShade's Vulkan headers need its declarations
// (as its own units include them)
#include "vulkan/vulkan_impl_device.hpp"

#include "vulkan/vulkan_impl_command_list.hpp"
#include "vulkan/vulkan_impl_command_queue.hpp"
#include "vulkan/vulkan_impl_swapchain.hpp"
#include "vulkan/vulkan_impl_type_convert.hpp"

#include "addon_manager.hpp"
#include "dll_log.hpp"
#include "runtime.hpp"
#include "runtime_manager.hpp"

#include "../platform/portlog.h"

// runtime_manager.cpp's and reshade_host.cpp's
extern std::shared_mutex g_runtimes_mutex;
extern HMODULE g_module_handle;
extern std::vector<reshade::runtime *> g_runtimes;

// ReShade's layer deletes its objects' twins as they are (their destructors
// aren't virtual: nothing derives from them), and so does this
#pragma GCC diagnostic ignored "-Wdelete-non-virtual-dtor"

using reshade::vulkan::device_impl;
using reshade::vulkan::object_data;

// the Vulkan side's state: the device's and its objects' ReShade twins
class CReShadeVulkan {
public:
  static device_impl *ms_pDevice;
  static object_data<VK_OBJECT_TYPE_QUEUE> *ms_pQueue;
  static object_data<VK_OBJECT_TYPE_SWAPCHAIN_KHR> *ms_pSwapchain;
  // the effects' images (PortReShadeVulkanEffectsImages) and their views
  static reshade::api::resource ms_EffectsColour, ms_EffectsDepth;
  static reshade::api::resource_view ms_EffectsTarget, ms_EffectsTargetSrgb,
      ms_EffectsDepthView;
  static uint32_t ms_nEffectsWidth, ms_nEffectsHeight;
  static VkFormat ms_EffectsColourFormat, ms_EffectsDepthFormat;
  // the depth view the effects were last given as DEPTH, and whether the
  // runtime was loading at the last frame (its uniforms are new after)
  static uint64_t ms_nBoundDepth;
  static bool ms_bWasLoading;
  // effects were drawn this frame (where the scene ends)
  static bool ms_bEffectsDrawn;

  static void LoadDispatch(const PortReShadeVulkanDevice &device,
                           GladVulkanContext &table);
  static void DestroyEffectsImages();
  static void SetDepthReady(reshade::runtime *runtime, bool ready);
  static reshade::api::command_list *CommandList(void *commandBuffer);

  // a non-dispatchable handle from its 64 bits (a pointer on 64-bit builds, an
  // integer on 32-bit ones) and back
  template <typename T> static T FromBits(uint64_t bits) {
    if constexpr (std::is_pointer_v<T>)
      return reinterpret_cast<T>(static_cast<uintptr_t>(bits));
    else
      return static_cast<T>(bits);
  }
  template <typename T> static uint64_t ToBits(T handle) {
    if constexpr (std::is_pointer_v<T>)
      return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(handle));
    else
      return static_cast<uint64_t>(handle);
  }
};
device_impl *CReShadeVulkan::ms_pDevice;
object_data<VK_OBJECT_TYPE_QUEUE> *CReShadeVulkan::ms_pQueue;
object_data<VK_OBJECT_TYPE_SWAPCHAIN_KHR> *CReShadeVulkan::ms_pSwapchain;
reshade::api::resource CReShadeVulkan::ms_EffectsColour,
    CReShadeVulkan::ms_EffectsDepth;
reshade::api::resource_view CReShadeVulkan::ms_EffectsTarget,
    CReShadeVulkan::ms_EffectsTargetSrgb, CReShadeVulkan::ms_EffectsDepthView;
uint32_t CReShadeVulkan::ms_nEffectsWidth, CReShadeVulkan::ms_nEffectsHeight;
VkFormat CReShadeVulkan::ms_EffectsColourFormat,
    CReShadeVulkan::ms_EffectsDepthFormat;
uint64_t CReShadeVulkan::ms_nBoundDepth;
bool CReShadeVulkan::ms_bWasLoading;
bool CReShadeVulkan::ms_bEffectsDrawn;

// ---- the device ----

bool PortReShadeVulkanDeviceNeeds(void *instance, void *physicalDevice,
                                  void *getInstanceProcAddr,
                                  PortReShadeVulkanNeeds *needs) {
  *needs = {};
  if (!PortReShadeWanted())
    return false;
  const auto gipa =
      reinterpret_cast<PFN_vkGetInstanceProcAddr>(getInstanceProcAddr);
  VkInstance vulkan = static_cast<VkInstance>(instance);
  const auto enumerate =
      reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(
          gipa(vulkan, "vkEnumerateDeviceExtensionProperties"));
  const auto properties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
      gipa(vulkan, "vkGetPhysicalDeviceProperties"));
  const auto features = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures>(
      gipa(vulkan, "vkGetPhysicalDeviceFeatures"));
  if (!enumerate || !properties || !features)
    return false;
  VkPhysicalDevice physical = static_cast<VkPhysicalDevice>(physicalDevice);
  VkPhysicalDeviceProperties deviceProperties;
  properties(physical, &deviceProperties);
  if (deviceProperties.apiVersion < VK_API_VERSION_1_3) {
    PortLogWarn("reshade: the Vulkan device is older than 1.3: ReShade "
                "(embedded) is off\n");
    return false;
  }
  uint32_t count = 0;
  enumerate(physical, nullptr, &count, nullptr);
  std::vector<VkExtensionProperties> extensions(count);
  enumerate(physical, nullptr, &count, extensions.data());
  const auto has = [&extensions](const char *name) {
    return std::any_of(extensions.begin(), extensions.end(),
                       [name](const VkExtensionProperties &extension) {
                         return std::strcmp(extension.extensionName, name) == 0;
                       });
  };
  // the swapchain's images with both a linear and an sRGB view (the layer
  // requires it too)
  if (!has(VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME)) {
    PortLogWarn("reshade: the Vulkan device has no %s: ReShade (embedded) is "
                "off\n",
                VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME);
    return false;
  }
  needs->extensions[needs->numExtensions++] =
      VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME;
  // Vulkan 1.2's and 1.3's, which every such device has
  needs->timelineSemaphore = needs->hostQueryReset = needs->privateData = true;
  VkPhysicalDeviceFeatures supported;
  features(physical, &supported);
  needs->samplerAnisotropy = supported.samplerAnisotropy != VK_FALSE;
  needs->shaderImageGatherExtended =
      supported.shaderImageGatherExtended != VK_FALSE;
  needs->shaderStorageImageReadWithoutFormat =
      supported.shaderStorageImageReadWithoutFormat != VK_FALSE;
  needs->shaderStorageImageWriteWithoutFormat =
      supported.shaderStorageImageWriteWithoutFormat != VK_FALSE;
  return true;
}

// the device's functions, as vulkan_hooks_device.cpp's vkCreateDevice loads
// them (the instance's functions from the instance, the device's from the
// device), and the extensions as the device has them on: glad marks the ones
// the physical device offers, the layer then clears those the application
// didn't turn on
void CReShadeVulkan::LoadDispatch(const PortReShadeVulkanDevice &device,
                                  GladVulkanContext &table) {
  struct Loader {
    PFN_vkGetInstanceProcAddr gipa;
    PFN_vkGetDeviceProcAddr gdpa;
    VkInstance instance;
    VkDevice device;
  } loader;
  loader.gipa =
      reinterpret_cast<PFN_vkGetInstanceProcAddr>(device.getInstanceProcAddr);
  loader.instance = static_cast<VkInstance>(device.instance);
  loader.device = static_cast<VkDevice>(device.device);
  loader.gdpa = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
      loader.gipa(loader.instance, "vkGetDeviceProcAddr"));
  table = {};
  // the device's version is read through this before the rest is loaded (the
  // layer's table has the instance's functions already)
  table.GetPhysicalDeviceProperties =
      reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
          loader.gipa(loader.instance, "vkGetPhysicalDeviceProperties"));
  gladLoadVulkanContextUserPtr(
      &table, static_cast<VkPhysicalDevice>(device.physicalDevice),
      [](void *user, const char *name) -> GLADapiproc {
        const Loader &functions = *static_cast<const Loader *>(user);
        const char *const bare = name + 2; // without "vk"
        if (std::strcmp(bare, "GetInstanceProcAddr") == 0)
          return reinterpret_cast<GLADapiproc>(functions.gipa);
        if (std::strcmp(bare, "GetDeviceProcAddr") == 0)
          return reinterpret_cast<GLADapiproc>(functions.gdpa);
        // the global commands, which the loader gives for no instance
        if (std::strncmp(bare, "EnumerateInstance", 17) == 0 ||
            std::strcmp(bare, "CreateInstance") == 0)
          return reinterpret_cast<GLADapiproc>(functions.gipa(nullptr, name));
        if (std::strncmp(bare, "Enumerate", 9) == 0 ||
            std::strcmp(bare, "CreateInstance") == 0 ||
            std::strcmp(bare, "DestroyInstance") == 0 ||
            std::strcmp(bare, "CreateDevice") == 0 ||
            std::strstr(bare, "DebugUtilsMessenger") != nullptr ||
            std::strcmp(bare, "SubmitDebugUtilsMessageEXT") == 0 ||
            (std::strstr(bare, "Properties") != nullptr &&
             std::strstr(bare, "AccelerationStructures") == nullptr &&
             std::strstr(bare, "Handle") == nullptr) ||
            (std::strstr(bare, "Surface") != nullptr &&
             std::strstr(bare, "DeviceGroupSurface") == nullptr) ||
            std::strstr(bare, "PhysicalDevice") != nullptr)
          return reinterpret_cast<GLADapiproc>(
              functions.gipa(functions.instance, name));
        return reinterpret_cast<GLADapiproc>(
            functions.gdpa(functions.device, name));
      },
      &loader);

  // every extension glad's table has: on only if the device (or the instance)
  // was made with it, or Vulkan 1.3 has it in its core with its features on
  struct Extension {
    const char *name;
    int GladVulkanContext::*flag;
    bool core;
  };
  static const Extension extensions[] = {
#define RESHADE_VK_EXTENSION(prefix, name, core)                               \
  {"VK_" #prefix "_" #name, &GladVulkanContext::prefix##_##name, core}
      RESHADE_VK_EXTENSION(EXT, conservative_rasterization, false),
      RESHADE_VK_EXTENSION(EXT, custom_border_color, false),
      RESHADE_VK_EXTENSION(EXT, debug_utils, false),
      RESHADE_VK_EXTENSION(EXT, descriptor_indexing, false),
      RESHADE_VK_EXTENSION(EXT, extended_dynamic_state, true),
      RESHADE_VK_EXTENSION(EXT, extended_dynamic_state2, false),
      RESHADE_VK_EXTENSION(EXT, extended_dynamic_state3, false),
      RESHADE_VK_EXTENSION(EXT, graphics_pipeline_library, false),
      RESHADE_VK_EXTENSION(EXT, host_query_reset, true),
      RESHADE_VK_EXTENSION(EXT, index_type_uint8, false),
      RESHADE_VK_EXTENSION(EXT, load_store_op_none, false),
      RESHADE_VK_EXTENSION(EXT, mesh_shader, false),
      RESHADE_VK_EXTENSION(EXT, multi_draw, false),
      RESHADE_VK_EXTENSION(EXT, private_data, true),
      RESHADE_VK_EXTENSION(EXT, swapchain_colorspace, false),
      RESHADE_VK_EXTENSION(EXT, tooling_info, true),
      RESHADE_VK_EXTENSION(EXT, transform_feedback, false),
      RESHADE_VK_EXTENSION(KHR, acceleration_structure, false),
      RESHADE_VK_EXTENSION(KHR, bind_memory2, true),
      RESHADE_VK_EXTENSION(KHR, buffer_device_address, false),
      RESHADE_VK_EXTENSION(KHR, copy_commands2, true),
      RESHADE_VK_EXTENSION(KHR, create_renderpass2, true),
      RESHADE_VK_EXTENSION(KHR, dedicated_allocation, true),
      RESHADE_VK_EXTENSION(KHR, deferred_host_operations, false),
      RESHADE_VK_EXTENSION(KHR, depth_stencil_resolve, true),
      RESHADE_VK_EXTENSION(KHR, descriptor_update_template, true),
      RESHADE_VK_EXTENSION(KHR, device_group, true),
      RESHADE_VK_EXTENSION(KHR, display_swapchain, false),
      RESHADE_VK_EXTENSION(KHR, draw_indirect_count, false),
      RESHADE_VK_EXTENSION(KHR, dynamic_rendering, true),
      RESHADE_VK_EXTENSION(KHR, external_memory_capabilities, true),
      RESHADE_VK_EXTENSION(KHR, format_feature_flags2, true),
      RESHADE_VK_EXTENSION(KHR, get_memory_requirements2, true),
      RESHADE_VK_EXTENSION(KHR, get_physical_device_properties2, true),
      RESHADE_VK_EXTENSION(KHR, image_format_list, true),
      RESHADE_VK_EXTENSION(KHR, incremental_present, false),
      RESHADE_VK_EXTENSION(KHR, maintenance10, false),
      RESHADE_VK_EXTENSION(KHR, maintenance4, true),
      RESHADE_VK_EXTENSION(KHR, maintenance5, false),
      RESHADE_VK_EXTENSION(KHR, maintenance9, false),
      RESHADE_VK_EXTENSION(KHR, pipeline_library, false),
      RESHADE_VK_EXTENSION(KHR, present_id, false),
      RESHADE_VK_EXTENSION(KHR, present_wait, false),
      RESHADE_VK_EXTENSION(KHR, push_descriptor, false),
      RESHADE_VK_EXTENSION(KHR, ray_tracing_maintenance1, false),
      RESHADE_VK_EXTENSION(KHR, ray_tracing_pipeline, false),
      RESHADE_VK_EXTENSION(KHR, sampler_mirror_clamp_to_edge, false),
      RESHADE_VK_EXTENSION(KHR, surface, false),
      RESHADE_VK_EXTENSION(KHR, swapchain, false),
      RESHADE_VK_EXTENSION(KHR, swapchain_maintenance1, false),
      RESHADE_VK_EXTENSION(KHR, swapchain_mutable_format, false),
      RESHADE_VK_EXTENSION(KHR, synchronization2, true),
      RESHADE_VK_EXTENSION(KHR, timeline_semaphore, true),
      RESHADE_VK_EXTENSION(NV, present_metering, false),
#undef RESHADE_VK_EXTENSION
  };
  for (const Extension &extension : extensions) {
    bool enabled = extension.core;
    for (unsigned i = 0; i < device.numDeviceExtensions && !enabled; i++)
      enabled = std::strcmp(device.deviceExtensions[i], extension.name) == 0;
    for (unsigned i = 0; i < device.numInstanceExtensions && !enabled; i++)
      enabled = std::strcmp(device.instanceExtensions[i], extension.name) == 0;
    table.*extension.flag = enabled ? 1 : 0;
  }
  // the device is Vulkan 1.3's as the backend asks for it (vkCreateDevice's
  // own aliases for a device below 1.4)
  table.VERSION_1_4 = 0;
  table.CmdPushDescriptorSet = table.CmdPushDescriptorSetKHR;
  table.CmdPushDescriptorSetWithTemplate =
      table.CmdPushDescriptorSetWithTemplateKHR;
}

bool PortReShadeVulkanOpen(const PortReShadeVulkanDevice &device) {
  if (!PortReShadeWanted() || CReShadeVulkan::ms_pDevice)
    return CReShadeVulkan::ms_pDevice != nullptr;
  CReShadeHost::ms_pWindow = device.window;
  GladVulkanContext table;
  CReShadeVulkan::LoadDispatch(device, table);
  if (!table.CreatePrivateDataSlot || !table.QueueSubmit) {
    PortLogWarn("reshade: the Vulkan device's functions didn't load: ReShade "
                "(embedded) is off\n");
    return false;
  }
  const uint32_t apiVersion = std::min(device.apiVersion, VK_API_VERSION_1_3);
  auto *impl = new device_impl(
      static_cast<VkDevice>(device.device),
      static_cast<VkPhysicalDevice>(device.physicalDevice),
      static_cast<VkInstance>(device.instance), table,
      *static_cast<const VkPhysicalDeviceFeatures *>(device.enabledFeatures),
      apiVersion);
  CReShadeVulkan::ms_pDevice = impl;
  reshade::load_addons();
  reshade::invoke_addon_event<reshade::addon_event::init_device>(impl);

  uint32_t numFamilies = 0;
  table.GetPhysicalDeviceQueueFamilyProperties(
      static_cast<VkPhysicalDevice>(device.physicalDevice), &numFamilies,
      nullptr);
  std::vector<VkQueueFamilyProperties> families(numFamilies);
  table.GetPhysicalDeviceQueueFamilyProperties(
      static_cast<VkPhysicalDevice>(device.physicalDevice), &numFamilies,
      families.data());
  VkQueue queue = static_cast<VkQueue>(device.queue);
  auto *queueImpl = new object_data<VK_OBJECT_TYPE_QUEUE>(
      impl, device.queueFamily, families[device.queueFamily], queue);
  impl->register_object<VK_OBJECT_TYPE_QUEUE>(queue, queueImpl);
  reshade::invoke_addon_event<reshade::addon_event::init_command_queue>(
      queueImpl);
  impl->_primary_graphics_queue = queueImpl;
  impl->_primary_graphics_queue_family_index = device.queueFamily;
  CReShadeVulkan::ms_pQueue = queueImpl;
  size_t numAddons = 0;
  for (const reshade::addon_info &info : reshade::addon_loaded_info)
    if (info.handle && info.handle != g_module_handle)
      numAddons++;
  PortLogInfo("reshade: ReShade (embedded) on the Vulkan device, %zu add-on%s "
              "loaded\n",
              numAddons, numAddons == 1 ? "" : "s");
  return true;
}

void PortReShadeVulkanClose() {
  device_impl *impl = CReShadeVulkan::ms_pDevice;
  if (!impl)
    return;
  PortReShadeVulkanSwapchain(0, nullptr, nullptr, 0);
  CReShadeVulkan::DestroyEffectsImages();
  reshade::invoke_addon_event<reshade::addon_event::destroy_command_queue>(
      CReShadeVulkan::ms_pQueue);
  impl->unregister_object<VK_OBJECT_TYPE_QUEUE, false>(
      CReShadeVulkan::ms_pQueue->_orig);
  delete CReShadeVulkan::ms_pQueue;
  CReShadeVulkan::ms_pQueue = nullptr;
  reshade::invoke_addon_event<reshade::addon_event::destroy_device>(impl);
  reshade::unload_addons();
  delete impl;
  CReShadeVulkan::ms_pDevice = nullptr;
}

// ---- the swapchain: the overlay's ----

void PortReShadeVulkanSwapchain(uint64_t swapchain, const void *createInfo,
                                const uint64_t *images, uint32_t numImages) {
  device_impl *impl = CReShadeVulkan::ms_pDevice;
  if (!impl)
    return;
  object_data<VK_OBJECT_TYPE_SWAPCHAIN_KHR> *swapchainImpl =
      CReShadeVulkan::ms_pSwapchain;
  // the old one's images go, if they're still there
  PortReShadeVulkanSwapchainReset();
  if (!swapchain) {
    if (swapchainImpl) {
      CReShadeHost::ms_pRuntime = nullptr;
      reshade::destroy_effect_runtime(swapchainImpl);
      delete swapchainImpl;
      CReShadeVulkan::ms_pSwapchain = nullptr;
    }
    return;
  }
  const VkSwapchainCreateInfoKHR &info =
      *static_cast<const VkSwapchainCreateInfoKHR *>(createInfo);
  const VkSwapchainKHR handle =
      CReShadeVulkan::FromBits<VkSwapchainKHR>(swapchain);
  if (!swapchainImpl) {
    swapchainImpl = new object_data<VK_OBJECT_TYPE_SWAPCHAIN_KHR>(
        impl, handle, info, CReShadeHost::ms_pWindow);
    CReShadeVulkan::ms_pSwapchain = swapchainImpl;
    size_t before;
    {
      const std::shared_lock<std::shared_mutex> lock(g_runtimes_mutex);
      before = g_runtimes.size();
    }
    reshade::create_effect_runtime(swapchainImpl,
                                   impl->_primary_graphics_queue);
    const std::shared_lock<std::shared_mutex> lock(g_runtimes_mutex);
    if (g_runtimes.size() > before)
      CReShadeHost::ms_pRuntime = g_runtimes.back();
  } else {
    swapchainImpl->_orig = handle;
    swapchainImpl->_create_info = info;
    swapchainImpl->_create_info.pNext = nullptr;
    swapchainImpl->_create_info.pQueueFamilyIndices = nullptr;
    swapchainImpl->_create_info.oldSwapchain = VK_NULL_HANDLE;
  }
  impl->register_object<VK_OBJECT_TYPE_SWAPCHAIN_KHR>(handle, swapchainImpl);
  swapchainImpl->_back_buffers.assign(numImages, VK_NULL_HANDLE);
  for (uint32_t i = 0; i < numImages; i++) {
    VkImage image = CReShadeVulkan::FromBits<VkImage>(images[i]);
    swapchainImpl->_back_buffers[i] = image;
    object_data<VK_OBJECT_TYPE_IMAGE> &data =
        *impl->register_object<VK_OBJECT_TYPE_IMAGE>(image);
    data.create_info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    data.create_info.imageType = VK_IMAGE_TYPE_2D;
    data.create_info.format = info.imageFormat;
    data.create_info.extent = {info.imageExtent.width, info.imageExtent.height,
                               1};
    data.create_info.mipLevels = 1;
    data.create_info.arrayLayers = info.imageArrayLayers;
    data.create_info.samples = VK_SAMPLE_COUNT_1_BIT;
    data.create_info.usage = info.imageUsage;
    data.create_info.sharingMode = info.imageSharingMode;
    data.create_info.initialLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    if (info.flags & VK_SWAPCHAIN_CREATE_MUTABLE_FORMAT_BIT_KHR)
      data.create_info.flags |= VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT |
                                VK_IMAGE_CREATE_EXTENDED_USAGE_BIT;
  }
  reshade::invoke_addon_event<reshade::addon_event::init_swapchain>(
      swapchainImpl, false);
  reshade::init_effect_runtime(swapchainImpl);
}

void PortReShadeVulkanSwapchainReset() {
  device_impl *impl = CReShadeVulkan::ms_pDevice;
  object_data<VK_OBJECT_TYPE_SWAPCHAIN_KHR> *swapchainImpl =
      CReShadeVulkan::ms_pSwapchain;
  if (!impl || !swapchainImpl || swapchainImpl->_back_buffers.empty())
    return;
  // vkCreateSwapchainKHR's and vkDestroySwapchainKHR's hooks: the runtime's
  // views of the images go, then the images
  reshade::reset_effect_runtime(swapchainImpl);
  reshade::invoke_addon_event<reshade::addon_event::destroy_swapchain>(
      swapchainImpl, false);
  for (const VkImage image : swapchainImpl->_back_buffers)
    impl->unregister_object<VK_OBJECT_TYPE_IMAGE>(image);
  swapchainImpl->_back_buffers.clear();
  impl->unregister_object<VK_OBJECT_TYPE_SWAPCHAIN_KHR, false>(
      swapchainImpl->_orig);
}

// ---- the backend's objects ----

void PortReShadeVulkanImage(uint64_t image, const void *createInfo,
                            uint64_t memory, uint64_t offset) {
  device_impl *impl = CReShadeVulkan::ms_pDevice;
  if (!impl || !image)
    return;
  const VkImage handle = CReShadeVulkan::FromBits<VkImage>(image);
  const reshade::api::resource resource = {image};
  if (!createInfo) {
    if (impl->get_private_data_for_object<VK_OBJECT_TYPE_IMAGE, true>(handle)) {
      reshade::invoke_addon_event<reshade::addon_event::destroy_resource>(
          impl, resource);
      impl->unregister_object<VK_OBJECT_TYPE_IMAGE>(handle);
    }
    return;
  }
  object_data<VK_OBJECT_TYPE_IMAGE> &data =
      *impl->register_object<VK_OBJECT_TYPE_IMAGE>(handle);
  data.create_info = *static_cast<const VkImageCreateInfo *>(createInfo);
  data.create_info.pNext = nullptr;
  data.memory = CReShadeVulkan::FromBits<VkDeviceMemory>(memory);
  data.memory_offset = offset;
  reshade::invoke_addon_event<reshade::addon_event::init_resource>(
      impl, reshade::vulkan::convert_resource_desc(data.create_info), nullptr,
      reshade::api::resource_usage::undefined, resource);
}

void PortReShadeVulkanImageView(uint64_t view, const void *createInfo) {
  device_impl *impl = CReShadeVulkan::ms_pDevice;
  if (!impl || !view)
    return;
  const VkImageView handle = CReShadeVulkan::FromBits<VkImageView>(view);
  const reshade::api::resource_view resourceView = {view};
  if (!createInfo) {
    if (impl->get_private_data_for_object<VK_OBJECT_TYPE_IMAGE_VIEW, true>(
            handle)) {
      reshade::invoke_addon_event<reshade::addon_event::destroy_resource_view>(
          impl, resourceView);
      impl->unregister_object<VK_OBJECT_TYPE_IMAGE_VIEW>(handle);
    }
    return;
  }
  const VkImageViewCreateInfo &info =
      *static_cast<const VkImageViewCreateInfo *>(createInfo);
  const auto *image =
      impl->get_private_data_for_object<VK_OBJECT_TYPE_IMAGE, true>(info.image);
  if (!image)
    return; // not an image add-ons see
  object_data<VK_OBJECT_TYPE_IMAGE_VIEW> &data =
      *impl->register_object<VK_OBJECT_TYPE_IMAGE_VIEW>(handle);
  data.create_info = info;
  data.create_info.pNext = nullptr;
  data.image_extent = image->create_info.extent;
  // the view's use, as its image has it
  reshade::api::resource_usage usage = reshade::api::resource_usage::undefined;
  if (image->create_info.usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)
    usage = reshade::api::resource_usage::depth_stencil;
  else if (image->create_info.usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)
    usage = reshade::api::resource_usage::render_target;
  else if (image->create_info.usage & VK_IMAGE_USAGE_SAMPLED_BIT)
    usage = reshade::api::resource_usage::shader_resource;
  reshade::invoke_addon_event<reshade::addon_event::init_resource_view>(
      impl, reshade::api::resource{CReShadeVulkan::ToBits(info.image)}, usage,
      reshade::vulkan::convert_resource_view_desc(data.create_info),
      resourceView);
}

void PortReShadeVulkanCommandBuffer(void *commandBuffer, bool created) {
  device_impl *impl = CReShadeVulkan::ms_pDevice;
  if (!impl || !commandBuffer)
    return;
  VkCommandBuffer handle = static_cast<VkCommandBuffer>(commandBuffer);
  if (created) {
    auto *list = new object_data<VK_OBJECT_TYPE_COMMAND_BUFFER>(impl, handle);
    impl->register_object<VK_OBJECT_TYPE_COMMAND_BUFFER>(handle, list);
    reshade::invoke_addon_event<reshade::addon_event::init_command_list>(list);
    return;
  }
  auto *list =
      impl->get_private_data_for_object<VK_OBJECT_TYPE_COMMAND_BUFFER, true>(
          handle);
  if (!list)
    return;
  reshade::invoke_addon_event<reshade::addon_event::destroy_command_list>(list);
  impl->unregister_object<VK_OBJECT_TYPE_COMMAND_BUFFER, false>(handle);
  delete list;
}

reshade::api::command_list *CReShadeVulkan::CommandList(void *commandBuffer) {
  return ms_pDevice
      ->get_private_data_for_object<VK_OBJECT_TYPE_COMMAND_BUFFER, true>(
          static_cast<VkCommandBuffer>(commandBuffer));
}

// ---- the render queue's events ----

void PortReShadeVulkanBindTargets(void *commandBuffer, uint32_t numColour,
                                  const uint64_t *colourViews,
                                  uint64_t depthView) {
  if (!CReShadeVulkan::ms_pDevice ||
      !reshade::has_addon_event<
          reshade::addon_event::bind_render_targets_and_depth_stencil>())
    return;
  reshade::api::command_list *list = CReShadeVulkan::CommandList(commandBuffer);
  if (!list)
    return;
  reshade::api::resource_view views[8];
  numColour = std::min(numColour, 8u);
  for (uint32_t i = 0; i < numColour; i++)
    views[i] = {colourViews[i]};
  reshade::invoke_addon_event<
      reshade::addon_event::bind_render_targets_and_depth_stencil>(
      list, numColour, views, reshade::api::resource_view{depthView});
}

bool PortReShadeVulkanDraw(void *commandBuffer, uint32_t vertices,
                           uint32_t instances, uint32_t firstVertex,
                           uint32_t firstInstance) {
  if (!CReShadeVulkan::ms_pDevice ||
      !reshade::has_addon_event<reshade::addon_event::draw>())
    return false;
  reshade::api::command_list *list = CReShadeVulkan::CommandList(commandBuffer);
  return list && reshade::invoke_addon_event<reshade::addon_event::draw>(
                     list, vertices, instances, firstVertex, firstInstance);
}

bool PortReShadeVulkanDrawIndexed(void *commandBuffer, uint32_t indices,
                                  uint32_t instances, uint32_t firstIndex,
                                  int32_t vertexOffset,
                                  uint32_t firstInstance) {
  if (!CReShadeVulkan::ms_pDevice ||
      !reshade::has_addon_event<reshade::addon_event::draw_indexed>())
    return false;
  reshade::api::command_list *list = CReShadeVulkan::CommandList(commandBuffer);
  return list &&
         reshade::invoke_addon_event<reshade::addon_event::draw_indexed>(
             list, indices, instances, firstIndex, vertexOffset, firstInstance);
}

void PortReShadeVulkanClearColour(void *commandBuffer, uint64_t view,
                                  const float colour[4]) {
  if (!CReShadeVulkan::ms_pDevice ||
      !reshade::has_addon_event<
          reshade::addon_event::clear_render_target_view>())
    return;
  if (reshade::api::command_list *list =
          CReShadeVulkan::CommandList(commandBuffer))
    reshade::invoke_addon_event<reshade::addon_event::clear_render_target_view>(
        list, reshade::api::resource_view{view}, colour, 0, nullptr);
}

void PortReShadeVulkanClearDepth(void *commandBuffer, uint64_t view,
                                 const float *depth, const uint8_t *stencil) {
  if (!CReShadeVulkan::ms_pDevice ||
      !reshade::has_addon_event<
          reshade::addon_event::clear_depth_stencil_view>())
    return;
  if (reshade::api::command_list *list =
          CReShadeVulkan::CommandList(commandBuffer))
    reshade::invoke_addon_event<reshade::addon_event::clear_depth_stencil_view>(
        list, reshade::api::resource_view{view}, depth, stencil, 0, nullptr);
}

// ---- the effects ----

void CReShadeVulkan::DestroyEffectsImages() {
  if (!ms_EffectsColour.handle && !ms_EffectsDepth.handle)
    return;
  // the frames in flight may still read them
  ms_pQueue->wait_idle();
  if (reshade::runtime *runtime = CReShadeHost::ms_pRuntime)
    runtime->update_texture_bindings("DEPTH", {0}, {0});
  ms_nBoundDepth = 0;
  ms_pDevice->destroy_resource_view(ms_EffectsTarget);
  ms_pDevice->destroy_resource_view(ms_EffectsTargetSrgb);
  ms_pDevice->destroy_resource_view(ms_EffectsDepthView);
  ms_pDevice->destroy_resource(ms_EffectsColour);
  ms_pDevice->destroy_resource(ms_EffectsDepth);
  ms_EffectsTarget = ms_EffectsTargetSrgb = ms_EffectsDepthView = {0};
  ms_EffectsColour = ms_EffectsDepth = {0};
  ms_nEffectsWidth = ms_nEffectsHeight = 0;
}

bool PortReShadeVulkanEffectsImages(uint32_t width, uint32_t height,
                                    uint32_t colourFormat, uint32_t depthFormat,
                                    uint64_t *colourImage, uint64_t *depthImage,
                                    uint64_t *depthView) {
  device_impl *impl = CReShadeVulkan::ms_pDevice;
  if (!impl)
    return false;
  using reshade::api::format;
  using reshade::api::memory_heap;
  using reshade::api::resource_desc;
  using reshade::api::resource_usage;
  using reshade::api::resource_view_desc;
  const VkFormat colour = static_cast<VkFormat>(colourFormat);
  const VkFormat depth = static_cast<VkFormat>(depthFormat);
  if (CReShadeVulkan::ms_EffectsColour.handle &&
      (CReShadeVulkan::ms_nEffectsWidth != width ||
       CReShadeVulkan::ms_nEffectsHeight != height ||
       CReShadeVulkan::ms_EffectsColourFormat != colour ||
       CReShadeVulkan::ms_EffectsDepthFormat != depth))
    CReShadeVulkan::DestroyEffectsImages();
  if (!CReShadeVulkan::ms_EffectsColour.handle) {
    const format colourBase = reshade::vulkan::convert_format(colour);
    const format depthBase = reshade::vulkan::convert_format(depth);
    // typeless, so that its sRGB view can be made too (RGBA8)
    if (!impl->create_resource(
            resource_desc(width, height, 1, 1,
                          reshade::api::format_to_typeless(colourBase), 1,
                          memory_heap::default_,
                          resource_usage::render_target |
                              resource_usage::copy_source |
                              resource_usage::copy_dest |
                              resource_usage::shader_resource),
            nullptr, resource_usage::render_target,
            &CReShadeVulkan::ms_EffectsColour) ||
        !impl->create_resource_view(
            CReShadeVulkan::ms_EffectsColour, resource_usage::render_target,
            resource_view_desc(
                reshade::api::format_to_default_typed(colourBase, 0)),
            &CReShadeVulkan::ms_EffectsTarget) ||
        !impl->create_resource(
            resource_desc(
                width, height, 1, 1, depthBase, 1, memory_heap::default_,
                resource_usage::depth_stencil | resource_usage::copy_dest |
                    resource_usage::shader_resource),
            nullptr, resource_usage::shader_resource,
            &CReShadeVulkan::ms_EffectsDepth) ||
        !impl->create_resource_view(CReShadeVulkan::ms_EffectsDepth,
                                    resource_usage::shader_resource,
                                    resource_view_desc(depthBase),
                                    &CReShadeVulkan::ms_EffectsDepthView)) {
      reshade::log::message(reshade::log::level::error,
                            "The effects' images (%ux%u) can't be made.", width,
                            height);
      CReShadeVulkan::DestroyEffectsImages();
      return false;
    }
    if (reshade::api::format_to_default_typed(colourBase, 1) !=
        reshade::api::format_to_default_typed(colourBase, 0))
      impl->create_resource_view(
          CReShadeVulkan::ms_EffectsColour, resource_usage::render_target,
          resource_view_desc(
              reshade::api::format_to_default_typed(colourBase, 1)),
          &CReShadeVulkan::ms_EffectsTargetSrgb);
    impl->set_resource_name(CReShadeVulkan::ms_EffectsColour,
                            "gtasa-pc effects colour");
    impl->set_resource_name(CReShadeVulkan::ms_EffectsDepth,
                            "gtasa-pc effects depth");
    // their first layouts, before the frame's commands use them
    CReShadeVulkan::ms_pQueue->flush_immediate_command_list();
    CReShadeVulkan::ms_nEffectsWidth = width;
    CReShadeVulkan::ms_nEffectsHeight = height;
    CReShadeVulkan::ms_EffectsColourFormat = colour;
    CReShadeVulkan::ms_EffectsDepthFormat = depth;
  }
  *colourImage = CReShadeVulkan::ms_EffectsColour.handle;
  *depthImage = CReShadeVulkan::ms_EffectsDepth.handle;
  *depthView = CReShadeVulkan::ms_EffectsDepthView.handle;
  return true;
}

// bufready_depth's uniforms (the effects that ask whether there's a depth
// buffer, as the Generic Depth add-on sets them)
void CReShadeVulkan::SetDepthReady(reshade::runtime *runtime, bool ready) {
  runtime->enumerate_uniform_variables(
      nullptr,
      [](reshade::api::effect_runtime *effects,
         reshade::api::effect_uniform_variable variable, void *user) {
        char source[32] = "";
        size_t size = sizeof(source);
        if (effects->get_annotation_string_from_uniform_variable(
                variable, "source", source, &size) &&
            std::strcmp(source, "bufready_depth") == 0)
          effects->set_uniform_value_bool(variable, *static_cast<bool *>(user));
      },
      &ready);
}

bool PortReShadeVulkanEffectsWanted() {
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (!runtime || runtime->is_loading() || !runtime->get_effects_state())
    return false;
  bool any = false;
  runtime->enumerate_techniques(
      nullptr,
      [](reshade::api::effect_runtime *effects,
         reshade::api::effect_technique technique, void *user) {
        if (effects->get_technique_state(technique))
          *static_cast<bool *>(user) = true;
      },
      &any);
  return any;
}

bool PortReShadeVulkanRenderEffects(void *commandBuffer, uint64_t colourImage,
                                    uint64_t depthView) {
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (!runtime || colourImage != CReShadeVulkan::ms_EffectsColour.handle)
    return false;
  reshade::api::command_list *list = CReShadeVulkan::CommandList(commandBuffer);
  if (!list)
    return false;
  // the scene's depth, as the game hands it over (no Generic Depth add-on)
  const bool loading = runtime->is_loading();
  if (depthView != CReShadeVulkan::ms_nBoundDepth ||
      (CReShadeVulkan::ms_bWasLoading && !loading)) {
    runtime->update_texture_bindings("DEPTH", {depthView}, {depthView});
    CReShadeVulkan::SetDepthReady(runtime, depthView != 0);
    CReShadeVulkan::ms_nBoundDepth = depthView;
  }
  CReShadeVulkan::ms_bWasLoading = loading;
  runtime->render_effects(list, CReShadeVulkan::ms_EffectsTarget,
                          CReShadeVulkan::ms_EffectsTargetSrgb.handle
                              ? CReShadeVulkan::ms_EffectsTargetSrgb
                              : CReShadeVulkan::ms_EffectsTarget);
  CReShadeVulkan::ms_bEffectsDrawn = true;
  return true;
}

// ---- the present: the overlay's ----

uint64_t PortReShadeVulkanPresent(uint32_t imageIndex, uint64_t waitSemaphore) {
  object_data<VK_OBJECT_TYPE_SWAPCHAIN_KHR> *swapchainImpl =
      CReShadeVulkan::ms_pSwapchain;
  object_data<VK_OBJECT_TYPE_QUEUE> *queueImpl = CReShadeVulkan::ms_pQueue;
  if (!swapchainImpl || !queueImpl)
    return waitSemaphore;
  const std::unique_lock<std::recursive_mutex> lock(queueImpl->_mutex);
  swapchainImpl->_swap_index = imageIndex;
  reshade::invoke_addon_event<reshade::addon_event::present>(
      queueImpl, swapchainImpl, nullptr, nullptr, 0, nullptr);
  // a frame with no scene (the menus, a loading screen) gets no effects: the
  // runtime is told they're done, so the present doesn't draw them over the
  // HUD and the menus
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (runtime && !CReShadeVulkan::ms_bEffectsDrawn)
    runtime->render_effects(queueImpl->get_immediate_command_list(), {0}, {0});
  CReShadeVulkan::ms_bEffectsDrawn = false;
  reshade::present_effect_runtime(swapchainImpl);
  // the overlay's commands, after the frame's (vkQueuePresentKHR's hook)
  VkSemaphore wait = CReShadeVulkan::FromBits<VkSemaphore>(waitSemaphore);
  VkPipelineStageFlags stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  VkSubmitInfo submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.waitSemaphoreCount = wait ? 1 : 0;
  submit.pWaitSemaphores = &wait;
  submit.pWaitDstStageMask = &stage;
  queueImpl->flush_immediate_command_list(&submit);
  return submit.waitSemaphoreCount
             ? CReShadeVulkan::ToBits(submit.pWaitSemaphores[0])
             : 0;
}
