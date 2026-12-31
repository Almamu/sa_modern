// What's left of Win32 in the ports (include/windows.h, objbase.h): the few
// calls of PC's own code that the ports compile as it is, the DirectSound
// device units' CoInitialize (audio/dsound_openal.cpp stands for DirectSound)
// and osw.cpp's movie player, which osw_linux.cpp keeps (movie/dshow_ffmpeg.cpp
// stands for DirectShow). Everything else the game asks of the system goes
// through skeleton/platform.h's ps... functions (#6143): ps_files.cpp,
// ps_threads.cpp and osw_linux.cpp. Nothing here is a window, an input or a
// sound: those are the platform units' replacements (docs/linux-port.md).
#include <windows.h>

#include "portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include <string.h>

extern "C" const IID IID_IUnknown = {
    0x00000000, 0x0000, 0x0000, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
// COM has nothing to start here: the audio device (audio/dsound_openal.cpp) is
// a plain C++ object
extern "C" HRESULT WINAPI CoInitialize(LPVOID) { return S_OK; }

// osw.cpp's CreateVideoPlayer widens the movie's name for DirectShow's
// RenderFile: the game's names are ASCII
extern "C" int WINAPI MultiByteToWideChar(UINT, DWORD, LPCSTR from,
                                          int fromLength, WCHAR *to,
                                          int toLength) {
  int length = fromLength < 0 ? (int)strlen(from) + 1 : fromLength;
  if (!toLength)
    return length;
  if (length > toLength)
    return 0;
  for (int i = 0; i < length; i++)
    to[i] = (unsigned char)from[i];
  return length;
}

// the movie player's messages (osw_linux.cpp's ActivateMovie): the ports' log
// stands for a debugger's output
extern "C" void WINAPI OutputDebugStringA(LPCSTR string) {
  PortLogInfo("%s", string);
}
