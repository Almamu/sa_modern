// PC's bank loader file, named after libGTASA's AEPCBankLoader.cpp: that unit
// and AEPCTrackLoader.cpp are PC-only, with no code and only the C library's
// types in their DWARF. The original's objects are in case-insensitive
// alphabetical order within a folder, code and .rdata alike. This object's code
// (4dfb10-4e0930) and strings (85f118-85f178) sit between
// AEGlobalWeaponAudioEntity.cpp's and AEPedAudioEntity.cpp's, where those two
// units sort, and AEBankLoader.cpp's own slot, after AEAudioUtility.cpp's, is
// empty. The one object interleaves what Android splits between
// AEBankLoader.cpp and AEMP3BankLoader.cpp, so all those functions are here, in
// the original's order (#3751, docs/symptoms/2026-11-22-0700-*). The class
// names are Android's, as PC's aren't known: the PC units have no code, and the
// exe names no loader class.
#include <stdio.h>
#include <string.h>

#include "../Core/FileMgr.h"
#include "../IOP/cdstream/CdStream.h"
#include "../RwStuff/MemoryMgr.h"
#include "../skeleton/platform.h" // psFatalErrorMessage (#5713)
#include "AEAudioUtility.h"
#include "AEMP3BankLoader.h"

// The numbers left bare in this file (#4452): a lone sound's first 4 sectors,
// the headroom's hundredths, the sectors' >> 11 (CDSTREAM_SECTOR_SIZE's 2048,
// as shifts) and the pak file name's buffer

CAEMP3BankLoader::CAEMP3BankLoader() {
  m_bInitialised = false;
  m_nStreamChannel = BANK_CDSTREAM_CHANNEL;
}

CAEMP3BankLoader::~CAEMP3BankLoader() {
  if (m_bInitialised) {
    delete[] m_pBankSlotData;
    CMemoryMgr::Free(m_pBankBuffer);
    delete[] m_pBankLookupData;
    delete[] m_pPakFileHandles;
  }
}

void CAEBankLoader::InitialiseBankRequests() {
  for (int i = 0; i < BANK_MAX_REQUESTS; i++) {
    m_aRequests[i].Bank = -1;
    m_aRequests[i].BankSlot = -1;
    m_aRequests[i].Sound = -1;
    m_aRequests[i].pBankSlot = nullptr;
    m_aRequests[i].Status = BANK_REQUEST_FREE;
  }

  m_nOldestRequest = 0;
  m_nNumRequests = 0;
  m_nNextRequest = 0;
}

void CAEBankLoader::CalculateBankSlotAddresses() {
  UInt32 Address = 0;

  for (int i = 0; i < m_nBankSlotCount; i++) {
    m_pBankSlotData[i].SRAMAddress = Address;
    Address += m_pBankSlotData[i].NumBytes;
  }
}

Bool8 CAEBankLoader::LoadBankLookupFile() {
  UInt32 dwBytesRead, dwFileSize;
  s_native hFile = CFileMgr::OpenFile("AUDIO\\CONFIG\\BANKLKUP.DAT", "rb");

  if (hFile <= 0)
    return false;

  dwFileSize = CFileMgr::GetTotalSize(hFile);

  if (dwFileSize <= 0) {
    CFileMgr::CloseFile(hFile);
    return false;
  }

  m_nBankCount = (Int16)(dwFileSize / sizeof(tBankLookup));
  m_pBankLookupData = new tBankLookup[m_nBankCount];

  dwBytesRead = CFileMgr::Read(
      hFile, reinterpret_cast<char *>(m_pBankLookupData), dwFileSize);

  if (dwFileSize != dwBytesRead) {
    delete[] m_pBankLookupData;
    m_pBankLookupData = nullptr;
    CFileMgr::CloseFile(hFile);
    return false;
  }

  CFileMgr::CloseFile(hFile);

  return true;
}

