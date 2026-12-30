#include "text.h"
#include "../Core/FileMgr.h"
#include "../Core/Game.h"
#include "../Core/KeyGen.h"
#include "../Core/Timer.h"
#include "../FrontEnd/Frontend.h"
#include "Utf8.h"
#include "messages.h"
#include <new>
#include <stdio.h>
#include <string.h>
// the original's file works out Camera.h and handlingMgr.h's constants at
// startup (8533a0-853440, #383)
#include "../Core/Camera.h"
#include "../Vehicles/handlingMgr.h"

// Android's, in its order
CText TheText;

// Not PC's (#5865, docs/fonts.md): a table's text, PC's bytes (its font's
// codes), as UTF-8, its keys' offsets moved with it. Before CKeyArray::Update,
// while the keys hold offsets
static void ConvertTableToUtf8(CKeyArray &Keys, CData &Data) {
  if (!Data.pBuffer || Data.Count <= 0)
    return;
  // a byte becomes at most 2 (Latin-1)
  char *pNew = new char[Data.Count * 2 + 1];
  Int32 *pOffsets = new Int32[Data.Count + 1];
  Int32 n = 0;
  for (Int32 i = 0; i < Data.Count; i++) {
    pOffsets[i] = n;
    UInt8 b = (UInt8)Data.pBuffer[i];
    if (b < 0x80) {
      pNew[n++] = (char)b;
    } else {
      uint32 u = GxtCodeToUnicode(b);
      n += Utf8Encode(u ? u : ' ', &pNew[n]);
    }
  }
  pOffsets[Data.Count] = n;
  for (UInt32 k = 0; k < Keys.Count; k++) {
    u_native offset = (u_native)Keys.pBuffer[k].pData;
    if (offset <= (u_native)Data.Count)
      Keys.pBuffer[k].pData =
          reinterpret_cast<char *>(static_cast<u_native>(pOffsets[offset]));
  }
  delete[] pOffsets;
  delete[] Data.pBuffer;
  Data.pBuffer = pNew;
  Data.Count = n;
}
char gGxtString[GXT_STRING_LENGTH];
char gGxtString2[GXT_STRING_LENGTH];
char GxtErrorString[GXT_ERROR_STRING_LENGTH];

// The numbers left bare in this file (#4452): the upper-case tables cover the
// characters 128 to 255 (hence `C - 128`), GxtCharToAscii's runs map the GXT
// font's accented letters back to Latin-1, and the Filename and CheckName
// buffers are sized for the GXT file names and a mission's 8-character table
// name; Android's text.cpp has the same literals

// libGTASA's order (DWARF: UpperCaseTable 521, FrenchUpperCaseTable 531), which
// the original's .data has too (8d3038, 8d30b8); Android's text has them the
// other way round
static unsigned char UpperCaseTable[128] = {
    128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142,
    143, 144, 145, 146, 147, 148, 149, 150, 128, 129, 130, 131, 132, 133, 134,
    135, 136, 137, 138, 139, 140, 141, 142, 143, 144, 145, 146, 147, 148, 149,
    173, 173, 175, 176, 177, 178, 179, 180, 181, 182, 183, 184, 185, 186, 187,
    188, 189, 190, 191, 192, 193, 194, 195, 196, 197, 198, 199, 200, 201, 202,
    203, 204, 205, 206, 207, 208, 209, 210, 211, 212, 213, 214, 215, 216, 217,
    218, 219, 220, 221, 222, 223, 224, 225, 226, 227, 228, 229, 230, 231, 232,
    233, 234, 235, 236, 237, 238, 239, 240, 241, 242, 243, 244, 245, 246, 247,
    248, 249, 250, 251, 252, 253, 254, 255,
};

static unsigned char FrenchUpperCaseTable[128] = {
    128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142,
    143, 144, 145, 146, 147, 148, 149, 150, 65,  65,  65,  65,  132, 133, 69,
    69,  69,  69,  73,  73,  73,  73,  79,  79,  79,  79,  85,  85,  85,  85,
    173, 173, 175, 176, 177, 178, 179, 180, 181, 182, 183, 184, 185, 186, 187,
    188, 189, 190, 191, 192, 193, 194, 195, 196, 197, 198, 199, 200, 201, 202,
    203, 204, 205, 206, 207, 208, 209, 210, 211, 212, 213, 214, 215, 216, 217,
    218, 219, 220, 221, 222, 223, 224, 225, 226, 227, 228, 229, 230, 231, 232,
    233, 234, 235, 236, 237, 238, 239, 240, 241, 242, 243, 244, 245, 246, 247,
    248, 249, 250, 251, 252, 253, 254, 255,
};

