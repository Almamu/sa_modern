// Not PC's (#4427, wdatA; #6217): the Windows exes' choice of the user folder
// ("GTA San Andreas User Files") among its candidates, and the user files
// copied into it from the others. osw.cpp's InitUserDirectories, PC's, calls
// it once. Windows only, like the rest of src/Game/win/
#pragma once

#include <string>
#include <vector>

#include "../Core/dma.h"

class CUserFolder {
public:
  // a candidate folder: where it is, and whether it's a documents folder (the
  // one given when none can be written)
  struct Candidate {
    std::string m_Path;
    bool m_bDocuments;
  };

  // the candidates, in the order they're tried (#6217): the registry's
  // documents folder (PC's), the game's data folder (PC's fallback), the
  // shell's documents folder, the local application data folder. Each
  // documents folder is the "GTA San Andreas User Files" in it
  static std::vector<Candidate> GetCandidates();
  // the first candidate where the user folder can be made and a file written,
  // and isn't redirected into the VirtualStore: its index, or -1
  static int32 Choose(const std::vector<Candidate> &candidates);
  // the user files of every candidate but the chosen one copied into it, as
  // UserFolder.cpp says
  static void BringOver(const std::vector<Candidate> &candidates,
                        int32 chosen);

  // whether a file can be made in pFolder (made and deleted at once; nothing is
  // left), and when bRefuseVirtualised, the write isn't redirected into the
  // VirtualStore
  static bool CanWriteInFolder(const char *pFolder, bool bRefuseVirtualised);
  // whether pFolder's user folder fits with its "User Tracks" (the longest of
  // PC's folder names) in a MAX_PATH path, as #5507's check; then its name in
  // pUserFiles: pName appended to pFolder
  static bool UserFolderName(std::string *pUserFiles, const char *pFolder,
                             const char *pName);

private:
  // what a user file is, for BringOver
  enum eUserFileKind {
    USER_FILE_SAVE,   // GTASAsf<n>.b: a clash takes the next free number
    USER_FILE_FOLDER, // a file of Gallery, Screenshots, User Tracks or vector:
                      // a clash is renamed
    USER_FILE_SINGLE  // sa.ini, gta_sa.set, replay.rep: copied only if missing
  };

  static bool IsVirtualised();
  static bool IsInVirtualStore(const char *pPath);
  static bool FileExists(const std::string &path);
  static bool FolderExists(const std::string &path);
  static bool GetFileStamp(const std::string &path, uint64 *pSize,
                           uint64 *pTime);
  static bool SameBytes(const std::string &a, const std::string &b);
  static bool CopyNew(const std::string &from, const std::string &to);
  static std::string RecordLine(const std::string &path);
  static bool IsRecorded(const std::string &line);
  static void Record(const std::string &line);
  static bool BringFile(const std::string &from, const std::string &folder,
                        const std::string &name, eUserFileKind kind);
  static int32 BringFolder(const std::string &from, const std::string &to,
                             int32 depth);
  static int32 FreeSaveNumber(const std::string &folder);
  static int32 BringSettings(const std::vector<Candidate> &candidates,
                             int32 chosen, const char *pName);

  // BringOver's record of the files copied in (or found there already), so
  // that a later start copies none of them again: imported.txt's lines, and
  // its path
  static std::vector<std::string> ms_aRecord;
  static std::string ms_RecordPath;
};