Bool8 CAEBankLoader::LoadSFXPakLookupFile() {
  UInt32 dwBytesRead, dwFileSize;
  char Filename[128];

  s_native hFile = CFileMgr::OpenFile("AUDIO\\CONFIG\\PAKFILES.DAT", "rb");

  if (hFile <= 0)
    return false;

  dwFileSize = CFileMgr::GetTotalSize(hFile);
  if (dwFileSize <= 0) {
    CFileMgr::CloseFile(hFile);
    return false;
  }

  m_nSfxPakCount = (Int16)(dwFileSize / sizeof(tSfxPackFile));
  m_pSfxPakLookupData = new tSfxPackFile[m_nSfxPakCount];

  dwBytesRead = CFileMgr::Read(
      hFile, reinterpret_cast<char *>(m_pSfxPakLookupData), dwFileSize);

  CFileMgr::CloseFile(hFile);

  if (dwFileSize != dwBytesRead) {
    delete[] m_pSfxPakLookupData;
    m_pSfxPakLookupData = nullptr;
    return false;
  }

  m_pPakFileHandles = new int32[m_nSfxPakCount];

  for (int i = 0; i < m_nSfxPakCount; i++) {
    strcpy(Filename, "AUDIO\\SFX\\");
    strcat(Filename, m_pSfxPakLookupData[i].BaseFilename);
    m_pPakFileHandles[i] = CdStreamOpen(Filename, false);
    // Fix (#5713): a pak that can't be opened is an error. PC kept
    // CdStreamOpen's 0 as its handle, so its banks were read from the first
    // image's offsets (CdStreamOpen now returns -1 for a failure, CdStream.h)
    if (m_pPakFileHandles[i] == -1) {
      char text[512];
      snprintf(text, sizeof(text),
               "The game's sound file %s can't be opened (is it "
               "missing?).\n\nCheck the game's files (or copy "
               "them again).",
               Filename);
      psFatalErrorMessage(text);
    }
  }

  delete[] m_pSfxPakLookupData;
  m_pSfxPakLookupData = nullptr;

  return true;
}

char *CAEBankLoader::GetBankSlotBuffer(UInt16 BankSlotID, UInt32 *pNumBytes) {
  if (!m_bInitialised)
    return nullptr;

  if (BankSlotID >= m_nBankSlotCount) {
    *pNumBytes = 0;
    return nullptr;
  }

  *pNumBytes = m_pBankSlotData[BankSlotID].NumBytes;
  return m_pBankSlotData[BankSlotID].SRAMAddress + m_pBankBuffer;
}

