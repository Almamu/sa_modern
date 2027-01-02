// Not PC's (#6241): ReShade's OpenGL backend reads <glad/wgl.h> for the WGL and
// GDI names around its device (the default framebuffer's pixel format, size
// and window). On POSIX there's no WGL: this stand-in has GL's glad and those
// names, where an HDC is the port's description of its window's framebuffer
// (ReShadeHostSurface) and an HGLRC the GL context. Only the OpenGL backend's
// units read it.
#pragma once

#include <glad/gl.h>

#include "../../reshade_win32_compat.h"

using HDC = void *;
using HGLRC = void *;

struct PIXELFORMATDESCRIPTOR {
  WORD nSize, nVersion;
  DWORD dwFlags;
  BYTE iPixelType, cColorBits, cRedBits, cRedShift, cGreenBits, cGreenShift,
      cBlueBits, cBlueShift, cAlphaBits, cAlphaShift, cAccumBits, cAccumRedBits,
      cAccumGreenBits, cAccumBlueBits, cAccumAlphaBits, cDepthBits,
      cStencilBits, cAuxBuffers, iLayerType, bReserved;
  DWORD dwLayerMask, dwVisibleMask, dwDamageMask;
};
#define PFD_TYPE_RGBA 0
#define PFD_DOUBLEBUFFER 0x1
#define PFD_STEREO 0x2
#define PFD_DRAW_TO_WINDOW 0x4
#define PFD_SUPPORT_OPENGL 0x20

struct RECT {
  LONG left, top, right, bottom;
};

// what the port says of its window's framebuffer, for the OpenGL backend
struct ReShadeHostSurface {
  void *window;
  unsigned width, height;
  PIXELFORMATDESCRIPTOR format;
  int samples;
};
inline int GetPixelFormat(HDC dc) { return 1; }
inline int DescribePixelFormat(HDC dc, int format, UINT size,
                               PIXELFORMATDESCRIPTOR *descriptor) {
  *descriptor = static_cast<ReShadeHostSurface *>(dc)->format;
  return 1;
}
inline void *WindowFromDC(HDC dc) {
  return dc ? static_cast<ReShadeHostSurface *>(dc)->window : nullptr;
}
// the window's size (reshade_host.cpp)
BOOL GetClientRect(void *window, RECT *rect);
// no WGL_ARB_pixel_format: the framebuffer's samples come from the surface
static constexpr BOOL (*wglGetPixelFormatAttribivARB)(HDC, int, int, UINT,
                                                      const int *,
                                                      int *) = nullptr;
// GL_EXT_memory_object_win32's and GL_EXT_semaphore_win32's tokens, which the
// backend names outside their #if
#ifndef GL_DEVICE_LUID_EXT
#define GL_DEVICE_LUID_EXT 0x9599
#endif
#ifndef GL_D3D12_FENCE_VALUE_EXT
#define GL_D3D12_FENCE_VALUE_EXT 0x9595
#endif
