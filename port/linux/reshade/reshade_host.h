// Not PC's (#6241): ReShade built into the engine (docs/reshade.md). The
// game's side of it: the calls the renderer's backends and the platform layer
// make into ReShade's runtime and add-on manager, compiled into the game when
// the build has ReShade (GTASA_PORT_RESHADE: Linux x86-64 for now,
// port/linux/reshade/reshade.cmake). It names no ReShade or Vulkan type, so a
// unit that includes it needs neither header: Vulkan's handles are passed as
// void * (a dispatchable one) or uint64_t (the others), and its structures
// through a pointer.
//
// ReShade's runtime is created from the game's own device, not from hooks: the
// backend opens its device with what ReShade needs
// (PortReShadeVulkanDeviceNeeds) and hands it over (PortReShadeVulkanOpen);
// from then on it reports its swapchain, the images add-ons may see and its
// command buffers, calls the effects where the scene ends (before the HUD)
// and the overlay at the present, and sends the add-on events of its render
// queue's work (docs/reshade.md#add-on-events). The platform layer feeds the
// keyboard, the mouse and the text typed, and hides them from the game while
// the overlay takes them.
//
// Nothing of it runs unless sa.ini's [Display] ReShade is 1: with it off,
// PortReShadeWanted is false, nothing is loaded and no call does anything.
#pragma once

#include <stddef.h>
#include <stdint.h>

// the host's functions are the game's to call: visible out of ReShade's
// object, whose own symbols are local (reshade.cmake)
#if !defined(_MSC_VER)
#pragma GCC visibility push(default)
#endif

// ---- the setting ----

// sa.ini's [Display] ReShade (read once: a change takes effect at the next
// start)
bool PortReShadeWanted();
// whether the runtime is up (the setting's on and the device took it)
bool PortReShadeActive();
// whether effects would draw this frame (some technique is on and the runtime
// isn't loading), so the backends leave their copies out when they wouldn't
bool PortReShadeEffectsWanted();

// ---- Vulkan (rq/vulkan's RQVKDevice.cpp and RQVKEffects.cpp) ----

// what ReShade needs of the device, before it's made: the device extensions
// beyond the backend's own (names valid for the program's life) and whether
// the Vulkan 1.2 and 1.3 features it uses are there (timeline semaphores, host
// query reset, private data)
struct PortReShadeVulkanNeeds {
  const char *extensions[8];
  unsigned numExtensions;
  bool timelineSemaphore, hostQueryReset, privateData;
  // the physical device's features ReShade turns on when the device has them
  bool samplerAnisotropy, shaderImageGatherExtended,
      shaderStorageImageReadWithoutFormat, shaderStorageImageWriteWithoutFormat;
};
// instance and physicalDevice are a VkInstance and a VkPhysicalDevice;
// getInstanceProcAddr is vkGetInstanceProcAddr. False if ReShade can't run on
// the device (then nothing more is asked of it)
bool PortReShadeVulkanDeviceNeeds(void *instance, void *physicalDevice,
                                  void *getInstanceProcAddr,
                                  PortReShadeVulkanNeeds *needs);

struct PortReShadeVulkanDevice {
  void *instance;       // VkInstance
  void *physicalDevice; // VkPhysicalDevice
  void *device;         // VkDevice
  void *queue;          // VkQueue: the one the backend draws and presents on
  uint32_t queueFamily;
  uint32_t apiVersion;         // the device's, as the backend asked for it
  void *getInstanceProcAddr;   // PFN_vkGetInstanceProcAddr
  const void *enabledFeatures; // the VkPhysicalDeviceFeatures it was made with
  // the instance's and the device's extensions it was made with
  const char *const *instanceExtensions;
  unsigned numInstanceExtensions;
  const char *const *deviceExtensions;
  unsigned numDeviceExtensions;
  void *window; // the SDL_Window, for the overlay's input
};
// the runtime made on the device: its add-ons loaded, init_device and
// init_command_queue sent. False if it can't be (logged): the game goes on
// without it
bool PortReShadeVulkanOpen(const PortReShadeVulkanDevice &device);
// before the device goes: everything of ReShade's destroyed
void PortReShadeVulkanClose();

