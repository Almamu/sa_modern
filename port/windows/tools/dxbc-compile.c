/* tools/dxbc.py's compiler (#6018): HLSL into DXBC with Microsoft's
 * d3dcompiler_47.dll, the DLL beside this program (the pinned Windows SDK's,
 * so every host makes the same bytes), for the Direct3D renderers' table
 * (port/windows/renderer/dx_dxbc_table.cpp). A Windows x64 program: run as it
 * is on Windows, under wine elsewhere. One process compiles a whole list, so
 * the table's thousands of shaders don't each start a process (fxc.exe's way,
 * a second each under wine).
 *
 * usage: dxbc-compile LIST
 *
 * LIST has a job a line: the profile (vs_5_0, ps_5_0), the HLSL file and the
 * DXBC file to write, separated by single spaces (paths without spaces). Each
 * is compiled as fxc.exe /T PROFILE /E main /O3 /Gis /Qstrip_reflect
 * /Qstrip_debug /Qstrip_priv would: D3DCompile at optimisation level 3 with
 * IEEE strictness (no reassociation of the game's lighting and fog maths),
 * then D3DStripShader of the reflection, the debug information and the private
 * data. A failure prints the file and the compiler's messages and the program
 * exits 1 after the rest of the list.
 *
 * No C runtime: built by clang and lld-link on Linux (tools/dxbc.py, with an
 * import library of kernel32's few functions) and by cl on Windows, the same
 * code either way. */
#include <stddef.h>

typedef void *HANDLE;
typedef void *HMODULE;
typedef int BOOL;
typedef unsigned long DWORD;
typedef long HRESULT;
typedef unsigned int UINT;

#define WINAPI __stdcall
#define INVALID_HANDLE_VALUE ((HANDLE)(ptrdiff_t)-1)
#define GENERIC_READ 0x80000000ul
#define GENERIC_WRITE 0x40000000ul
#define FILE_SHARE_READ 1ul
#define OPEN_EXISTING 3ul
#define CREATE_ALWAYS 2ul
#define STD_OUTPUT_HANDLE ((DWORD)-11)
#define MEM_COMMIT 0x1000ul
#define MEM_RESERVE 0x2000ul
#define MEM_RELEASE 0x8000ul
#define PAGE_READWRITE 4ul

__declspec(dllimport) HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD,
                                                void *, DWORD, DWORD, HANDLE);
__declspec(dllimport) BOOL WINAPI ReadFile(HANDLE, void *, DWORD, DWORD *,
                                           void *);
__declspec(dllimport) BOOL WINAPI WriteFile(HANDLE, const void *, DWORD,
                                            DWORD *, void *);
__declspec(dllimport) BOOL WINAPI CloseHandle(HANDLE);
__declspec(dllimport) DWORD WINAPI GetFileSize(HANDLE, DWORD *);
__declspec(dllimport) HANDLE WINAPI GetStdHandle(DWORD);
__declspec(dllimport) char *WINAPI GetCommandLineA(void);
__declspec(dllimport) HMODULE WINAPI LoadLibraryA(const char *);
__declspec(dllimport) void *WINAPI GetProcAddress(HMODULE, const char *);
__declspec(dllimport) DWORD WINAPI GetModuleFileNameA(HMODULE, char *, DWORD);
__declspec(dllimport) void *WINAPI VirtualAlloc(void *, size_t, DWORD, DWORD);
__declspec(dllimport) BOOL WINAPI VirtualFree(void *, size_t, DWORD);
__declspec(dllimport) void WINAPI ExitProcess(UINT);

/* d3dcommon.h's ID3DBlob, as far as it's used */
typedef struct Blob Blob;
struct BlobVtbl {
  HRESULT(WINAPI *QueryInterface)(Blob *, const void *, void **);
  UINT(WINAPI *AddRef)(Blob *);
  UINT(WINAPI *Release)(Blob *);
  void *(WINAPI *GetBufferPointer)(Blob *);
  size_t(WINAPI *GetBufferSize)(Blob *);
};
struct Blob {
  const struct BlobVtbl *vtbl;
};

typedef HRESULT(WINAPI *CompileFunction)(const void *, size_t, const char *,
                                          const void *, void *, const char *,
                                          const char *, UINT, UINT, Blob **,
                                          Blob **);
typedef HRESULT(WINAPI *StripFunction)(const void *, size_t, UINT, Blob **);

/* d3dcompiler.h's flags */
#define D3DCOMPILE_IEEE_STRICTNESS (1u << 13)
#define D3DCOMPILE_OPTIMIZATION_LEVEL3 (1u << 15)
#define D3DCOMPILER_STRIP_REFLECTION_DATA 1u
#define D3DCOMPILER_STRIP_DEBUG_INFO 2u
#define D3DCOMPILER_STRIP_PRIVATE_DATA 8u

static HANDLE out;

static size_t Length(const char *s) {
  size_t n = 0;
  while (s[n])
    n++;
  return n;
}

static void Print(const char *s) {
  DWORD written;
  WriteFile(out, s, (DWORD)Length(s), &written, NULL);
}

