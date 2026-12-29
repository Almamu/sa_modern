// PC: Frame Pacing on the Direct3D backends' swap chains (#5588, #6018,
// #6019): RQDXPacing.h says how.
#include "RQDXPacing.h"

#include <windows.h>

#include <math.h>
#include <string.h>

#include "../../../../../platform/platform.h"
#include "../../../../../platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../../../../glue/renderer_glue.h"

// defined in rq/RenderQueue.cpp
unsigned long long RQ_Nanoseconds();

namespace dx {

namespace {

// the refresh of the window's monitor in Hz (0 unknown), read again at most
// once a second (osw.cpp's DisplayRefreshRate)
int MonitorRefresh(HWND window) {
  static int rate;
  static ULONGLONG readAt;
  ULONGLONG now = GetTickCount64();
  if (readAt != 0 && now - readAt < 1000)
    return rate;
  readAt = now;
  rate = 0;
  MONITORINFOEXW monitor;
  monitor.cbSize = sizeof(monitor);
  DEVMODEW mode;
  memset(&mode, 0, sizeof(mode));
  mode.dmSize = sizeof(mode);
  HMONITOR handle = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
  if (handle && GetMonitorInfoW(handle, &monitor) &&
      EnumDisplaySettingsW(monitor.szDevice, ENUM_CURRENT_SETTINGS, &mode) &&
      mode.dmDisplayFrequency > 1)
    rate = (int)mode.dmDisplayFrequency;
  return rate;
}

} // namespace

void FramePacing::Attach(void *handle, const char *name) {
  // a swap chain resized keeps its object, and what the last wait took of it
  if (handle != waitable)
    held = false;
  waitable = handle;
  api = name;
  timeouts = 0;
  PortRendererSetPresentWait(handle != nullptr);
}

bool FramePacing::BeforePass() {
  beforeSeen = false;
  if (!waitable)
    return true;
  if (held) {
    // the last present's wait took this buffer's release already
    held = false;
    return true;
  }
  PortWaitNote("a swap chain buffer (the frame-latency object)");
  DWORD waited = WaitForSingleObjectEx((HANDLE)waitable, 1000, FALSE);
  PortWaitNote(nullptr);
  if (waited != WAIT_OBJECT_0) {
    static bool said;
    if (!said)
      PortLogWarn("renderer: %s: no swap chain buffer came free within a "
                  "second: a frame isn't shown\n",
                  api);
    said = true;
    return false;
  }
  beforeSeen = true;
  beforeAt = RQ_Nanoseconds();
  return true;
}

unsigned FramePacing::Interval(void *window) {
  // a paced swap whose limit is the refresh over a whole number, 2 to 4 (a
  // sync interval's most) within 2% (a refresh a little off 60 Hz, or rounded:
  // 59 for 59.94), as Vulkan's timed presents take it
  timed = false;
  int limit = PortRendererSwapLimit();
  if (!PortRendererSwapPaced() || limit <= 0 || !waitable)
    return 1;
  int refresh = MonitorRefresh((HWND)window);
  if (refresh <= limit)
    return 1;
  double ratio = (double)refresh / limit;
  unsigned slots = (unsigned)floor(ratio + 0.5);
  if (slots < 2 || slots > 4 || fabs(ratio - slots) >= 0.02 * ratio)
    return 1;
  timed = true;
  return slots;
}

void FramePacing::AfterPresent(bool presented) {
  if (!PortRendererSwapPaced())
    return;
  bool seen = false;
  unsigned long long seenAt = 0;
  if (presented && waitable) {
    if (PortRendererSwapLag() > 0 && !timed) {
      // lag 1: the frame before, which the wait before the pass waited for
      seen = beforeSeen;
      seenAt = beforeAt;
    } else {
      PortWaitNote("the frame on screen (the frame-latency object)");
      DWORD waited = WaitForSingleObjectEx((HANDLE)waitable, 100, FALSE);
      PortWaitNote(nullptr);
      seenAt = RQ_Nanoseconds();
      seen = held = waited == WAIT_OBJECT_0;
      if (seen)
        timeouts = 0;
      else if (waited == WAIT_TIMEOUT && ++timeouts == 3) {
        PortRendererSetPresentWait(false);
        PortLogInfo("renderer: %s: no present came back in 100 ms, three in "
                    "a row: frame pacing off until the next swap chain\n",
                    api);
      }
    }
  }
  PortRendererPresentShown(seen, seen && timed, seenAt);
}

} // namespace dx