bool8 CKeyArray::Load(const UInt32 Bytes, s_native FileId,
                      UInt32 *pNumCharsRead, bool8 LoadFromMemoryCard) {
  Int32 C;

  // the ports' (#4421): the file's entries are PC's 8 bytes, a 32-bit offset
  // and the key, where CKeyEntry is wider; read as such and widened entry by
  // entry, as Android's arm64 build does
  UInt32 Entry[2];

  Count = Bytes / sizeof(Entry);

  pBuffer = new CKeyEntry[Count];

  for (C = 0; (UInt32)C < Count; C++) {
    if (CFileMgr::Read(FileId, reinterpret_cast<char *>(Entry),
                       sizeof(Entry)) != sizeof(Entry))
      return false;

    pBuffer[C].pData =
        reinterpret_cast<char *>(static_cast<u_native>(Entry[0]));
    pBuffer[C].TextHashKey = Entry[1];
    *pNumCharsRead += sizeof(Entry);
  }

  return true;
}

void CKeyArray::Unload() {
  if (pBuffer) {
    delete[] pBuffer;
    pBuffer = nullptr;
  }

  Count = 0;
}

void CKeyArray::Update(char *pDataBuffer) {
  UInt32 I = 0;

  CKeyEntry *p;
  for (p = pBuffer; I < Count; I++, p++) {
    // pData holds the entry's offset into the data until here
    p->pData = pDataBuffer + reinterpret_cast<u_native>(p->pData);
  }
}

char *CKeyArray::Search(const Char *pSearchKey, Bool8 *bFoundTheText) {
  UInt32 hash_key = CKeyGen::GetUppercaseKey(pSearchKey);
  CKeyEntry *pFound = BinarySearch(hash_key, pBuffer, 0, Count - 1);

  if (pFound == nullptr) {
    *bFoundTheText = false;
    return nullptr;
  }

  *bFoundTheText = true;
  return pFound->pData;
}

CKeyEntry *CKeyArray::BinarySearch(const UInt32 hash_key, CKeyEntry *pBuffer,
                                   Int16 StartIndex, Int16 EndIndex) {
  UInt16 MiddleIndex;

  while (StartIndex <= EndIndex) {
    MiddleIndex = (StartIndex + EndIndex) / 2;

    if (pBuffer[MiddleIndex].TextHashKey == hash_key) {
      return &pBuffer[MiddleIndex];
    } else if (hash_key <= pBuffer[MiddleIndex].TextHashKey) {
      EndIndex = MiddleIndex - 1;
    } else {
      StartIndex = MiddleIndex + 1;
    }
  }

  return nullptr;
}

bool8 CData::Load(const UInt32 Bytes, s_native FileId, UInt32 *pNumCharsRead,
                  bool8 LoadFromMemoryCard) {
  Int32 C;
  Int32 SizeRead;
  Char CharacterFromFile;

  Count = Bytes;

  pBuffer = new char[Bytes];

  for (C = 0; (UInt32)C < Bytes; C++) {
    if (!LoadFromMemoryCard)
      SizeRead = CFileMgr::Read(FileId, &CharacterFromFile, 1);

    if (SizeRead != 1)
      return false;

    pBuffer[C] = CharacterFromFile;
    (*pNumCharsRead)++;
  }

  return true;
}

void CData::Unload() {
  if (pBuffer) {
    delete[] pBuffer;
    pBuffer = nullptr;
  }

  Count = 0;
}

