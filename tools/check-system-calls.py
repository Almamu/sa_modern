#!/usr/bin/env python3
"""Fails when src/Game calls the operating system outside the platform layer (#6143).

docs/code-style.md's "No system calls in src/Game": the game's code reaches files, memory, time, threads, windows and
input through skeleton/platform.h's ps... functions (and CFileMgr, CTimer, CMemoryMgr), which each platform defines:
Windows in src/Game/win/, Linux and macOS in port/linux/platform/. This check reads every .c, .cpp and .h of src/Game
outside src/Game/win/ and fails on:

- an #include of an operating system's header (<windows.h>, <unistd.h>, <pthread.h>, <sys/...>, the Windows SDK's
  COM, shell, DirectX and other headers: SYSTEM_HEADERS);
- a call of an operating system's function by name (getenv, CreateThread, Sleep, QueryPerformanceCounter, fopen's
  POSIX neighbours...: SYSTEM_CALLS), outside comments and strings.

Some files are allowed some of these, each with its reason (ALLOWED): the DirectSound device units and RenderWare's
Direct3D 9 code, which the user left as device APIs (as RenderWare's own D3D9 driver in src/RenderWare is), and the
game units that set Direct3D 9 render states through RenderWare. Anything else that needs the system is a new ps...
function in skeleton/platform.h with each platform's definition.

usage: python3 tools/check-system-calls.py      (gates' `format` job runs it)
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAME = os.path.join(ROOT, "src", "Game")
# the Windows platform layer (osw.cpp and its neighbours)
PLATFORM_FOLDERS = {"win"}

# an operating system's headers, by their name in <...>: the C and C++ libraries' own are fine
SYSTEM_HEADERS = re.compile(
    r"(windows|winbase|winuser|windef|winnt|winreg|winsock2?|ws2tcpip|winioctl|wininet|mmsystem|mmreg|shlobj|shlguid|"
    r"shellapi|shlwapi|objbase|objidl|ole2|initguid|knownfolders|commdlg|psapi|tlhelp32|dbghelp|process|direct|io|"
    r"conio|dsound|dinput|d3d9|d3d9types|d3dx9|ddraw|dshow|strmif|uuids|evcode|control|unistd|pthread|dirent|dlfcn|"
    r"fcntl|poll|sched|semaphore|termios|execinfo|libgen|pwd|grp|spawn|sys/.+|mach/.+|mach-o/.+|"
    r"CoreFoundation/.+|Carbon/.+|AppKit/.+|Foundation/.+)\.h$", re.IGNORECASE)

# an operating system's functions, called by name (an identifier followed by "("): Win32's, POSIX's and the C
# library's environment
SYSTEM_CALLS = re.compile(r"(?<![\w.:>])(" + "|".join([
    # environment
    "getenv", "secure_getenv", "_dupenv_s", "GetEnvironmentVariableA?", "setenv", "putenv", "_putenv",
    # threads and locks
    "CreateThread", "_beginthread(?:ex)?", "ExitThread", "TerminateThread", "SuspendThread", "ResumeThread",
    "SetThreadPriority", "WaitForSingleObject", "WaitForMultipleObjects", "CreateEventA?", "SetEvent", "ResetEvent",
    "CreateSemaphoreA?", "ReleaseSemaphore", "CreateMutexA?", "ReleaseMutex", "InitializeCriticalSection",
    "EnterCriticalSection", "LeaveCriticalSection", "DeleteCriticalSection", "TryEnterCriticalSection",
    "InterlockedIncrement", "InterlockedDecrement", "InterlockedExchange", "InterlockedCompareExchange",
    "Sleep", "SleepEx", "SwitchToThread", "pthread_[a-z_]+", "sem_[a-z]+", "usleep", "nanosleep", "sched_yield",
    # time
    "QueryPerformanceCounter", "QueryPerformanceFrequency", "GetTickCount(?:64)?", "timeGetTime", "timeBeginPeriod",
    "timeEndPeriod", "GetLocalTime", "GetSystemTime", "GetSystemTimeAsFileTime", "clock_gettime", "gettimeofday",
    "localtime_r", "localtime_s",
    # files and folders
    "CreateFileA?", "ReadFile", "WriteFile", "CloseHandle", "SetFilePointer(?:Ex)?", "GetFileSize(?:Ex)?",
    "DeleteFileA?", "MoveFileA?", "MoveFileExA?", "CopyFileA?", "FindFirstFileA?", "FindNextFileA?", "FindClose",
    "GetFileAttributesA?", "CreateDirectoryA?", "RemoveDirectoryA?", "GetCurrentDirectoryA", "SetCurrentDirectoryA?",
    "GetDiskFreeSpaceA?", "DeviceIoControl", "FlushFileBuffers", "_chdir", "chdir", "_getcwd", "getcwd", "_mkdir",
    "mkdir", "_rmdir", "rmdir", "_access", "access", "_commit", "fsync", "opendir", "readdir", "closedir", "unlink",
    "_unlink", "_open", "_close", "_read", "_write", "_lseek", "stat", "_stat", "lstat", "realpath", "readlink",
    "lstrlenA?", "lstrcpyA?", "lstrcatA?",
    # modules, processes and the shell
    "LoadLibraryA?", "GetProcAddress", "FreeLibrary", "GetModuleHandleA?", "GetModuleFileNameA?", "dlopen", "dlsym",
    "dlclose", "ShellExecuteA?", "CreateProcessA?", "system", "popen", "fork", "exec[lv]p?e?", "getpid", "_getpid",
    "SHGetFolderPathA?", "SHGetKnownFolderPath", "CoInitialize(?:Ex)?", "CoUninitialize", "CoCreateInstance",
    "MultiByteToWideChar", "WideCharToMultiByte",
    # the registry, dialogs, debug output, the window and input
    "RegOpenKeyExA?", "RegQueryValueExA?", "RegSetValueExA?", "RegCloseKey", "RegCreateKeyExA?", "MessageBoxA?",
    "OutputDebugStringA?", "GetForegroundWindow", "GetActiveWindow", "SetForegroundWindow", "SetCursorPos",
    "GetCursorPos", "ClientToScreen", "ScreenToClient", "ShowCursor", "ClipCursor", "GetAsyncKeyState", "GetKeyState",
    "PeekMessageA?", "DispatchMessageA?", "PostMessageA?", "SendMessageA?", "GetSystemMetrics",
    # memory
    "GlobalMemoryStatus(?:Ex)?", "VirtualAlloc", "VirtualFree", "VirtualProtect", "HeapAlloc", "HeapFree", "mmap",
    "munmap", "mprotect", "sysconf",
]) + r")\s*\(")

# The files allowed some of the above: (headers, calls) as regular expressions over the names, and why
DIRECTSOUND = ("windows|initguid|dsound|mmsystem|mmreg|objbase", "CoInitialize|CoUninitialize")
D3D9 = ("windows|initguid|d3d9|d3d9types|d3dx9|ddraw", "")
ALLOWED = {
    # the DirectSound device units (the user's decision, #6143): PC's audio device, which the ports compile on OpenAL
    # (port/linux/audio/dsound_openal.cpp), left as RenderWare's Direct3D 9 driver is
    "Audio/AEAudioHardware.h": DIRECTSOUND,
    "Audio/AEAudioHardwarePC.cpp": DIRECTSOUND,
    "Audio/AEAudioChannel.h": DIRECTSOUND,
    "Audio/AEAudioChannel.cpp": DIRECTSOUND,
    "Audio/AEStaticChannel_PC.cpp": DIRECTSOUND,
    "Audio/AEStreamingChannel.cpp": DIRECTSOUND,
    "Audio/AESmoothFadeThread.cpp": DIRECTSOUND,
    "Audio/eax.h": DIRECTSOUND,
    # RenderWare's Direct3D 9 code in the game: the pipelines and their textures (the ports' are in renderer/pipes/,
    # port/linux/platform-units.cmake), and RenderWare's D3D9 raster and texture dictionary driver
    "Pipes/MBR/CustomBuildingDNPipeline.cpp": D3D9,
    "Pipes/MBR/CustomBuildingPipeline.cpp": D3D9,
    "Pipes/MBR/CustomCarEnvMapPipeline.cpp": D3D9,
    "Pipes/MBR/CustomPipelinesCommon.cpp": D3D9,
    "RwStuff/d3d9raster.c": D3D9,
    "RwStuff/d3d9texdic.c": D3D9,
    "RwStuff/TexturePool.cpp": D3D9,
    # Direct3D 9's render state names and gamma ramp, set through RenderWare (RwD3D9SetRenderState; the ports'
    # d3d9.h stand-in has them)
    "Core/Main.cpp": ("d3d9", ""),
    "Core/Renderer.cpp": ("d3d9", ""),
    "Renderer/clouds.cpp": ("d3d9", ""),
    "Pipes/PC_PlantsMgr.cpp": ("d3d9", ""),
}

INCLUDE = re.compile(r'^\s*#\s*include\s*<([^>]+)>')


def strip(text):
    """the text without its comments and string or character literals, lines kept"""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("\n" * text.count("\n", i, j))
            i = j
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            out.append(c + c)
            i = j + 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


def main():
    found = []
    for top, dirs, files in os.walk(GAME):
        rel_top = os.path.relpath(top, GAME)
        if rel_top.split(os.sep)[0] in PLATFORM_FOLDERS:
            dirs[:] = []
            continue
        dirs.sort()
        for name in sorted(files):
            if not name.endswith((".c", ".cpp", ".h")):
                continue
            path = os.path.join(top, name)
            rel = os.path.relpath(path, GAME).replace(os.sep, "/")
            headers, calls = ALLOWED.get(rel, ("", ""))
            text = open(path, encoding="utf-8", errors="replace").read()
            for number, line in enumerate(text.splitlines(), 1):
                m = INCLUDE.match(line)
                if m and SYSTEM_HEADERS.match(m.group(1)):
                    base = m.group(1)[:-2]
                    if not (headers and re.fullmatch(headers, base, re.IGNORECASE)):
                        found.append(f"src/Game/{rel}:{number}: includes <{m.group(1)}>")
            for number, line in enumerate(strip(text).splitlines(), 1):
                if line.lstrip().startswith("#"):
                    continue
                for m in SYSTEM_CALLS.finditer(line):
                    if not (calls and re.fullmatch(calls, m.group(1))):
                        found.append(f"src/Game/{rel}:{number}: calls {m.group(1)}")
    for line in found:
        print(line)
    if found:
        print(f"::error::{len(found)} system call(s) or header(s) in src/Game outside the platform layer: give the need "
              "a ps... function in skeleton/platform.h, defined in src/Game/win/ and port/linux/platform/ "
              "(docs/code-style.md, \"No system calls in src/Game\")")
        return 1
    print("src/Game: no system calls outside the platform layer")
    return 0


if __name__ == "__main__":
    sys.exit(main())
