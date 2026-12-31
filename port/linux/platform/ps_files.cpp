// The ports' files and folders: the game's paths found on disk as Windows'
// file system would find them (ResolvePath), the CRT's file calls the compat
// header renames to go through it (gtasa_fopen, gtasa_chdir, gtasa_mkdir), and
// skeleton/platform.h's psFile... and psPath... functions (#6143),
// whose osw.cpp forms are Win32's CreateFileA, FindFirstFileA, MoveFileExA and
// the CRT's. They used to go through win32.cpp's forms of those Win32 calls,
// which nothing else in the ports called; they're POSIX's here, behaving as
// those did. Tested by tests/ps_handles.cpp (ctest).
#include "Game/skeleton/platform.h"

#include "platform.h"

#include "portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include <algorithm>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <map>
#include <pthread.h>
#include <set>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

// the compat header's renames of the CRT's file calls are what this file
// implements
#undef fopen
#undef chdir
#undef mkdir
#undef getcwd

namespace {

// One path component matched without case in folder, or the name as it is if
// nothing matches
std::string MatchComponent(const std::string &folder, const std::string &name) {
  DIR *dir = opendir(folder.empty() ? "." : folder.c_str());
  if (!dir)
    return name;
  std::string found = name;
  while (struct dirent *entry = readdir(dir)) {
    if (strcasecmp(entry->d_name, name.c_str()) == 0) {
      found = entry->d_name;
      break;
    }
  }
  closedir(dir);
  return found;
}

// ResolvePath's answers for paths that needed matching without case (#4427,
// hitchA): the path as the game gave it (a relative one with the current
// folder) to the file found. Matching lists each folder on the way
// (MatchComponent), and the game asks for some paths again and again: with the
// frame limit off or above 30, FrameLimitInUse's IsBeatInfoPresent reads the
// playing stream's track header twice a frame (CAETrackLoader::ReadTrackHeader,
// PC's AUDIO\STREAMS\<pack>: three listings each, 57 us a frame), and
// CFileMgr::SetDir goes into DATA, TEXT or the decision makers' folder for each
// load. Only a path that was found is kept, and it's checked with access()
// before it's given out, so a file that's gone is looked for again. The walk
// takes a component that's on disk as it's spelled before any match (#5508: the
// user's own names), so a kept match is also dropped once a component the game
// spelled otherwise is there as spelled (a `Saves` made beside `saves` while
// the game runs): an access() for each such component
pthread_mutex_t resolvedLock = PTHREAD_MUTEX_INITIALIZER;
std::map<std::string, std::string> resolvedPaths;
const size_t kResolvedPathsLimit = 4096;

std::string ResolvedKey(const std::string &text) {
  if (text[0] == '/')
    return text;
  char folder[4096];
  if (!getcwd(folder, sizeof(folder)))
    folder[0] = '\0';
  return std::string(folder) + "|" + text;
}

// a path's components, empty ones (a doubled or a leading slash) left out, as
// ResolvePath's walk does
std::vector<std::string> PathComponents(const std::string &path) {
  std::vector<std::string> parts;
  size_t start = 0;
  while (start <= path.size()) {
    size_t end = path.find('/', start);
    if (end == std::string::npos)
      end = path.size();
    if (end > start)
      parts.push_back(path.substr(start, end - start));
    start = end + 1;
  }
  return parts;
}

bool KeptStillHolds(const std::string &text, const std::string &kept) {
  std::vector<std::string> asked = PathComponents(text),
                           found = PathComponents(kept);
  if (asked.size() != found.size())
    return false;
  std::string prefix = text[0] == '/' ? "/" : "";
  for (size_t i = 0; i < asked.size(); i++) {
    if (asked[i] != found[i] && access((prefix + asked[i]).c_str(), F_OK) == 0)
      return false;
    prefix += found[i] + "/";
  }
  return true;
}

} // namespace

