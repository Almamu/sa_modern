/* The Linux port's stand-in for <objbase.h> (see windows.h): COM's IUnknown,
   which the audio device's and the movie player's stand-ins implement
   (audio/dsound_openal.cpp, movie/dshow_ffmpeg.cpp), with the constants their
   methods return. CAEDataStream's IStream, PC's for the DirectShow and Windows
   Media decoders, went with #6143. */
#ifndef GTASA_LINUX_OBJBASE_H
#define GTASA_LINUX_OBJBASE_H
#include "windows.h"

#define E_NOTIMPL ((HRESULT)0x80004001L)
#define E_NOINTERFACE ((HRESULT)0x80004002L)
#define E_FAIL ((HRESULT)0x80004005L)
#define E_INVALIDARG ((HRESULT)0x80070057L)

#ifdef __cplusplus
extern "C" const IID IID_IUnknown;
/* COM's start-up, which the audio device units call before DirectSound
 * (platform/win32.cpp: nothing to start) */
extern "C" HRESULT WINAPI CoInitialize(LPVOID reserved);
extern "C" void WINAPI CoUninitialize(void);
static inline bool operator==(const GUID &a, const GUID &b) {
  return memcmp(&a, &b, sizeof(GUID)) == 0;
}
static inline bool operator!=(const GUID &a, const GUID &b) {
  return !(a == b);
}
static inline int IsEqualGUID(const GUID &a, const GUID &b) { return a == b; }
#define IsEqualIID IsEqualGUID

struct IUnknown {
  virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid,
                                                   void **object) = 0;
  virtual ULONG STDMETHODCALLTYPE AddRef() = 0;
  virtual ULONG STDMETHODCALLTYPE Release() = 0;
};
#endif
#endif
