// The Windows exes' DirectX and shell GUIDs, defined once (#6143). PC's units
// defined them where the original's .rdata had them, each by reading the SDK's
// header under <initguid.h> (selectany): dinput.h's in IplStore.cpp, dsound.h's
// and GUID_NULL in conversations.cpp, d3d9.h's and ddraw.h's in gamelogic.cpp,
// ShlGuid.h's in AEUserRadioTrackManager.cpp. They're the platform's, so they
// are here, from the same headers; osw.cpp (DirectInput, the shell link), the
// DirectSound device units and the D3D9 code use them. dxguid.lib and uuid.lib
// have the same ones. The project gives this unit no forced header, so none of
// these headers is read before <initguid.h>. The ports define no DirectX GUIDs
// (docs/linux-port.md): it's in port/linux/platform-units.cmake's list.
#include <windows.h>

#include <initguid.h>

#ifndef DIRECTINPUT_VERSION
#define DIRECTINPUT_VERSION 0x0800
#endif
#include <d3d9.h>
#include <ddraw.h>
#include <dinput.h>
#include <dsound.h>
#include <shlguid.h>

// GUID_NULL (dsound.h's DS3DALG_DEFAULT): no SDK header defines it as data
// (CGuid.h only declares it), so conversations.cpp wrote it out (aud98, #2746)
DEFINE_GUID(GUID_NULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