void CAEBankLoader::readAudioStreams() {
  // A fix of PC's own race (#4677, GTA_FIXES: docs/decompiling.md): the
  // requests share one CD stream channel, and PC asks for its status again at
  // each request, in slot order. Two requests for the same bank slot can then
  // end in the wrong order: the loading tune's half, asked for first (slot 5,
  // request 4), waits in state 3 for the channel while the weapons bank
  // (request 13) reads; that read ends between request 4's look and request
  // 13's, so the bank is copied first and the tune's half after it, over the
  // slot's Bank. CAudioEngine::InitialisePostLoading then waits for the weapons
  // bank for good (4 of 14 headless x86-64 loads of a save; PC has the same
  // race, rarer at its speed). Here the channel's status is read once per pass
  // and is busy after a read starts in it, and the requests are served oldest
  // first (from the next free one, m_nNextRequest, round the ring), so a slot's
  // requests end in the order they were made.
  int ChannelStatus = CdStreamGetStatus(m_nStreamChannel);

  for (int Age = 0; Age < BANK_MAX_REQUESTS; Age++) {
    int i = (m_nNextRequest + Age) % BANK_MAX_REQUESTS;
    tBankRequest *pRequest = &m_aRequests[i];

    switch (pRequest->Status) {
    case BANK_REQUEST_READING_SOUND:
      if (ChannelStatus == 0 && pRequest->Sound != -1) {
        memcpy(pRequest->pBankSlot->SRAMAddress + m_pBankBuffer,
               pRequest->pData, pRequest->NumBytes);
        m_pBankSlotData[pRequest->BankSlot].Bank = pRequest->Bank;
        m_pBankSlotData[pRequest->BankSlot].Sounds[pRequest->Sound].BankOffset =
            0;
        m_pBankSlotData[pRequest->BankSlot]
            .Sounds[(pRequest->Sound + 1) % SFX_BANK_MAX_SOUNDS]
            .BankOffset = pRequest->NumBytes;
        m_aBankSlotSounds[pRequest->BankSlot] = pRequest->Sound;
        CMemoryMgr::Free(pRequest->pBuffer);
        pRequest->Bank = -1;
        pRequest->BankSlot = -1;
        pRequest->Sound = -1;
        pRequest->pBuffer = nullptr;
        pRequest->Status = BANK_REQUEST_FREE;
        m_nNumRequests--;
        if (m_nOldestRequest == i)
          m_nOldestRequest = (m_nOldestRequest + 1) % BANK_MAX_REQUESTS;
      }
      break;
    case BANK_REQUEST_READING:
      if (ChannelStatus == 0) {
        if (pRequest->Sound == -1) {
          memcpy(pRequest->pBankSlot->SRAMAddress + m_pBankBuffer,
                 pRequest->pData + sizeof(tBankHeader), pRequest->NumBytes);
          memcpy(m_pBankSlotData[pRequest->BankSlot].Sounds,
                 reinterpret_cast<tBankHeader *>(pRequest->pData)->Sounds,
                 sizeof(tSound) * SFX_BANK_MAX_SOUNDS);
          m_pBankSlotData[pRequest->BankSlot].Bank = pRequest->Bank;
          m_pBankSlotData[pRequest->BankSlot].NumSounds =
              reinterpret_cast<tBankHeader *>(pRequest->pData)->NumSounds;
          m_aBankSlotSounds[pRequest->BankSlot] = -1;
          CMemoryMgr::Free(pRequest->pBuffer);
          pRequest->Bank = -1;
          pRequest->BankSlot = -1;
          pRequest->Sound = -1;
          pRequest->pBuffer = nullptr;
          pRequest->Status = BANK_REQUEST_FREE;
          m_nNumRequests--;
        } else {
          memcpy(m_pBankSlotData[pRequest->BankSlot].Sounds,
                 reinterpret_cast<tBankHeader *>(pRequest->pData)->Sounds,
                 sizeof(tSound) * SFX_BANK_MAX_SOUNDS);
          m_pBankSlotData[pRequest->BankSlot].Bank = -1;
          m_pBankSlotData[pRequest->BankSlot].NumSounds = -1;
          m_aBankSlotSounds[pRequest->BankSlot] = -1;

          tBankHeader *pHeader =
              reinterpret_cast<tBankHeader *>(pRequest->pData);
          tSound *pSound;

          if (pRequest->Sound < pHeader->NumSounds - 1) {
            pSound = &pHeader->Sounds[pRequest->Sound];
            pRequest->NumBytes =
                pHeader->Sounds[pRequest->Sound + 1].BankOffset -
                pSound->BankOffset;
          } else {
            pSound = &pHeader->Sounds[pRequest->Sound];
            pRequest->NumBytes =
                m_pBankLookupData[pRequest->Bank].NumBytes - pSound->BankOffset;
          }

          UInt32 NumSectors = (pRequest->NumBytes >> 11) + 2;
          pRequest->Offset += pSound->BankOffset + sizeof(tBankHeader);
          UInt32 Sector = pRequest->Offset >> 11;

          CMemoryMgr::Free(pRequest->pBuffer);
          pRequest->pBuffer = CMemoryMgr::Malloc(NumSectors << 11, 0);
          pRequest->pData = static_cast<char *>(pRequest->pBuffer) +
                            (pRequest->Offset - (Sector << 11));
          CdStreamRead(m_nStreamChannel, pRequest->pBuffer,
                       m_pPakFileHandles[pRequest->PackFile] |
                           (Sector & CDSTREAM_SECTOR_MASK),
                       NumSectors);
          pRequest->Status = BANK_REQUEST_READING_SOUND;
          ChannelStatus = CDSTREAM_STATUS_READING;
        }
      }
      break;
    case BANK_REQUEST_WAITING:
      if (ChannelStatus == 0) {
        UInt32 NumSectors;

        if (pRequest->Sound == -1)
          NumSectors = ((pRequest->NumBytes + sizeof(tBankHeader)) >> 11) + 2;
        else
          NumSectors = 4; // a lone sound's header and its first sectors

        UInt32 Sector = pRequest->Offset >> 11;

        pRequest->pBuffer = CMemoryMgr::Malloc(NumSectors << 11, 0);
        pRequest->pData = static_cast<char *>(pRequest->pBuffer) +
                          (pRequest->Offset - (Sector << 11));
        CdStreamRead(m_nStreamChannel, pRequest->pBuffer,
                     m_pPakFileHandles[pRequest->PackFile] |
                         (Sector & CDSTREAM_SECTOR_MASK),
                     NumSectors);
        pRequest->Status = BANK_REQUEST_READING;
        ChannelStatus = CDSTREAM_STATUS_READING;
      }
      break;
    }
  }
}