// libGTASA's DWARF declares these locals at function scope (467-471); mobile
// reads the table in one call, so the per-byte loop below is PC's. Its counter,
// character and value are the DWARF's loop2, CharacterFromFile and check_value,
// which their types pick out one to one; UInt32AsCharacters and SizeRead are
// unused here
void CMissionTextOffsets::Load(const UInt32 Bytes, s_native FileId,
                               UInt32 *pNumCharsRead, int32 ActualFileSize) {
  UInt32 loop;
  UInt16 loop2;
  UInt32 NumOfEntries, check_value;
  Char CharacterFromFile;

  NumOfEntries = Bytes / sizeof(MissionTextOffset);

  for (loop = 0; loop < NumOfEntries; loop++) {
    MissionTextOffset *pEntry = &OffsetEntries[loop];
    char *pDest = pEntry->KeyStem;
    for (loop2 = 0; loop2 < MISSION_TEXT_NAME_LENGTH; loop2++) {
      CFileMgr::Read(FileId, &CharacterFromFile, 1);
      *pDest = CharacterFromFile;
      (*pNumCharsRead)++;
      pDest++;
    }

    pDest = reinterpret_cast<char *>(&check_value);
    for (loop2 = 0; loop2 < 4; loop2++) // check_value's 4 bytes
    {
      CFileMgr::Read(FileId, pDest, 1);
      (*pNumCharsRead)++;
      pDest++;
    }

    pEntry->Offset = check_value;
  }

  NumberOfEntries = NumOfEntries;
}

char CText::GetUpperCase(const char C) {
  switch (LanguageCode) {
  case 'e':
    if (C >= 'a' && C <= 'z')
      return C - ('a' - 'A');
    break;
  case 'f':
    if (C >= 'a' && C <= 'z')
      return C - ('a' - 'A');
    if (C >= 128 && C <= 255)
      return FrenchUpperCaseTable[C - 128];
    break;
  case 'g':
  case 'i':
  case 's':
    if (C >= 'a' && C <= 'z')
      return C - ('a' - 'A');
    if (C >= 128 && C <= 255)
      return UpperCaseTable[C - 128];
    break;
  }

  return C;
}

// Not PC's (#5865): the text is UTF-8, which is what the callers want (the
// stats page, the CD error's text), so it's copied as it is. PC mapped its
// font's codes (0x80-0xcf) back to Latin-1 here, a run at a time, '#' for the
// rest
char *GxtCharToAscii(char *pInString, UInt8 amount_to_shift) {
  char *pU = pInString;
  static char aStr[GXT_ASCII_STRING_LENGTH];
  Int32 I = 0;

  if (amount_to_shift > 0)
    pU += amount_to_shift;

  while (pU && I < GXT_ASCII_STRING_LENGTH - 1 && *pU != 0)
    aStr[I++] = *pU++;

  aStr[I] = 0;
  return aStr;
}

// (fix, #5982) PC put a space in place of every byte from 127 (DEL) up, its
// font's codes: with the text in UTF-8 (#5865) that blanked every character
// outside ASCII, a Russian text's whole month in the save list's dates
// (C_PcSave::CheckSlot, its only caller, which shows it and saves nothing of
// it). DEL alone is replaced now, and UTF-8's bytes are kept. PC's loop also
// wrote its terminator one past aStr's end with a string of 256 or more
char *GxtCharToAsciiForSaveLoad(char *pInString) {
  char *pU = pInString;
  static char aStr[GXT_ASCII_STRING_LENGTH];
  Int32 I = 0;

  while (pU && I < GXT_ASCII_STRING_LENGTH - 1 && *pU != 0) {
    if (*pU == 127 || *pU == '/' || *pU == '*' ||
        *pU == '?') // DEL, and what a file name can't hold
      aStr[I] = ' ';
    else
      aStr[I] = *pU;

    pU++;
    I++;
  }

  aStr[I] = 0;
  return aStr;
}

void TextCopy(char *pOutStr, const char *pInStr) {
  while (*pInStr) {
    *pOutStr = *pInStr;
    pInStr++;
    pOutStr++;
  }

  *pOutStr = 0;
}

bool8 CText::ReadChunkHeader(ChunkHeader *pHead, s_native FileId,
                             UInt32 *pNumCharsRead, bool8 LoadFromMemoryCard) {
  Char CharacterFromFile;
  UInt32 loop;
  Int32 SizeRead;

  for (loop = 0; loop < sizeof(ChunkHeader); loop++) {
    if (!LoadFromMemoryCard)
      SizeRead = CFileMgr::Read(FileId, &CharacterFromFile, 1);

    if (SizeRead != 1)
      return false;

    reinterpret_cast<char *>(pHead)[loop] = CharacterFromFile;
    (*pNumCharsRead)++;
  }

  return true;
}