static char *ReadAll(const char *path, DWORD *size) {
  HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                            OPEN_EXISTING, 0, NULL);
  char *data;
  DWORD got = 0;
  if (file == INVALID_HANDLE_VALUE)
    return NULL;
  *size = GetFileSize(file, NULL);
  data = (char *)VirtualAlloc(NULL, *size + 1, MEM_COMMIT | MEM_RESERVE,
                              PAGE_READWRITE);
  if (data && (!ReadFile(file, data, *size, &got, NULL) || got != *size)) {
    VirtualFree(data, 0, MEM_RELEASE);
    data = NULL;
  }
  CloseHandle(file);
  if (data)
    data[*size] = '\0';
  return data;
}

static int WriteAll(const char *path, const void *data, size_t size) {
  HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0,
                            NULL);
  DWORD written = 0;
  int ok;
  if (file == INVALID_HANDLE_VALUE)
    return 0;
  ok = WriteFile(file, data, (DWORD)size, &written, NULL) && written == size;
  CloseHandle(file);
  return ok;
}

/* the next space- or line-ended field from *at, terminated in place */
static char *Field(char **at) {
  char *start = *at, *end = start;
  while (*end && *end != ' ' && *end != '\n' && *end != '\r')
    end++;
  *at = end;
  if (*end == ' ') {
    *end = '\0';
    *at = end + 1;
  } else if (*end) {
    *end = '\0';
    *at = end + 1;
    if (**at == '\n')
      (*at)++;
  }
  return start;
}

void start(void) {
  char *line = GetCommandLineA(), *list, *at;
  char dll[1024];
  DWORD size, i, slash = 0;
  HMODULE compiler;
  CompileFunction compile;
  StripFunction strip;
  int failed = 0, quoted = 0;

  out = GetStdHandle(STD_OUTPUT_HANDLE);
  /* the program's name, then its argument */
  while (*line && (quoted || (*line != ' ' && *line != '\t'))) {
    if (*line == '"')
      quoted = !quoted;
    line++;
  }
  while (*line == ' ' || *line == '\t')
    line++;
  if (*line == '"') {
    line++;
    for (at = line; *at && *at != '"'; at++)
      ;
    *at = '\0';
  }
  if (!*line) {
    Print("usage: dxbc-compile LIST\n");
    ExitProcess(2);
  }

  /* d3dcompiler_47.dll beside this program, not the system's */
  size = GetModuleFileNameA(NULL, dll, sizeof(dll) - 32);
  for (i = 0; i < size; i++)
    if (dll[i] == '\\' || dll[i] == '/')
      slash = i + 1;
  {
    const char *name = "d3dcompiler_47.dll";
    for (i = 0; name[i]; i++)
      dll[slash + i] = name[i];
    dll[slash + i] = '\0';
  }
  compiler = LoadLibraryA(dll);
  compile = compiler ? (CompileFunction)GetProcAddress(compiler, "D3DCompile")
                     : NULL;
  strip = compiler ? (StripFunction)GetProcAddress(compiler, "D3DStripShader")
                   : NULL;
  if (!compile || !strip) {
    Print("dxbc-compile: no D3DCompile in ");
    Print(dll);
    Print("\n");
    ExitProcess(1);
  }

  list = ReadAll(line, &size);
  if (!list) {
    Print("dxbc-compile: can't read ");
    Print(line);
    Print("\n");
    ExitProcess(1);
  }
  for (at = list; *at;) {
    char *profile = Field(&at), *source, *target, *hlsl;
    DWORD hlslSize;
    Blob *code = NULL, *errors = NULL, *stripped = NULL;
    HRESULT result;
    if (!*profile)
      continue;
    source = Field(&at);
    target = Field(&at);
    hlsl = ReadAll(source, &hlslSize);
    if (!hlsl) {
      Print(source);
      Print(": can't be read\n");
      failed = 1;
      continue;
    }
    result = compile(hlsl, hlslSize, source, NULL, NULL, "main", profile,
                     D3DCOMPILE_OPTIMIZATION_LEVEL3 |
                         D3DCOMPILE_IEEE_STRICTNESS,
                     0, &code, &errors);
    VirtualFree(hlsl, 0, MEM_RELEASE);
    if (result >= 0 && code)
      result = strip(code->vtbl->GetBufferPointer(code),
                     code->vtbl->GetBufferSize(code),
                     D3DCOMPILER_STRIP_REFLECTION_DATA |
                         D3DCOMPILER_STRIP_DEBUG_INFO |
                         D3DCOMPILER_STRIP_PRIVATE_DATA,
                     &stripped);
    if (result < 0 || !stripped ||
        !WriteAll(target, stripped->vtbl->GetBufferPointer(stripped),
                  stripped->vtbl->GetBufferSize(stripped))) {
      Print(source);
      Print(": doesn't compile\n");
      if (errors)
        Print((const char *)errors->vtbl->GetBufferPointer(errors));
      Print("\n");
      failed = 1;
    }
    if (code)
      code->vtbl->Release(code);
    if (errors)
      errors->vtbl->Release(errors);
    if (stripped)
      stripped->vtbl->Release(stripped);
  }
  ExitProcess(failed ? 1 : 0);
}