tBankLookup *CAEBankLoader::GetBankLookup(UInt16 BankID) {
  if (!m_bInitialised)
    return nullptr;

  if (BankID >= m_nBankCount)
    return nullptr;

  return &m_pBankLookupData[BankID];
}

float CAEBankLoader::GetSoundHeadroom(UInt16 SoundID, Int16 BankSlotID) {
  if (!m_bInitialised)
    return 0.0f;

  return m_pBankSlotData[BankSlotID].Sounds[SoundID].Headroom /
         100.0f; // stored in hundredths of a dB
}

Bool8 CAEMP3BankLoader::IsSoundBankLoaded(UInt16 BankID, Int16 BankSlotID) {
  if (!m_bInitialised)
    return false;

  return m_pBankSlotData[BankSlotID].Bank == BankID;
}

bool CAEMP3BankLoader::GetSoundBankLoadingStatus(UInt16 BankID,
                                                 Int16 BankSlotID) {
  if (!m_bInitialised)
    return false;

  return IsSoundBankLoaded(BankID, BankSlotID);
}

void *CAEMP3BankLoader::GetSoundBuffer(UInt16 SoundID, Int16 BankSlotID,
                                       UInt32 *pNumBytes, UInt16 *pFrequency) {
  if (!m_bInitialised)
    return nullptr;

  short Bank = m_pBankSlotData[BankSlotID].Bank;

  // a bank's sound IDs are below its slot's table size
  if (SoundID >= SFX_BANK_MAX_SOUNDS)
    return nullptr;

  if (Bank == -1 ||
      (m_pBankSlotData[BankSlotID].NumSounds != -1 &&
       m_pBankSlotData[BankSlotID].NumSounds <= SoundID) ||
      (m_pBankSlotData[BankSlotID].NumSounds == -1 &&
       m_aBankSlotSounds[BankSlotID] != SoundID))
    return nullptr;

  if ((SoundID < SFX_BANK_MAX_SOUNDS &&
       m_pBankSlotData[BankSlotID].NumSounds == -1) ||
      SoundID < m_pBankSlotData[BankSlotID].NumSounds - 1)
    *pNumBytes = m_pBankSlotData[BankSlotID]
                     .Sounds[(SoundID + 1) % SFX_BANK_MAX_SOUNDS]
                     .BankOffset -
                 m_pBankSlotData[BankSlotID].Sounds[SoundID].BankOffset;
  else
    *pNumBytes = m_pBankLookupData[m_pBankSlotData[BankSlotID].Bank].NumBytes -
                 m_pBankSlotData[BankSlotID].Sounds[SoundID].BankOffset;

  *pFrequency = m_pBankSlotData[BankSlotID].Sounds[SoundID].Frequency;

  return m_pBankSlotData[BankSlotID].Sounds[SoundID].BankOffset +
         m_pBankSlotData[BankSlotID].SRAMAddress + m_pBankBuffer;
}

int CAEMP3BankLoader::GetLoopOffset(UInt16 SoundID, Int16 BankSlotID) {
  if (!m_bInitialised)
    return -1;

  return m_pBankSlotData[BankSlotID].Sounds[SoundID].LoopStartOffset;
}

Bool8 CAEMP3BankLoader::IsSoundLoaded(UInt16 BankID, UInt16 SoundID,
                                      Int16 BankSlotID) {
  if (m_bInitialised && m_pBankSlotData[BankSlotID].Bank == BankID &&
      m_aBankSlotSounds[BankSlotID] == SoundID)
    return true;

  return false;
}