// The game's path (DATA\\Paths\\..., any case) as the file on disk: backslashes
// to slashes, each component matched without case. Also for the platform
// layer's fopen.
//
// A component that's on disk as it's spelled is taken as it is, before Win32's
// rules and the match without case (#4427, pathA): those are for the game's own
// names, and the user's folders (the user folder, the data folder, the folders
// in "User Tracks") have Linux names. A folder whose name ends in a space or a
// dot ("Games.") was cut to a name that isn't there, and one beside another of
// the same letters in another case ("Saves" and "saves") was taken as whichever
// came first in its parent's listing: a new file (a save, a gallery photo,
// sa-ufiles.dat) went to the wrong folder or failed. The game's names are
// matched as before, as its spellings aren't on disk
std::string ResolvePath(const char *path) {
  std::string text(path ? path : "");
  if (text.empty())
    return text;
  for (size_t i = 0; i < text.size(); i++)
    if (text[i] == '\\')
      text[i] = '/';
  if (access(text.c_str(), F_OK) == 0)
    return text;
  std::string key = ResolvedKey(text), kept;
  pthread_mutex_lock(&resolvedLock);
  std::map<std::string, std::string>::const_iterator found =
      resolvedPaths.find(key);
  if (found != resolvedPaths.end())
    kept = found->second;
  pthread_mutex_unlock(&resolvedLock);
  if (!kept.empty() && access(kept.c_str(), F_OK) == 0 &&
      KeptStillHolds(text, kept))
    return kept;
  std::string resolved = text[0] == '/' ? "/" : "";
  size_t start = text[0] == '/' ? 1 : 0;
  while (start <= text.size()) {
    size_t end = text.find('/', start);
    if (end == std::string::npos)
      end = text.size();
    std::string part = text.substr(start, end - start);
    if (!part.empty() && part != "." && part != "..") {
      std::string exact = resolved;
      if (!resolved.empty() && resolved[resolved.size() - 1] != '/')
        exact += '/';
      exact += part;
      if (access(exact.c_str(), F_OK) == 0) {
        resolved = exact;
        start = end + 1;
        continue;
      }
    }
    // Win32 drops a component's trailing spaces and dots ("DATA\DEFAULT.IDE "
    // from a .dat line's CR LF)
    if (part != "." && part != "..")
      while (!part.empty() &&
             (part[part.size() - 1] == ' ' || part[part.size() - 1] == '.'))
        part.erase(part.size() - 1);
    if (!part.empty()) {
      std::string folder = resolved.empty() ? "" : resolved;
      std::string matched =
          (part == "." || part == "..") ? part : MatchComponent(folder, part);
      resolved += (resolved.empty() || resolved[resolved.size() - 1] == '/')
                      ? matched
                      : "/" + matched;
    }
    start = end + 1;
  }
  if (access(resolved.c_str(), F_OK) == 0) {
    pthread_mutex_lock(&resolvedLock);
    if (resolvedPaths.size() >= kResolvedPathsLimit)
      resolvedPaths.clear();
    resolvedPaths[key] = resolved;
    pthread_mutex_unlock(&resolvedLock);
  }
  return resolved;
}

// ---- skeleton/platform.h's files (#6143) ----

// A file opened by psFileOpenRead. Windows fails a call given a handle that
// isn't a file (NULL, a closed one) where a pointer can't tell, so each file
// is listed while it's open. PC's callers don't always test the open's result
// (CAETrackLoader::ReadTrackHeader reads from a stream whose open failed, and
// CAEDataStream::Initialise asks a failed one its size): Windows lets them off,
// and so does this (#4758)
struct PsFile {
  int fd;
};

// psFileFindFirst's search: the folder's matching entries, read at once and
// sorted
struct PsFileFind {
  std::string folder;
  std::vector<std::string> names;
  size_t next;
};

namespace {

// Made on first use: a static constructor elsewhere may open a file before
// this unit's own have run
pthread_mutex_t liveLock = PTHREAD_MUTEX_INITIALIZER;
std::set<const PsFile *> &LiveFiles() {
  static std::set<const PsFile *> *live = new std::set<const PsFile *>;
  return *live;
}

bool IsLive(const PsFile *file) {
  if (!file)
    return false;
  pthread_mutex_lock(&liveLock);
  bool live = LiveFiles().count(file) != 0;
  pthread_mutex_unlock(&liveLock);
  return live;
}

bool NameBefore(const std::string &a, const std::string &b) {
  int order = strcasecmp(a.c_str(), b.c_str());
  return order != 0 ? order < 0 : a < b;
}

// what's at a path, as Win32's attributes have it: a folder, or a plain file.
// stat follows symbolic links, which stand for the Windows shell's shortcuts
// here (a link to a folder is a folder)
ePsPathType TypeOf(const std::string &path) {
  struct stat info;
  if (stat(path.c_str(), &info) != 0)
    return PS_PATH_NONE;
  return S_ISDIR(info.st_mode) ? PS_PATH_FOLDER : PS_PATH_FILE;
}

void FillFound(const PsFileFind *find, const std::string &name,
               PsFileFound *found) {
  memset(found, 0, sizeof(*found));
  strncpy(found->name, name.c_str(), PS_FILE_NAME_SIZE - 1);
  found->folder = TypeOf(find->folder + "/" + name) == PS_PATH_FOLDER;
}

} // namespace