void CText::Load(bool8 bKeepMissionText) {
  ChunkHeader Head = {}; // (a header that isn't read is an empty one)
  Char Filename[18];
  Bool8 bReadKeyChunk, bReadTextChunk;
  UInt32 IgnoreLoop;
  UInt32 NumOfCharactersRead;
  Char CharacterFromFile;
  UInt16 TempUInt16;

  bReadKeyChunk = false;
  bReadTextChunk = false;
  bUsesMultipleTextChunks = false;

  Unload(bKeepMissionText);

  CFileMgr::SetDir("TEXT");

  switch (FrontEndMenuManager.m_PrefsLanguage) {
  case LANGUAGE_ENGLISH:
    sprintf(Filename, "AMERICAN.GXT");
    break;
  case LANGUAGE_FRENCH:
    sprintf(Filename, "FRENCH.GXT");
    break;
  case LANGUAGE_GERMAN:
    sprintf(Filename, "GERMAN.GXT");
    break;
  case LANGUAGE_ITALIAN:
    sprintf(Filename, "ITALIAN.GXT");
    break;
  case LANGUAGE_SPANISH:
    sprintf(Filename, "SPANISH.GXT");
    break;
  }

  s_native FileId = CFileMgr::OpenFile(Filename, "rb");

  // PC reads the language's GXT without checking it opened: a language whose
  // file isn't in text\ crashes in the first read of the null FILE. The US
  // release has american.gxt and spanish.gxt only, so a gta_sa.set saved by a
  // European copy in French, German or Italian crashes it at start. English
  // then, and m_PrefsLanguage with it, so LoadMissionText, the menu and
  // CLocalisation follow the text in use (and sa.ini saves it)
  if (!FileId && FrontEndMenuManager.m_PrefsLanguage != LANGUAGE_ENGLISH) {
    FrontEndMenuManager.m_PrefsLanguage = LANGUAGE_ENGLISH;
    sprintf(Filename, "AMERICAN.GXT");
    FileId = CFileMgr::OpenFile(Filename, "rb");
  }

  CFileMgr::Read(FileId, reinterpret_cast<char *>(&TempUInt16), sizeof(UInt16));
  CFileMgr::Read(FileId, reinterpret_cast<char *>(&TempUInt16), sizeof(UInt16));
  // the characters' size (#5865): UTF-8, or PC's bytes, converted below
  bTextIsUtf8 = TempUInt16 == GXT_CHARACTER_BITS_UTF8;

  NumOfCharactersRead = GXT_HEADER_SIZE;

  while (!bReadKeyChunk || !bReadTextChunk) {
    ReadChunkHeader(&Head, FileId, &NumOfCharactersRead, false);

    if (Head.Size != 0) {
      if (strncmp(Head.Type, "TABL", sizeof(Head.Type)) == 0) {
        MissionTextOffsets.Load(Head.Size, FileId, &NumOfCharactersRead,
                                GXT_MAIN_FILE_SIZE);
        bUsesMultipleTextChunks = true;
      } else if (strncmp(Head.Type, "TKEY", sizeof(Head.Type)) == 0) {
        KeyArray.Load(Head.Size, FileId, &NumOfCharactersRead, false);
        bReadKeyChunk = true;
      } else if (strncmp(Head.Type, "TDAT", sizeof(Head.Type)) == 0) {
        Data.Load(Head.Size, FileId, &NumOfCharactersRead, false);
        bReadTextChunk = true;
      } else {
        for (IgnoreLoop = 0; IgnoreLoop < Head.Size; IgnoreLoop++) {
          CFileMgr::Read(FileId, &CharacterFromFile, 1);
          NumOfCharactersRead++;
        }
      }
    }
  }

  if (!bTextIsUtf8)
    ConvertTableToUtf8(KeyArray, Data);
  KeyArray.Update(Data.pBuffer);

  CFileMgr::CloseFile(FileId);

  strcpy(LoadedCDErrorText, GxtCharToAscii(TheText.Get("CDERROR"), 0));
  bTextIsLoaded = true;

  CFileMgr::SetDir("");

  if (!bKeepMissionText && CGame::bMissionPackGame) {
    while (!bMissionTextIsLoaded && CGame::bMissionPackGame > 0) {
      if (FrontEndMenuManager.CheckMissionPackValidMenu()) {
        CTimer::Suspend();
        LoadMissionPackText();
        CFileMgr::SetDir("");
        CTimer::Resume();
      }
    }
  }
}