UInt8 CAEMP3BankLoader::GetSoundLoadingStatus(UInt16 BankID, UInt16 SoundID,
                                              Int16 BankSlotID) {
  if (IsSoundLoaded(BankID, SoundID, BankSlotID))
    return 1;

  return 0;
}

void CAEBankLoader::UpdateVirtualChannels(tVirtualChannelSettings *pSettings,
                                          Int16 *pSoundLengths,
                                          Int16 *pLoopTimes) {

  for (int VirtualChannel = 0; VirtualChannel < AE_NUM_VIRTUAL_CHANNELS;
       VirtualChannel++) {
    short curBankSlot = pSettings->BankSlotIDs[VirtualChannel];

    if (curBankSlot >= 0) {
      short curSound = pSettings->SoundIDs[VirtualChannel];

      if (curSound >= 0) {
        short Bank = m_pBankSlotData[curBankSlot].Bank;

        if (Bank != -1) {
          short NumSounds = m_pBankSlotData[curBankSlot].NumSounds;

          if (curSound < NumSounds || NumSounds < 0) {
            int SoundBytes;
            if (curSound == NumSounds - 1)
              SoundBytes =
                  m_pBankLookupData[Bank].NumBytes -
                  m_pBankSlotData[curBankSlot].Sounds[curSound].BankOffset;
            else
              SoundBytes =
                  m_pBankSlotData[curBankSlot].Sounds[curSound + 1].BankOffset -
                  m_pBankSlotData[curBankSlot].Sounds[curSound].BankOffset;
            Int16 SoundLength = CAEAudioUtility::ConvertFromBytesToMS(
                SoundBytes,
                m_pBankSlotData[curBankSlot].Sounds[curSound].Frequency, 1);
            Int16 LoopStartTime;

            int LoopStartOffset =
                m_pBankSlotData[pSettings->BankSlotIDs[VirtualChannel]]
                    .Sounds[pSettings->SoundIDs[VirtualChannel]]
                    .LoopStartOffset;

            if (LoopStartOffset == -1)
              LoopStartTime = -1;
            else {
              LoopStartOffset *= 2;
              LoopStartTime = CAEAudioUtility::ConvertFromBytesToMS(
                  LoopStartOffset,
                  m_pBankSlotData[pSettings->BankSlotIDs[VirtualChannel]]
                      .Sounds[pSettings->SoundIDs[VirtualChannel]]
                      .Frequency,
                  1);
            }

            pSoundLengths[VirtualChannel] = SoundLength;
            pLoopTimes[VirtualChannel] = LoopStartTime;
            continue;
          }
        }
      }
    }

    pSoundLengths[VirtualChannel] = -1;
    pLoopTimes[VirtualChannel] = -1;
  }
}

Bool8 CAEBankLoader::LoadBankSlotFile() {
  UInt32 dwBytesRead, dwFileSize;

  s_native hFile = CFileMgr::OpenFile("AUDIO\\CONFIG\\BANKSLOT.DAT", "rb");

  if (hFile <= 0)
    return false;

  dwFileSize = CFileMgr::GetTotalSize(hFile);

  if (dwFileSize <= 2) {
    CFileMgr::CloseFile(hFile);
    return false;
  }

  CFileMgr::Read(hFile, reinterpret_cast<char *>(&m_nBankSlotCount),
                 sizeof(m_nBankSlotCount));

  // BankSlot.dat has its slots (a file with none would index slot -1 below)
  if (m_nBankSlotCount <= 0) {
    CFileMgr::CloseFile(hFile);
    return false;
  }

  m_pBankSlotData = new tBankSlot[m_nBankSlotCount];

  if (m_pBankSlotData == nullptr) {
    CFileMgr::CloseFile(hFile);
    return false;
  }

  dwBytesRead = CFileMgr::Read(hFile, reinterpret_cast<char *>(m_pBankSlotData),
                               dwFileSize - 2);

  if (dwFileSize - 2 != dwBytesRead) {
    CFileMgr::CloseFile(hFile);
    delete[] m_pBankSlotData;
    m_pBankSlotData = nullptr;
    return false;
  }

  CFileMgr::CloseFile(hFile);

  CalculateBankSlotAddresses();

  m_nBankBufferSize = m_pBankSlotData[m_nBankSlotCount - 1].SRAMAddress +
                      m_pBankSlotData[m_nBankSlotCount - 1].NumBytes;
  m_pBankBuffer = static_cast<char *>(CMemoryMgr::Malloc(m_nBankBufferSize, 0));

  return true;
}