// the swapchain made (or made again: its images are new) with that
// VkSwapchainCreateInfoKHR, its images' VkImage handles; the overlay draws on
// them. swapchain 0 when it's destroyed
void PortReShadeVulkanSwapchain(uint64_t swapchain, const void *createInfo,
                                const uint64_t *images, uint32_t numImages);
// before the swapchain is made again: its images leave the runtime (which is
// kept, with its effects) while they're still there
void PortReShadeVulkanSwapchainReset();

// an image of the backend's that add-ons see (the back buffer's colour and
// depth, the render targets), made with that VkImageCreateInfo and bound to
// that VkDeviceMemory (init_resource), or going (createInfo null:
// destroy_resource, before it's destroyed)
void PortReShadeVulkanImage(uint64_t image, const void *createInfo,
                            uint64_t memory, uint64_t offset);
// a view of such an image (init_resource_view), or going (createInfo null)
void PortReShadeVulkanImageView(uint64_t view, const void *createInfo);
// a command buffer of the backend's (init_command_list), or going
// (created false: destroy_command_list)
void PortReShadeVulkanCommandBuffer(void *commandBuffer, bool created);

// the events of the render queue's work on a command buffer (RQVKState.cpp,
// RQVKDevice.cpp): the targets bound for a rendering (their views; depth 0 for
// none), a draw, an indexed draw, and a clear of the bound targets
void PortReShadeVulkanBindTargets(void *commandBuffer, uint32_t numColour,
                                  const uint64_t *colourViews,
                                  uint64_t depthView);
bool PortReShadeVulkanDraw(void *commandBuffer, uint32_t vertices,
                           uint32_t instances, uint32_t firstVertex,
                           uint32_t firstInstance);
bool PortReShadeVulkanDrawIndexed(void *commandBuffer, uint32_t indices,
                                  uint32_t instances, uint32_t firstIndex,
                                  int32_t vertexOffset, uint32_t firstInstance);
void PortReShadeVulkanClearColour(void *commandBuffer, uint64_t view,
                                  const float colour[4]);
void PortReShadeVulkanClearDepth(void *commandBuffer, uint64_t view,
                                 const float *depth, const uint8_t *stencil);

// the effects' own images at the scene's size, made by ReShade's device (again
// when the size or a format changes, after the device is idle): the colour one
// of colourFormat (a VkFormat), COLOR_ATTACHMENT_OPTIMAL as it's given, which
// the effects draw on, and the depth one of depthFormat, one sample,
// SHADER_READ_ONLY_OPTIMAL as it's given, a copy of the scene's depth, and its
// view that the effects sample. False if they can't be made
bool PortReShadeVulkanEffectsImages(uint32_t width, uint32_t height,
                                    uint32_t colourFormat, uint32_t depthFormat,
                                    uint64_t *colourImage, uint64_t *depthImage,
                                    uint64_t *depthView);

// the effects, where the scene ends (RQVKEffects.cpp): recorded into the
// frame's command buffer on colourImage (the scene's colour, the right way up,
// in COLOR_ATTACHMENT_OPTIMAL, and left so), with depthView (a view of the
// scene's depth, sampled, or 0) bound as their DEPTH texture. False if nothing
// was drawn (no runtime yet, or no technique on)
bool PortReShadeVulkanRenderEffects(void *commandBuffer, uint64_t colourImage,
                                    uint64_t depthView);
// the present (RQVKDevice.cpp's Present): after the frame's commands are
// submitted (waitSemaphore signalled when they're done), before
// vkQueuePresentKHR of that image index. The overlay is drawn and submitted
// there; the semaphore the present waits for instead is returned
uint64_t PortReShadeVulkanPresent(uint32_t imageIndex, uint64_t waitSemaphore);

// ---- Direct3D 11 (rq/d3d11's RQD3D11Device.cpp and RQD3D11Effects.cpp,
// the Windows exes) ----