// A fix of PC's own bug (#4427, GTA_FIXES: the wiki's Fixes page).
// LoadMissionPackText and LoadMissionText keep the mission title's big-message
// rows (ClearAllMessagesDisplayedByGame(true)) and then free the mission text
// those messages may point into: a side mission's end message ("Taxi mission
// over", "Paramedic mission ended") is still up when the next one loads its
// text. CMessages::Display then reads the freed block every frame until the
// message's time is up, and InsertNumberInString and
// InsertPlayerControlKeysInString copy it, unbounded, into their 400-byte stack
// buffers. PC's heap mostly leaves the old text in place, so PC shows the old
// message to its end; a heap that reuses or scribbles on freed blocks (glibc
// with MALLOC_PERTURB_, ASan) overruns the stack. The kept messages are copied
// out of the block before it goes, so they show what PC shows, for as long
static char KeptBigMessageText[NUM_BIG_MESSAGE_ROWS]
                              [CMessages::MAX_NUM_BIG_MESSAGES][2]
                              [MAX_MESSAGE_LENGTH];

static void CopyBigMessagesOutOfMissionText(char *pMissionText,
                                            Int32 MissionTextSize) {
  for (Int32 Row = 0; Row < NUM_BIG_MESSAGE_ROWS; Row++) {
    for (Int32 Slot = 0; Slot < CMessages::MAX_NUM_BIG_MESSAGES; Slot++) {
      CQueuedMessage &Message = CMessages::BIGMessages[Row][Slot];
      char **ppText[2] = {&Message.pMessage, &Message.pShortMessage};

      for (Int32 Which = 0; Which < 2; Which++) {
        char *pText = *ppText[Which];
        if (pText != nullptr && pMissionText != nullptr &&
            pText >= pMissionText && pText < pMissionText + MissionTextSize) {
          CMessages::GxtStringCopy(KeptBigMessageText[Row][Slot][Which], pText,
                                   MAX_MESSAGE_LENGTH);
          *ppText[Which] = KeptBigMessageText[Row][Slot][Which];
        }
      }
    }
  }
}