void CAEMP3BankLoader::LoadSoundBank(UInt16 BankID, Int16 BankSlotID) {
  if (!m_bInitialised)
    return;

  if (BankID > m_nBankCount || BankSlotID < 0 || BankSlotID > m_nBankSlotCount)
    return;

  if (IsSoundBankLoaded(BankID, BankSlotID))
    return;

  // PC only (Android's LoadRequest asks HasLoadTask instead). Written as a
  // `for`, the block after it is common enough for cl to inline GetBankLookup
  // (weighted 56 against inlT 74), where the original calls it (4e06dd). This
  // `while` and a `do`/`while` both keep the call and give the original's
  // bytes. LoadSound's loop is written the same way, and there a `for` gives
  // the same bytes too.
  int i = 0;
  while (i < BANK_MAX_REQUESTS) {
    if (m_aRequests[i].Bank == BankID && m_aRequests[i].BankSlot == BankSlotID)
      return;
    i++;
  }

  tBankLookup *pLookup = GetBankLookup(BankID);

  m_aRequests[m_nNextRequest].Bank = BankID;
  m_aRequests[m_nNextRequest].BankSlot = BankSlotID;
  m_aRequests[m_nNextRequest].Sound = -1;
  m_aRequests[m_nNextRequest].pBankSlot = &m_pBankSlotData[BankSlotID];
  m_aRequests[m_nNextRequest].PackFile = pLookup->PackFile;
  m_aRequests[m_nNextRequest].Offset = pLookup->FileOffset;
  m_aRequests[m_nNextRequest].NumBytes = pLookup->NumBytes;
  m_aRequests[m_nNextRequest].Status = BANK_REQUEST_WAITING;
  m_nNumRequests++;
  m_nNextRequest = (m_nNextRequest + 1) % BANK_MAX_REQUESTS;
}

void CAEMP3BankLoader::LoadSound(UInt16 BankID, UInt16 SoundID,
                                 Int16 BankSlotID) {
  if (!m_bInitialised)
    return;

  if (SoundID >= SFX_BANK_MAX_SOUNDS || BankID > m_nBankCount ||
      BankSlotID < 0 || BankSlotID > m_nBankSlotCount)
    return;

  if (IsSoundLoaded(BankID, SoundID, BankSlotID))
    return;

  int i = 0;
  while (i < BANK_MAX_REQUESTS) {
    if (m_aRequests[i].Sound == SoundID && m_aRequests[i].Bank == BankID &&
        m_aRequests[i].BankSlot == BankSlotID)
      return;
    i++;
  }

  tBankLookup *pLookup = GetBankLookup(BankID);

  m_aRequests[m_nNextRequest].Bank = BankID;
  m_aRequests[m_nNextRequest].BankSlot = BankSlotID;
  m_aRequests[m_nNextRequest].Sound = SoundID;
  m_aRequests[m_nNextRequest].pBankSlot = &m_pBankSlotData[BankSlotID];
  m_aRequests[m_nNextRequest].PackFile = pLookup->PackFile;
  m_aRequests[m_nNextRequest].Offset = pLookup->FileOffset;
  m_aRequests[m_nNextRequest].Status = BANK_REQUEST_WAITING;
  m_nNumRequests++;
  m_nNextRequest = (m_nNextRequest + 1) % BANK_MAX_REQUESTS;
}

Bool8 CAEBankLoader::Initialise() {
  InitialiseBankRequests();

  if (!LoadBankSlotFile())
    return false;

  if (!LoadBankLookupFile())
    return false;

  if (!LoadSFXPakLookupFile())
    return false;

  m_bInitialised = true;

  return true;
}