// the runtime on the device (an ID3D11Device) and its immediate context (an
// ID3D11DeviceContext, the one the backend draws with) for the window (an
// HWND): its add-ons loaded, init_device, init_command_queue and
// init_command_list sent. False if it can't be (logged)
bool PortReShadeD3D11Open(void *device, void *context, void *window);
void PortReShadeD3D11Close();
// the swap chain (an IDXGISwapChain) made or resized: the runtime on its
// buffer (made at the first); null when it goes
void PortReShadeD3D11Swapchain(void *swapChain);
// before the swap chain's buffers are resized: the runtime lets them go (its
// effects are kept)
void PortReShadeD3D11SwapchainReset();
// a texture of the backend's that add-ons see (an ID3D11Texture2D: the back
// buffer's colour and depth, the render targets), made (init_resource) or
// going (destroy_resource, before it's released); and a view of one (an
// ID3D11View: init_resource_view, destroy_resource_view)
void PortReShadeD3D11Resource(void *texture, bool created);
void PortReShadeD3D11View(void *view, bool created);
// the render queue's work: the targets bound (ID3D11RenderTargetView, and an
// ID3D11DepthStencilView or null), a draw, an indexed draw (true: an add-on
// left it out), the clears
void PortReShadeD3D11BindTargets(unsigned numColour, void *const *colourViews,
                                 void *depthView);
bool PortReShadeD3D11Draw(uint32_t vertices, uint32_t instances,
                          uint32_t firstVertex, uint32_t firstInstance);
bool PortReShadeD3D11DrawIndexed(uint32_t indices, uint32_t instances,
                                 uint32_t firstIndex, int32_t vertexOffset,
                                 uint32_t firstInstance);
void PortReShadeD3D11ClearColour(void *view, const float colour[4]);
void PortReShadeD3D11ClearDepth(void *view, const float *depth,
                                const uint8_t *stencil);
// the effects' own images at the scene's size, made by ReShade's device
// (again when the size or the format, a DXGI_FORMAT, changes): the colour one
// (an ID3D11Texture2D) with its render target view, which the effects draw on,
// and its shader resource view, and the depth one (R24G8_TYPELESS, one
// sample), a copy of the scene's D24S8 depth, with its shader resource view
// (R24_UNORM_X8_TYPELESS). False if they can't be made
struct PortReShadeD3D11Images {
  void *colour, *colourTarget, *colourView;
  void *depth, *depthView;
};
bool PortReShadeD3D11EffectsImages(uint32_t width, uint32_t height,
                                   uint32_t colourFormat,
                                   PortReShadeD3D11Images *images);
// the effects, where the scene ends (RQD3D11Effects.cpp): drawn on the
// immediate context into the effects' colour image (the scene's, the right way
// up), with depthView (the depth copy's view, or null) as their DEPTH. False
// if nothing was drawn
bool PortReShadeD3D11RenderEffects(void *depthView);
// the present (RQD3D11Device.cpp's Present): after the swap's pass into the
// swap chain's buffer, before IDXGISwapChain::Present: the present event and
// the overlay
void PortReShadeD3D11Present();

// ---- Direct3D 12 (rq/d3d12's RQD3D12Device.cpp and RQD3D12Effects.cpp, the
// Windows exes) ----

// the runtime on the device (an ID3D12Device) and its queue (an
// ID3D12CommandQueue, the one the backend draws and presents on) for the
// window (an HWND): its add-ons loaded, init_device and init_command_queue
// sent. False if it can't be (logged)
bool PortReShadeD3D12Open(void *device, void *queue, void *window);
void PortReShadeD3D12Close();
// the swap chain (an IDXGISwapChain3) made or resized, or null when it goes;
// and before its buffers are resized
void PortReShadeD3D12Swapchain(void *swapChain);
void PortReShadeD3D12SwapchainReset();
// a command list of the backend's (an ID3D12GraphicsCommandList: the frames'),
// made (init_command_list) or going (destroy_command_list)
void PortReShadeD3D12CommandList(void *list, bool created);
// a resource of the backend's that add-ons see (an ID3D12Resource: the back
// buffer's colour and depth, the render targets), made in that
// D3D12_RESOURCE_STATES (init_resource) or going (destroy_resource); and a
// render target or depth view of one at that CPU descriptor handle's ptr
// (init_resource_view, destroy_resource_view)
void PortReShadeD3D12Resource(void *resource, bool created,
                              uint32_t initialState);