void CText::LoadMissionPackText() {
  // Found, MissionTextIndexToLoad and ReadTextDataFromMemoryCard are unused:
  // libGTASA's DWARF (1249, 1252, 1257; const 0, -1, 0)
  ChunkHeader Head = {}; // (a header that isn't read is an empty one)
  Bool8 bReadKeyChunk, bReadTextChunk;
  Char Filename[50];
  UInt32 IgnoreLoop;
  UInt32 NumOfCharactersRead;
  Char CharacterFromFile;
  UInt16 TempUInt16;

  CMessages::ClearAllMessagesDisplayedByGame(true);

  CFileMgr::SetDir("");

  CopyBigMessagesOutOfMissionText(MissionTextData.pBuffer,
                                  MissionTextData.Count);
  MissionTextKeyArray.Unload();
  MissionTextData.Unload();

  bMissionTextIsLoaded = false;
  bReadKeyChunk = false;
  bReadTextChunk = false;
  memset(LoadedMissionTextName, 0, sizeof(LoadedMissionTextName));

  CFileMgr::SetDirMyDocuments();
  sprintf(Filename, "MPACK//MPACK%d//TEXT.GXT", CGame::bMissionPackGame);
  s_native FileId = CFileMgr::OpenFile(Filename, "rb");

  if (FileId <= 0) {
    bMissionTextIsLoaded = false;
    return;
  }

  if (CFileMgr::Read(FileId, reinterpret_cast<char *>(&TempUInt16),
                     sizeof(UInt16)) != sizeof(UInt16)) {
    bMissionTextIsLoaded = false;
    return;
  }

  if (CFileMgr::Read(FileId, reinterpret_cast<char *>(&TempUInt16),
                     sizeof(UInt16)) != sizeof(UInt16)) {
    bMissionTextIsLoaded = false;
    return;
  }
  // the pack's own characters' size (#5865)
  bool8 bPackIsUtf8 = TempUInt16 == GXT_CHARACTER_BITS_UTF8;

  NumOfCharactersRead = GXT_HEADER_SIZE;

  while (!bReadKeyChunk || !bReadTextChunk) {
    if (!ReadChunkHeader(&Head, FileId, &NumOfCharactersRead, false)) {
      bMissionTextIsLoaded = false;
      return;
    }

    if (Head.Size != 0) {
      if (strncmp(Head.Type, "TKEY", sizeof(Head.Type)) == 0) {
        MissionTextKeyArray.Load(Head.Size, FileId, &NumOfCharactersRead,
                                 false);
        bReadKeyChunk = true;
      } else if (strncmp(Head.Type, "TDAT", sizeof(Head.Type)) == 0) {
        MissionTextData.Load(Head.Size, FileId, &NumOfCharactersRead, false);
        bReadTextChunk = true;
      } else {
        for (IgnoreLoop = 0; IgnoreLoop < Head.Size; IgnoreLoop++) {
          if (CFileMgr::Read(FileId, &CharacterFromFile, 1) != 1) {
            bMissionTextIsLoaded = false;
            return;
          }
          NumOfCharactersRead++;
        }
      }
    }
  }

  if (!bPackIsUtf8)
    ConvertTableToUtf8(MissionTextKeyArray, MissionTextData);
  MissionTextKeyArray.Update(MissionTextData.pBuffer);

  strcpy(LoadedMissionTextName, "MPNAME");

  bMissionTextIsLoaded = true;
}

void CText::GetNameOfLoadedMissionText(char *pStringToFill) {
  strcpy(pStringToFill, LoadedMissionTextName);
}

