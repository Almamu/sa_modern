#include "PS2Disc.h"

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "FileMgr.h"
#include "UserSettings.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

// #5949: the player's own PS2 disc (PS2Disc.h).

char *InitUserDirectories(); // osw.cpp's (osw_linux.cpp's): the user folder

namespace {

// PAL v1.03's gta3.img (SLES-52541): its size, its entry count and the SHA-1 of
// its directory (the 8-byte header and the entries), which are enough to tell
// it from another release's and cost half a megabyte to read
const long kGta3ImgSize = 480456704;
const uint32_t kGta3ImgEntries = 16243;
const uint8_t kGta3ImgDirectorySha1[20] = {
    0x82, 0x01, 0x32, 0x88, 0x71, 0xcc, 0x7c, 0xe7, 0xf1, 0x64,
    0xa4, 0x5b, 0x9a, 0x0e, 0xe9, 0x2f, 0x77, 0x30, 0xce, 0xf1};
// a VER2 image's header and directory entry
const size_t kImgHeaderSize = 8;
const size_t kImgEntrySize = 32;

// the folder looked in when sa.ini names none, in the user folder and then the
// game's
const char kDefaultFolder[] = "ps2disc";
// where the fixed copies of the disc's files are, in the game's folder
const char kFixedFolder[] = "ps2";

bool searched = false;
bool ready = false;
std::string root;
std::string status;

// SHA-1 (FIPS 180-4), for the directory's check
struct Sha1 {
  uint32_t h[5] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
  uint8_t block[64];
  size_t used = 0;
  uint64_t bits = 0;

  static uint32_t Rotate(uint32_t value, int count) {
    return (value << count) | (value >> (32 - count));
  }