void PortReShadeD3D12TargetView(void *resource, uintptr_t descriptor,
                                bool depth, bool created);
// the render queue's work on a command list: the targets bound (CPU descriptor
// handles' ptr; depth 0 for none), the draws (true: an add-on left it out),
// the clears
void PortReShadeD3D12BindTargets(void *list, unsigned numColour,
                                 const uintptr_t *colourViews,
                                 uintptr_t depthView);
bool PortReShadeD3D12Draw(void *list, uint32_t vertices, uint32_t instances,
                          uint32_t firstVertex, uint32_t firstInstance);
bool PortReShadeD3D12DrawIndexed(void *list, uint32_t indices,
                                 uint32_t instances, uint32_t firstIndex,
                                 int32_t vertexOffset, uint32_t firstInstance);
void PortReShadeD3D12ClearColour(void *list, uintptr_t view,
                                 const float colour[4]);
void PortReShadeD3D12ClearDepth(void *list, uintptr_t view, const float *depth,
                                const uint8_t *stencil);
// the effects' own images at the scene's size, made by ReShade's device: the
// colour one (an ID3D12Resource, in D3D12_RESOURCE_STATE_RENDER_TARGET as it's
// given and left) with its render target view's CPU handle, and the depth one
// (R24G8_TYPELESS, one sample, in the shader resource states as it's given and
// left), a copy of the scene's D24S8 depth. False if they can't be made
struct PortReShadeD3D12Images {
  void *colour;
  uintptr_t colourTarget;
  void *depth;
};
bool PortReShadeD3D12EffectsImages(uint32_t width, uint32_t height,
                                   uint32_t colourFormat,
                                   PortReShadeD3D12Images *images);
// the effects, recorded into the frame's command list (an
// ID3D12GraphicsCommandList) on the effects' colour image, with the depth copy
// as their DEPTH when depth is true. False if nothing was drawn
bool PortReShadeD3D12RenderEffects(void *list, bool depth);
// the present (RQD3D12Device.cpp's Present): after the frame's command list is
// executed on the queue, before IDXGISwapChain::Present of the buffer at
// backBufferIndex (in D3D12_RESOURCE_STATE_PRESENT): the present event, and the
// overlay on its own command list, executed on the queue
void PortReShadeD3D12Present(unsigned backBufferIndex);

// ---- input (platform/window_sdl2.cpp; Windows: osw.cpp's MainWndProc) ----

// the overlay's key ([Bindings] RESHADE_OVERLAY: Key: and Key2:, Home by
// default) is this key of the game's (an RsKeyCodes)
bool PortReShadeIsOverlayKey(unsigned gameKey);
// Windows: a message of the game's window (an HWND's message, its WPARAM and
// LPARAM) given to the runtime first, gameKey the key it is as the game names
// it (an RsKeyCodes, or 0 for none): true if the game isn't to see it (the
// overlay's key, or the overlay takes the keyboard or the mouse)
bool PortReShadeWindowMessage(void *window, unsigned message, uintptr_t wParam,
                              intptr_t lParam, unsigned gameKey);

// a key of Windows' virtual-key codes (ReShade's and its add-ons'), down or up
void PortReShadeKey(uint32_t virtualKey, bool down);
// the mouse: its position in the window's coordinates, a button (0 left, 1
// right, 2 middle, 3 and 4 the X buttons), the wheel in notches
void PortReShadeMouseMove(int x, int y);
void PortReShadeMouseButton(int button, bool down);
void PortReShadeMouseWheel(int notches);
// text typed (UTF-8)
void PortReShadeText(const char *text);
// the window's size in its own coordinates (the mouse's), and Caps Lock's state
void PortReShadeWindowState(int width, int height, bool capsLock);
// the focus left the window: every key up
void PortReShadeReleaseKeys();
// the overlay's key ([Bindings] RESHADE_OVERLAY) was pressed: it opens or
// closes
void PortReShadeToggleOverlay();
// while the overlay takes the keyboard or the mouse, the game doesn't see them
// (and the mouse isn't held)
bool PortReShadeBlocksKeyboard();
bool PortReShadeBlocksMouse();

#if !defined(_MSC_VER)
#pragma GCC visibility pop
#endif
