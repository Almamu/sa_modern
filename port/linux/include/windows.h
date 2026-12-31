/* The Linux port's stand-in for <windows.h>: the Win32 types the game's shared
   headers name (members, parameters), and nothing callable but the memory
   macros. A unit that calls the Win32 API still fails to compile here, on
   purpose: it's a platform unit, to be replaced by port/linux/platform/
   (docs/linux-port.md). Written from the documented Win32 API, for i386 (ILP32:
   long is 32-bit, as on Windows) and x86-64 (#4659: Linux is LP64, where long
   is 64-bit, so the 32-bit types are spelled with int there, as Win64's LLP64
   keeps them, and the _PTR ones are pointer-wide). */
#ifndef GTASA_LINUX_WINDOWS_H
#define GTASA_LINUX_WINDOWS_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef int BOOL;
typedef unsigned char BYTE;
typedef unsigned short WORD;
#if defined(__LP64__)
typedef unsigned int DWORD;
typedef int LONG;
typedef unsigned int ULONG;
#else
typedef unsigned long DWORD;
typedef long LONG;
typedef unsigned long ULONG;
#endif
typedef unsigned int UINT;
typedef int INT;
typedef short SHORT;
typedef unsigned short USHORT;
typedef char CHAR;
typedef unsigned char UCHAR;
typedef float FLOAT;
typedef long long LONGLONG;
typedef unsigned long long ULONGLONG;
typedef unsigned long long DWORDLONG;
typedef void VOID;
typedef void *PVOID, *LPVOID;
typedef const void *LPCVOID;
typedef char *LPSTR;
typedef const char *LPCSTR;
typedef unsigned short WCHAR;
typedef DWORD *LPDWORD;
typedef BYTE *LPBYTE;
#if defined(__LP64__)
typedef int HRESULT;
typedef uintptr_t UINT_PTR, WPARAM;
typedef intptr_t LONG_PTR, LPARAM, LRESULT;
typedef uintptr_t ULONG_PTR, DWORD_PTR;
typedef size_t SIZE_T;
#else
typedef long HRESULT;
typedef unsigned int UINT_PTR, WPARAM;
typedef long LONG_PTR, LPARAM, LRESULT;
typedef unsigned long ULONG_PTR, DWORD_PTR, SIZE_T;
#endif

typedef void *HANDLE;
#define GTASA_HANDLE(name) typedef struct name##__ *name
GTASA_HANDLE(HWND);
GTASA_HANDLE(HINSTANCE);
GTASA_HANDLE(HDC);
GTASA_HANDLE(HKEY);
GTASA_HANDLE(HICON);
GTASA_HANDLE(HMENU);
GTASA_HANDLE(HMONITOR);
#undef GTASA_HANDLE
typedef HINSTANCE HMODULE;

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#define MAX_PATH 260
#define LOWORD(l) ((WORD)((DWORD_PTR)(l) & 0xffff))
#define HIWORD(l) ((WORD)(((DWORD_PTR)(l) >> 16) & 0xffff))
#define S_OK ((HRESULT)0)
#define S_FALSE ((HRESULT)1)
#define SUCCEEDED(hr) ((HRESULT)(hr) >= 0)
#define FAILED(hr) ((HRESULT)(hr) < 0)
#define WINAPI __stdcall
#define CALLBACK __stdcall
#define APIENTRY WINAPI
#define STDMETHODCALLTYPE __stdcall

typedef struct tagRECT {
  LONG left, top, right, bottom;
} RECT, *LPRECT;
typedef struct tagPOINT {
  LONG x, y;
} POINT, *LPPOINT;
typedef struct tagSIZE {
  LONG cx, cy;
} SIZE;

typedef struct _SYSTEMTIME {
  WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
} SYSTEMTIME, *LPSYSTEMTIME;

#include "guiddef.h"
#include "objbase.h"

/* winbase.h's memory macros, which the game's generic code reads */
#define MoveMemory(d, s, n) memmove((d), (s), (n))
#define CopyMemory(d, s, n) memcpy((d), (s), (n))
#define FillMemory(d, n, v) memset((d), (v), (n))
#define ZeroMemory(d, n) memset((d), 0, (n))

/* winnt.h's language codes: CMenuManager::OS_Language holds one (Frontend.cpp's
 * constructor sets LANG_ENGLISH) */
#define LANG_ENGLISH 0x09
#define LANG_FRENCH 0x0c
#define LANG_GERMAN 0x07
#define LANG_ITALIAN 0x10
#define LANG_SPANISH 0x0a
#define SUBLANG_ENGLISH_AUS 0x03

/* The few Win32 calls the ports still make, from PC's own code they compile as
   it is (osw.cpp's movie player, which osw_linux.cpp keeps), given by
   port/linux/platform/win32.cpp and osw_linux.cpp. The game's files, folders,
   clocks, threads and locks are skeleton/platform.h's ps... functions (#6143),
   which the ports write on POSIX (platform/ps_files.cpp, ps_threads.cpp).
   Anything else (windows, messages, the registry, DirectX) is left undeclared,
   so a unit calling it fails here and is a platform unit, replaced as a whole
   (docs/linux-port.md). */
#ifdef __cplusplus
extern "C" {
#endif
/* user32's window calls osw.cpp's movie player makes (CreateVideoPlayer,
   videoPlayerShow), which osw_linux.cpp keeps: its own, on the window layer's
   window (platform/window.h) */
BOOL WINAPI UpdateWindow(HWND window);
BOOL WINAPI GetClientRect(HWND window, LPRECT rect);
HWND WINAPI SetFocus(HWND window);
#define CP_ACP 0
/* the movie's name as the wide string DirectShow's RenderFile takes
 * (platform/win32.cpp: ASCII, as the names are) */
int WINAPI MultiByteToWideChar(UINT codePage, DWORD flags, LPCSTR multiByte,
                               int multiByteLength, WCHAR *wide,
                               int wideLength);
#define WS_CHILD 0x40000000L
#define WS_CLIPSIBLINGS 0x04000000L
#define WS_CLIPCHILDREN 0x02000000L
#define WM_USER 0x0400

void WINAPI OutputDebugStringA(LPCSTR string);
#ifdef __cplusplus
}
#endif

#endif