  void Compress() {
    uint32_t w[80];
    for (int i = 0; i < 16; i++)
      w[i] = (uint32_t)block[i * 4] << 24 | (uint32_t)block[i * 4 + 1] << 16 |
             (uint32_t)block[i * 4 + 2] << 8 | (uint32_t)block[i * 4 + 3];
    for (int i = 16; i < 80; i++)
      w[i] = Rotate(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; i++) {
      uint32_t f, k;
      if (i < 20) {
        f = (b & c) | (~b & d);
        k = 0x5a827999;
      } else if (i < 40) {
        f = b ^ c ^ d;
        k = 0x6ed9eba1;
      } else if (i < 60) {
        f = (b & c) | (b & d) | (c & d);
        k = 0x8f1bbcdc;
      } else {
        f = b ^ c ^ d;
        k = 0xca62c1d6;
      }
      uint32_t t = Rotate(a, 5) + f + e + k + w[i];
      e = d;
      d = c;
      c = Rotate(b, 30);
      b = a;
      a = t;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
  }

  void Add(const uint8_t *data, size_t size) {
    bits += (uint64_t)size * 8;
    while (size--) {
      block[used++] = *data++;
      if (used == sizeof(block)) {
        Compress();
        used = 0;
      }
    }
  }

  void Finish(uint8_t digest[20]) {
    uint64_t length = bits;
    uint8_t one = 0x80, zero = 0;
    Add(&one, 1);
    while (used != 56)
      Add(&zero, 1);
    for (int i = 7; i >= 0; i--) {
      block[used++] = (uint8_t)(length >> (i * 8));
    }
    Compress();
    for (int i = 0; i < 20; i++)
      digest[i] = (uint8_t)(h[i / 4] >> (24 - (i % 4) * 8));
  }
};

std::string Join(const std::string &folder, const char *name) {
  std::string path = folder;
  if (!path.empty() && path[path.size() - 1] != '/' &&
      path[path.size() - 1] != '\\')
    path += '/';
  path += name;
  return path;
}

bool IsAbsolute(const std::string &path) {
  return (!path.empty() && (path[0] == '/' || path[0] == '\\')) ||
         (path.size() > 1 && path[1] == ':');
}

// a folder in the game's folder, or one given relative to it, as an absolute
// path: the game changes its current folder (CFileMgr::SetDir) between the
// opens
std::string InGameFolder(const std::string &path) {
  const char *pRoot = CFileMgr::GetRootDirectory();
  if (IsAbsolute(path) || pRoot == nullptr || pRoot[0] == '\0')
    return path;
  return Join(pRoot, path.c_str());
}

bool Exists(const std::string &path) {
  FILE *file = fopen(path.c_str(), "rb");
  if (file == nullptr)
    return false;
  fclose(file);
  return true;
}

// why a folder isn't PAL v1.03's disc, or "" when it is
std::string Check(const std::string &folder) {
  FILE *file = fopen(Join(folder, "SYSTEM.CNF").c_str(), "rb");
  if (file == nullptr)
    return "it has no SYSTEM.CNF (is it the disc's top folder?)";
  char text[256] = {0};
  size_t got = fread(text, 1, sizeof(text) - 1, file);
  fclose(file);
  text[got] = '\0';
  if (strstr(text, "SLES_525.41") == nullptr)
    return "it isn't the PAL release's disc (SLES-52541)";
  if (strstr(text, "1.03") == nullptr)
    return "it isn't version 1.03 of the PAL release";

  std::string image = Join(folder, "MODELS/GTA3.IMG");
  file = fopen(image.c_str(), "rb");
  if (file == nullptr) {
    // the disc's second layer has the same file as GTA3_1.IMG
    return "it has no MODELS/GTA3.IMG";
  }
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  fseek(file, 0, SEEK_SET);
  uint8_t header[kImgHeaderSize];
  uint32_t entries = 0;
  bool readable = size == kGta3ImgSize &&
                  fread(header, 1, sizeof(header), file) == sizeof(header);
  if (readable)
    memcpy(&entries, header + 4, sizeof(entries));
  if (!readable || memcmp(header, "VER2", 4) != 0 ||
      entries != kGta3ImgEntries) {
    fclose(file);
    return "its MODELS/GTA3.IMG isn't PAL v1.03's (its size or entry count "
           "differs)";
  }
  std::vector<uint8_t> directory(entries * kImgEntrySize);
  readable =
      fread(directory.data(), 1, directory.size(), file) == directory.size();
  fclose(file);
  Sha1 sha1;
  sha1.Add(header, sizeof(header));
  sha1.Add(directory.data(), directory.size());
  uint8_t digest[20];
  sha1.Finish(digest);
  if (!readable || memcmp(digest, kGta3ImgDirectorySha1, sizeof(digest)) != 0)
    return "its MODELS/GTA3.IMG isn't PAL v1.03's (its directory differs)";

  return "";
}

void Search() {
  if (searched)
    return;
  searched = true;

  std::vector<std::string> candidates;
  char named[512] = {0};
  bool given =
      UserSettingsGetNamed("PS2Disc", named, sizeof(named)) && named[0] != '\0';
  if (given) {
    candidates.push_back(InGameFolder(named));
  } else {
    const char *user = InitUserDirectories();
    if (user != nullptr)
      candidates.push_back(Join(user, kDefaultFolder));
    candidates.push_back(InGameFolder(kDefaultFolder));
  }

  for (const std::string &folder : candidates) {
    std::string why = Check(folder);
    if (why.empty()) {
      root = folder;
      ready = true;
      status.clear();
      PortLogInfo("PS2 disc: %s, PAL v1.03 (#5949)\n", folder.c_str());
      return;
    }
    // a known folder that isn't there isn't worth a line: only the one sa.ini
    // names, or one that's there but wrong
    if (given || Exists(Join(folder, "SYSTEM.CNF"))) {
      status = folder;
      status += ": ";
      status += why;
      PortLogWarn("PS2 disc: %s isn't used: %s\n", folder.c_str(), why.c_str());
    }
  }
  if (status.empty())
    status = "no disc folder";
}

} // namespace

bool PS2DiscIsReady() {
  Search();
  return ready;
}

const char *PS2DiscRoot() {
  Search();
  return root.c_str();
}

const char *PS2DiscStatus() {
  Search();
  return status.c_str();
}

const char *PS2DiscPath(const char *pName, char *pBuffer, size_t size) {
  if (pName == nullptr ||
      strncmp(pName, PS2DISC_PREFIX, PS2DISC_PREFIX_LENGTH) != 0)
    return pName;

  const char *pRest = pName + PS2DISC_PREFIX_LENGTH;
  std::string fixed = Join(InGameFolder(kFixedFolder), pRest);
  std::string path;
  if (Exists(fixed))
    path = fixed;
  else if (PS2DiscIsReady())
    path = Join(root, pRest);
  else
    return pName; // nothing to open: the name itself isn't a file

  if (path.size() + 1 > size)
    return pName;
  memcpy(pBuffer, path.c_str(), path.size() + 1);
  return pBuffer;
}