PsFile *psFileOpenRead(const RwChar *path) {
  int fd = open(ResolvePath(path).c_str(), O_RDONLY);
  if (fd < 0) {
    int error = errno;
    if (getenv("GTASA_PORT_TRACE"))
      PortLogInfo("psFileOpenRead: no %s (%s): %s\n", path ? path : "(null)",
                  ResolvePath(path).c_str(), strerror(error));
    return nullptr;
  }
  PsFile *file = new PsFile{fd};
  pthread_mutex_lock(&liveLock);
  LiveFiles().insert(file);
  pthread_mutex_unlock(&liveLock);
  return file;
}

RwUInt32 psFileRead(PsFile *file, void *buffer, RwUInt32 size) {
  if (!IsLive(file))
    return 0;
  ssize_t done = read(file->fd, buffer, size);
  return done < 0 ? 0 : (RwUInt32)done;
}

RwUInt32 psFileSeek(PsFile *file, RwInt32 distance, RwInt32 whence) {
  if (!IsLive(file))
    return PS_FILE_INVALID;
  int origin = whence == PS_FILE_CURRENT ? SEEK_CUR
               : whence == PS_FILE_END   ? SEEK_END
                                         : SEEK_SET;
  off_t result = lseek(file->fd, (off_t)distance, origin);
  return result < 0 ? PS_FILE_INVALID : (RwUInt32)result;
}

RwUInt32 psFileGetSize(PsFile *file) {
  if (!IsLive(file))
    return PS_FILE_INVALID;
  struct stat info;
  if (fstat(file->fd, &info) != 0)
    return PS_FILE_INVALID;
  return (RwUInt32)info.st_size;
}

void psFileClose(PsFile *file) {
  pthread_mutex_lock(&liveLock);
  bool live = file && LiveFiles().erase(file) != 0;
  pthread_mutex_unlock(&liveLock);
  if (!live)
    return;
  close(file->fd);
  delete file;
}

RwBool psFileDelete(const RwChar *path) {
  return unlink(ResolvePath(path).c_str()) == 0 ? TRUE : FALSE;
}

// rename() replaces the file at the new name at once: a reader sees the old
// file or the new one, never a part of it. The file's data is on the disk
// before the rename, as Windows' MOVEFILE_WRITE_THROUGH returns only once the
// move is flushed (the saves, GenericGameStorage_overlap.cpp's FinishSaveFile)
RwBool psFileReplace(const RwChar *from, const RwChar *to) {
  std::string source = ResolvePath(from), target = ResolvePath(to);
  int fd = open(source.c_str(), O_RDONLY);
  if (fd >= 0) {
    fsync(fd);
    close(fd);
  }
  return rename(source.c_str(), target.c_str()) == 0 ? TRUE : FALSE;
}

// Ours (#6143, skeleton/platform_files.h): CUserSettings' sa.ini, as it wrote
// it itself (real paths: no ResolvePath)
bool psFileCommit(FILE *file) { return fsync(fileno(file)) == 0; }

bool psFileMoveOver(const char *from, const char *to) {
  return rename(from, to) == 0;
}

ePsPathType psPathGetType(const RwChar *path) {
  return TypeOf(ResolvePath(path));
}