void CText::LoadMissionText(char *pMissionTextStem) {
  if (CGame::bMissionPackGame)
    return;

  ChunkHeader Head = {}; // (a header that isn't read is an empty one)
  UInt16 loop;
  Bool8 Found;
  Bool8 bReadKeyChunk, bReadTextChunk;
  Char Filename[18];
  UInt16 string_length1, string_length2;
  Int16 MissionTextIndexToLoad;
  UInt32 IgnoreLoop;
  UInt32 NumOfCharactersRead;
  Char CharacterFromFile;
  Char CheckName[10];

  CMessages::ClearAllMessagesDisplayedByGame(true);
  CopyBigMessagesOutOfMissionText(MissionTextData.pBuffer,
                                  MissionTextData.Count);

  MissionTextKeyArray.Unload();
  MissionTextData.Unload();

  bMissionTextIsLoaded = false;
  bReadKeyChunk = false;
  bReadTextChunk = false;
  for (loop = 0; loop < MISSION_TEXT_NAME_LENGTH; loop++)
    LoadedMissionTextName[loop] = 0;

  Found = false;
  loop = 0;
  string_length1 = (UInt16)strlen(pMissionTextStem);
  while (loop < MissionTextOffsets.NumberOfEntries && Found == false) {
    string_length2 =
        (UInt16)strlen(MissionTextOffsets.OffsetEntries[loop].KeyStem);
    if (string_length1 == string_length2 &&
        strncmp(MissionTextOffsets.OffsetEntries[loop].KeyStem,
                pMissionTextStem, string_length1) == 0) {
      Found = true;
    } else {
      loop++;
    }
  }

  if (Found) {
    CFileMgr::SetDir("TEXT");

    switch (FrontEndMenuManager.m_PrefsLanguage) {
    case LANGUAGE_ENGLISH:
      sprintf(Filename, "AMERICAN.GXT");
      break;
    case LANGUAGE_FRENCH:
      sprintf(Filename, "FRENCH.GXT");
      break;
    case LANGUAGE_GERMAN:
      sprintf(Filename, "GERMAN.GXT");
      break;
    case LANGUAGE_ITALIAN:
      sprintf(Filename, "ITALIAN.GXT");
      break;
    case LANGUAGE_SPANISH:
      sprintf(Filename, "SPANISH.GXT");
      break;
    }

    MissionTextIndexToLoad = loop;

    Int32 SeekPosition;

    CTimer::Suspend();

    SeekPosition =
        MissionTextOffsets.OffsetEntries[MissionTextIndexToLoad].Offset;

    s_native FileId = CFileMgr::OpenFile(Filename, "rb");

    CFileMgr::Seek(FileId, SeekPosition, 0);

    NumOfCharactersRead = 0;

    for (IgnoreLoop = 0; IgnoreLoop < MISSION_TEXT_NAME_LENGTH; IgnoreLoop++) {
      CFileMgr::Read(FileId, &CheckName[IgnoreLoop], 1);
      NumOfCharactersRead++;
    }

    // (PC compared the name read with the stem here, and ignored the result)

    while (!bReadKeyChunk || !bReadTextChunk) {
      ReadChunkHeader(&Head, FileId, &NumOfCharactersRead, false);

      if (Head.Size != 0) {
        if (strncmp(Head.Type, "TKEY", sizeof(Head.Type)) == 0) {
          MissionTextKeyArray.Load(Head.Size, FileId, &NumOfCharactersRead,
                                   false);
          bReadKeyChunk = true;
        } else if (strncmp(Head.Type, "TDAT", sizeof(Head.Type)) == 0) {
          MissionTextData.Load(Head.Size, FileId, &NumOfCharactersRead, false);
          bReadTextChunk = true;
        } else {
          for (IgnoreLoop = 0; IgnoreLoop < Head.Size; IgnoreLoop++) {
            CFileMgr::Read(FileId, &CharacterFromFile, 1);
            NumOfCharactersRead++;
          }
        }
      }
    }

    if (!bTextIsUtf8)
      ConvertTableToUtf8(MissionTextKeyArray, MissionTextData);
    MissionTextKeyArray.Update(MissionTextData.pBuffer);

    CFileMgr::CloseFile(FileId);
    CTimer::Resume();
    CFileMgr::SetDir("");

    strcpy(LoadedMissionTextName, pMissionTextStem);

    bMissionTextIsLoaded = true;
  }
}

void CText::Unload(bool8 bKeepMissionText) {
  UInt16 loop;
  CMessages::ClearAllMessagesDisplayedByGame(false);

  KeyArray.Unload();
  Data.Unload();

  bTextIsLoaded = false;

  if (!bKeepMissionText) {
    MissionTextKeyArray.Unload();
    MissionTextData.Unload();

    bMissionTextIsLoaded = false;
    for (loop = 0; loop < MISSION_TEXT_NAME_LENGTH; loop++)
      LoadedMissionTextName[loop] = 0;
  }
}

char *CText::Get(const char *Ident) {
  char *pReturnText;
  Bool8 Found = false;
  char ErrorString[GXT_ERROR_STRING_LENGTH];

  if (Ident[0] == ' ' || Ident[0] == 0) {
    sprintf(ErrorString, "");
    memcpy(GxtErrorString, ErrorString, sizeof(GxtErrorString));
    return GxtErrorString;
  }

  pReturnText = KeyArray.Search(Ident, &Found);

  if (Found)
    return pReturnText;

  if ((CGame::bMissionPackGame && bMissionTextIsLoaded) ||
      (bUsesMultipleTextChunks && bMissionTextIsLoaded)) {
    pReturnText = MissionTextKeyArray.Search(Ident, &Found);
    if (Found)
      return pReturnText;
  }

  sprintf(ErrorString, "");
  memcpy(GxtErrorString, ErrorString, sizeof(GxtErrorString));
  return GxtErrorString;
}

CText::CText() {
  bMissionTextIsLoaded = false;
  bUsesMultipleTextChunks = false;
  bTextIsUtf8 = false;
  LanguageCode = 'e';
  for (UInt16 loop = 0; loop < MISSION_TEXT_NAME_LENGTH; loop++)
    LoadedMissionTextName[loop] = 0;

  for (Int32 i = 0; i < GXT_ERROR_STRING_LENGTH; i++)
    GxtErrorString[i] = 0;
}

CText::~CText() {}
