// Partial: declarations are added as decompiled units need them.
#pragma once

// RenderWare's skeleton declares its platform layer (defined in
// Game/win/osw.cpp) in a platform.h, as Android's does; that this game has one
// by that name is unconfirmed
#include <rwcore.h>

RwUInt32 psTimer();
RwImage *psGrabScreen(RwCamera *camera);
void psMouseSetVisibility(RwBool visible);
RwBool psSelectDevice();
RwBool psInstallFileSystem();
RwBool psNativeTextureSupport();
RwMemoryFunctions *psGetMemoryFunctions();
RwBool psInitialize();
void psTerminate();
void psErrorMessage(const RwChar *message);
void psWarningMessage(const RwChar *message);
// Ours (#5711, #5712, #5713): a load error the game can't go on from (a missing
// or unreadable image or TXD). PC hung there; this says what failed, on stderr
// and in an error box, and ends the game. It doesn't return
void psFatalErrorMessage(const RwChar *message);
RwChar psPathGetSeparator();
void psCameraShowRaster(RwCamera *camera);
RwBool psCameraBeginUpdate(RwCamera *pCamera);
RwBool psAlwaysOnTop(RwBool alwaysOnTop);
void psPathnameDestroy(RwChar *buffer);
RwChar *psPathnameCreate(const RwChar *srcBuffer);

// Ours (#6143): files and folders, as PC reached them with Win32 and the CRT
// (CreateFileA, FindFirstFileA, MoveFileExA, _chdir...). osw.cpp's are those
// calls; the ports' (osw_linux.cpp's) are win32.cpp's and the compat header's
// forms of them, which find the game's paths (backslashes, any case) as
// Windows' file system would (win32.cpp's ResolvePath). Most of the game's
// files are CFileMgr's (Core/FileMgr.h); these are for what it doesn't do
struct PsFile;
struct PsFileFind;
// psFileSeek's whence (Win32's FILE_BEGIN, FILE_CURRENT, FILE_END, which are
// the C library's SEEK_SET, SEEK_CUR and SEEK_END)
#define PS_FILE_BEGIN 0
#define PS_FILE_CURRENT 1
#define PS_FILE_END 2
// psFileSeek's and psFileGetSize's failure (Win32's INVALID_SET_FILE_POINTER
// and INVALID_FILE_SIZE)
#define PS_FILE_INVALID 0xFFFFFFFFu
// PsFileFound's name's size (Win32's MAX_PATH)
#define PS_FILE_NAME_SIZE 260
// a file opened to read, others reading it too (CreateFileA's GENERIC_READ,
// FILE_SHARE_READ, OPEN_EXISTING); nullptr if it can't be
PsFile *psFileOpenRead(const RwChar *path);
// the bytes read (ReadFile's), 0 when it fails
RwUInt32 psFileRead(PsFile *file, void *buffer, RwUInt32 size);
// the new position (SetFilePointer's, 32 bits), or PS_FILE_INVALID
RwUInt32 psFileSeek(PsFile *file, RwInt32 distance, RwInt32 whence);
// the file's size (GetFileSize's, 32 bits), or PS_FILE_INVALID
RwUInt32 psFileGetSize(PsFile *file);
void psFileClose(PsFile *file);
RwBool psFileDelete(const RwChar *path);
// from put in to's place at once, to replaced if it's there, and on the disk
// before this returns (MoveFileExA's MOVEFILE_REPLACE_EXISTING and
// MOVEFILE_WRITE_THROUGH)
RwBool psFileReplace(const RwChar *from, const RwChar *to);
// what's at a path (GetFileAttributesA's FILE_ATTRIBUTE_DIRECTORY); a link
// (the ports' symbolic link) is what it goes to
enum ePsPathType { PS_PATH_NONE, PS_PATH_FILE, PS_PATH_FOLDER };
ePsPathType psPathGetType(const RwChar *path);
// a folder's names matching a mask ("...\User Tracks\*.*"), "." and ".."
// among them as Windows gives them, one by one (FindFirstFileA, FindNextFileA,
// FindClose). The first is put in found; nullptr if there's none
struct PsFileFound {
  RwChar name[PS_FILE_NAME_SIZE];
  RwBool folder;
};
PsFileFind *psFileFindFirst(const RwChar *pattern, PsFileFound *found);
RwBool psFileFindNext(PsFileFind *find, PsFileFound *found);
void psFileFindClose(PsFileFind *find);
// the process's current folder (the CRT's getcwd and chdir); the ports' is the
// game's path of it (platform/paths.cpp's gtasa_getcwd)
RwBool psFolderGetCurrent(RwChar *buffer, RwUInt32 size);
RwBool psFolderSetCurrent(const RwChar *path);
// a new folder (the CRT's _mkdir; the ports' with 0755); FALSE if it couldn't
// be made, as when it's there already
RwBool psFolderCreate(const RwChar *path);

// PC only: the names are the asm's labels
void psWindowSetText(const RwChar *text);
void psMouseSetPos(RwV2d *pos);

// Ours (#6066): what the machine has, for the streaming memory budget
// (Renderer/StreamingBudget.h) and the performance overlay, in bytes; 0 where
// it isn't known. The address space is the process's own, filled only on a
// 32-bit build; processResident is the game's own memory in use (its resident
// set, Windows' working set). Windows' is
// osw.cpp's (GlobalMemoryStatusEx); the ports' are platform/memory_linux.cpp's
// (/proc) and platform/memory_macos.cpp's (the Mach host's statistics). FALSE
// if nothing could be read
struct PsMemoryInfo {
  RwInt64 totalPhysical;
  RwInt64 availablePhysical;
  RwInt64 totalAddress;
  RwInt64 availableAddress;
  RwInt64 processResident;
};
RwBool psGetMemoryInfo(PsMemoryInfo *info);
