// PC: Frame Pacing (#5588, docs/linux-port.md#frame-pacing) on the Direct3D
// backends' DXGI swap chains (#6018, #6019), what Vulkan's present wait gives
// (../vulkan/RQVKDevice.cpp's VK_KHR_present_wait and VK_EXT_present_timing).
// Not Android's. Common code (rwmbr.vcxproj), as RQDXBC.h.
//
// Each backend's swap chain is made with
// DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT and a frame latency of 1:
// its waitable object is a semaphore that DXGI releases each time a present
// leaves the swap chain's queue, as the flip model shows it at a refresh. So
// with one frame queued at most, a wait for it right after a present comes
// back when that frame is on screen (Vulkan's vkWaitForPresentKHR of the
// present's id), and a wait before the next frame's swap pass when the frame
// before is (a buffer of the swap chain free to draw into, which the backends
// wait for anyway: #6041). There's one wait a present:
// - a paced swap (renderer_glue.h's PortRendererSwapPaced) at lag 0 waits
//   after its present, at most 100 ms, and the next swap's wait before its
//   pass is then skipped (its buffer is free already);
// - at lag 1 (PortRendererSwapLag) the wait before the pass is the frame
//   before's: it says when that one was seen;
// - a paced swap whose frame limit is the refresh over a whole number (30 at
//   60 Hz, 72 at 144) presents with that many refreshes a frame
//   (IDXGISwapChain::Present's sync interval, 2 to 4), so its frames land
//   evenly on the display's own clock, as Vulkan's timed presents do (timed:
//   the main thread's timer only bounds the limit). Where timed frames miss
//   their slot (four in 64), the next 1024 wait at lag 1, as the glue's lag.
// Three paced waits in a row that don't come back within 100 ms turn the pacing
// off until the next swap chain, as on Vulkan.
#pragma once

namespace dx {

struct FramePacing {
  // the swap chain's waitable object (a HANDLE; none: no pacing, no waits),
  // given again whenever the swap chain is made, and the API's name for the
  // log
  void Attach(void *waitable, const char *api);
  // before the swap's pass draws into the swap chain's buffer: false when no
  // buffer came free within a second (the frame isn't shown then)
  bool BeforePass();
  // the present's sync interval for a swap that waits for the refresh (1, or a
  // timed swap's refreshes a frame), from the swap's flags and frame limit
  // and the refresh of the window's monitor
  unsigned Interval(void *window);
  // after the present (or none: presented false): a paced swap's wait, and
  // its answer to the main thread (PortRendererPresentShown)
  void AfterPresent(bool presented);

private:
  void *waitable = nullptr;
  const char *api = "Direct3D";
  bool held = false;       // the last present's wait came back: a buffer's free
  bool beforeSeen = false; // the wait before the pass came back, and when
  unsigned long long beforeAt = 0;
  bool timed = false; // this swap presents with Interval's refreshes a frame
  unsigned long long timedSlot = 0, timedRefresh = 0; // its slot and refresh
  unsigned long long lastSeenAt = 0; // the last paced frame seen, 0 none
  unsigned timedFrames = 0, timedMisses = 0; // timed frames at lag 0, missed
  unsigned timedHold = 0;                    // timed frames left at lag 1
  unsigned timeouts = 0;
};

} // namespace dx