// The pattern is a folder and a mask ("...\User Tracks\*.*"): the folder's
// entries matching the mask without case, "." and ".." among them as Win32
// gives them, in name order as NTFS keeps a folder (readdir's order is the file
// system's own), so a scan lists a folder's files in the same order as on
// Windows
PsFileFind *psFileFindFirst(const RwChar *pattern, PsFileFound *found) {
  std::string text(pattern ? pattern : "");
  size_t slash = text.find_last_of("\\/");
  std::string folder = slash == std::string::npos ? "." : text.substr(0, slash);
  std::string mask = slash == std::string::npos ? text : text.substr(slash + 1);
  // Win32's "*.*" is every name, with a dot or not
  if (mask == "*.*")
    mask = "*";
  PsFileFind *find =
      new PsFileFind{folder.empty() ? "/" : ResolvePath(folder.c_str()), {}, 0};
  DIR *dir = opendir(find->folder.c_str());
  if (!dir) {
    delete find;
    return nullptr;
  }
  while (struct dirent *entry = readdir(dir))
    if (fnmatch(mask.c_str(), entry->d_name, FNM_CASEFOLD) == 0)
      find->names.push_back(entry->d_name);
  closedir(dir);
  if (find->names.empty()) {
    delete find;
    return nullptr;
  }
  std::sort(find->names.begin(), find->names.end(), NameBefore);
  FillFound(find, find->names[find->next++], found);
  return find;
}

RwBool psFileFindNext(PsFileFind *find, PsFileFound *found) {
  if (find->next >= find->names.size())
    return FALSE;
  FillFound(find, find->names[find->next++], found);
  return TRUE;
}

void psFileFindClose(PsFileFind *find) { delete find; }

// ---- the CRT's file calls (the compat header's renames) ----

extern "C" {

// MSVC's CRT opens a file in text mode unless the mode has a 'b': reading, it
// drops the CR of each CR LF. The game's data files have Windows' line ends,
// and its parsers test for "\n" alone (Init_overlay.cpp's LoadEventIndices
// takes a "\r\n" line for an event and indexes its table with an unset number).
// A text-mode read here goes through a cookie that drops them the same way;
// positions stay the file's own, as MSVC's do. Writes aren't translated: the
// port reads back what it writes.
struct TextReader {
  FILE *file;
};

static ssize_t TextRead(void *cookie, char *buffer, size_t size) {
  FILE *file = static_cast<TextReader *>(cookie)->file;
  size_t out = 0;
  while (out < size) {
    int c = getc(file);
    if (c == EOF)
      break;
    if (c == '\r') {
      int next = getc(file);
      if (next == '\n')
        c = '\n';
      else if (next != EOF)
        ungetc(next, file);
    }
    buffer[out++] = (char)c;
    if (c == '\n') // a line at a time is enough for fgets, and keeps the
                   // buffering simple
      break;
  }
  return (ssize_t)out;
}

#if defined(__APPLE__)
// macOS has BSD's funopen where glibc has fopencookie
// (docs/macos-port.md#platform-layer)
static int TextReadBSD(void *cookie, char *buffer, int size) {
  return (int)TextRead(cookie, buffer, (size_t)(size < 0 ? 0 : size));
}

static fpos_t TextSeek(void *cookie, fpos_t position, int whence) {
  FILE *file = static_cast<TextReader *>(cookie)->file;
  if (fseeko(file, (off_t)position, whence) != 0)
    return -1;
  return (fpos_t)ftello(file);
}
#else
static int TextSeek(void *cookie, off64_t *position, int whence) {
  FILE *file = static_cast<TextReader *>(cookie)->file;
  if (fseeko(file, (off_t)*position, whence) != 0)
    return -1;
  *position = ftello(file);
  return 0;
}
#endif

static int TextClose(void *cookie) {
  TextReader *reader = static_cast<TextReader *>(cookie);
  int result = fclose(reader->file);
  delete reader;
  return result;
}

FILE *gtasa_fopen(const char *name, const char *mode) {
  FILE *file = fopen(ResolvePath(name).c_str(), mode);
  if (!file && getenv("GTASA_PORT_TRACE"))
    PortLogInfo("fopen: no %s (%s)\n", name, ResolvePath(name).c_str());
  if (!file || strchr(mode, 'b') || strchr(mode, 'w') || strchr(mode, 'a') ||
      strchr(mode, '+'))
    return file;
  TextReader *reader = new TextReader;
  reader->file = file;
#if defined(__APPLE__)
  FILE *text = funopen(reader, TextReadBSD, NULL, TextSeek, TextClose);
#else
  cookie_io_functions_t functions = {TextRead, nullptr, TextSeek, TextClose};
  FILE *text = fopencookie(reader, "r", functions);
#endif
  if (!text) {
    delete reader;
    return file;
  }
  return text;
}
int gtasa_chdir(const char *path) { return chdir(ResolvePath(path).c_str()); }
int gtasa_mkdir(const char *path, mode_t mode) {
  return mkdir(ResolvePath(path).c_str(), mode);
}

} // extern "C"
