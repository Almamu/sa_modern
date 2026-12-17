#include "pcsave.h"
#include "GenericGameStorage.h"
#include "../Core/FileMgr.h"
#include "../Renderer/font.h"
#include "../Text/messages.h"
#include "../Text/text.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
// the original's file works out Camera.h and handlingMgr.h's constants at startup (851c30-851cd0, #383)
#include "../Core/Camera.h"
#include "../Vehicles/handlingMgr.h"

// InitUserDirectories, not in Android: PC calls it where Android calls CFileMgr::SetDirMyDocuments
#include "../win/osw.h"

C_PcSave PcSaveHelper;
// in .bss here, where Android initialises it to "GTASAsf"
char DefaultPCSaveFileName[MAX_PATH];
char TopLineEmptyFile[27] = "THIS FILE IS NOT VALID YET";

// The numbers left bare in this file (#4452) are Android's literals too: TopLineEmptyFile's size (its text and NUL),
// DeleteSlot's unused 300000 (the DWARF's constant) and the months 1 to 12 of the save's date, each with its MONTHn key

// (fix) PC's sprintf calls here wrote the user's folder and a slot's name into MAX_PATH buffers unbounded: a folder near
// MAX_PATH long ran past them. Each is bounded (a name cut short is a file that won't open, which the menu reports)
void C_PcSave::SetSaveDirectory(const char *pDirName)
{
    snprintf(DefaultPCSaveFileName, sizeof(DefaultPCSaveFileName), "%s\\%s", pDirName, "GTASAsf");
}

// #5738: any slot, where PC took an int8 (eight slots)
Int8 C_PcSave::SaveSlot(int32 SlotNum)
{
    CGenericGameStorage::MakeValidSaveName(SlotNum);
    PcSaveHelper.ErrorCode = NO_ERR_SUCCESS;
    InitUserDirectories();
    CGenericGameStorage::DoGameSpecificStuffBeforeSave();

    if (CGenericGameStorage::GenericSave(0))
        return NO_ERR_SUCCESS;

    return SAVE_NOT_SUCCESS_WRITE_ERR;
}

void C_PcSave::GenerateGameFilename(int SlotIndex, char *pString)
{
    snprintf(pString, MAX_PATH, "%s%i%s", DefaultPCSaveFileName, SlotIndex + 1, ".b");  // callers' are MAX_PATH long
}

// #5738: any slot, where PC took an int8 (eight slots)
bool C_PcSave::DeleteSlot(int32 SlotNumber)
{
    PcSaveHelper.ErrorCode = NO_ERR_SUCCESS;

    char FileToUse[MAX_PATH];
    s_native FileHandle = 0;
    int AmountWritten = 0;  // AmountWritten, AmountToGo unused: libGTASA's DWARF (452 const 0, 453 const 300000)
    int AmountToGo = 300000;

    snprintf(FileToUse, sizeof(FileToUse), "%s%i.b", DefaultPCSaveFileName, SlotNumber + 1);

    DeleteFileA(FileToUse);

    FileHandle = CFileMgr::OpenFile(FileToUse, "rb");
    if (FileHandle)
    {
        CFileMgr::CloseFile(FileHandle);
        return false;
    }

    return true;
}

// #5738: a save file's slot from its name, GTASAsf<n>.b (any case, n from 1 with no leading 0, GenerateGameFilename's
// form): n - 1, or -1 for any other name
static int32 SaveFileSlot(const char *pName)
{
    const char *pPrefix = "GTASAsf";
    while (*pPrefix)
    {
        if (tolower((unsigned char)*pName++) != tolower((unsigned char)*pPrefix++))
            return -1;
    }
    if (*pName < '1' || *pName > '9')
        return -1;
    int32 Number = 0;
    for (int32 Digits = 0; *pName >= '0' && *pName <= '9'; Digits++)
    {
        if (Digits == 9)
            return -1;
        Number = Number * 10 + (*pName++ - '0');
    }
    if (pName[0] != '.' || tolower((unsigned char)pName[1]) != 'b' || pName[2] != '\0')
        return -1;
    return Number - 1;
}

// #5738 (the user's request, 2026-12-17: "We should support an infinite amount of saves"): PC tried GTASAsf1.b to
// GTASAsf8.b, each into its row of ms_Slots, ms_SlotFileName and ms_SlotSaveDate, and tested every filled one's
// checksum, reading the whole file. Now the user folder is listed once for every GTASAsf<n>.b (so gaps, only sf3 and
// sf12, list as they are), only each file's simple variables are read (its mission name and when it was saved), and
// the list is put in its order (CGenericGameStorage::SortSaveList). The checksum and the date's text are CheckSlot's,
// for a save once its row is first drawn: 500 saves are about 100 MB, which PC's way read each time the menu opened
void C_PcSave::PopulateSlotInfo()
{
    char FileToOpen[MAX_PATH];
    char Pattern[MAX_PATH];
    s_native FileHandle = 0;
    CSimpleVariablesSaveStructure slotData;
    WIN32_FIND_DATAA FindData;

    PcSaveHelper.ErrorCode = NO_ERR_SUCCESS;
    CGenericGameStorage::ClearSaveList();

    snprintf(Pattern, sizeof(Pattern), "%s*.b", DefaultPCSaveFileName);
    HANDLE Find = FindFirstFileA(Pattern, &FindData);
    if (Find == INVALID_HANDLE_VALUE)
        return;
    do
    {
        if (FindData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        int32 SlotIndex = SaveFileSlot(FindData.cFileName);
        // one save a number: a folder that matches names without case (the ports') may have two spellings of one
        if (SlotIndex < 0 || CGenericGameStorage::FindSaveSlot(SlotIndex))
            continue;
        CGenericGameStorage::NoteSaveFile(SlotIndex);

        GenerateGameFilename(SlotIndex, FileToOpen);
        FileHandle = CFileMgr::OpenFile(FileToOpen, "rb");
        if (FileHandle)
        {
            // past the first block's tag ("BLOCK")
            CFileMgr::Seek(FileHandle, SAVE_BLOCK_TAG_LENGTH, 0);
            // (fix) PC took slotData as read even when the file was shorter (an empty file from a save on a full
            // disk): its mission name and date were whatever the stack held. A short file's are empty, so the slot is
            // listed, and CheckSlot's CheckDataNotCorrupt marks it corrupted
            if (CFileMgr::Read(FileHandle, (char *)&slotData, sizeof(slotData)) != (int32)sizeof(slotData))
                memset(&slotData, 0, sizeof(slotData));
            if (strncmp((char *)slotData.m_MissionName, TopLineEmptyFile, sizeof(TopLineEmptyFile) - 1) != 0)
            {
                CSaveSlotInfo *pSave = CGenericGameStorage::AddSaveToList(SlotIndex);
                memcpy(pSave->Name, slotData.m_MissionName, SAVE_MISSION_NAME_LENGTH * sizeof(GxtChar));
                pSave->Name[SAVE_MISSION_NAME_LENGTH] = 0;
                pSave->SaveTime = slotData.m_SaveTime;
            }
            CFileMgr::CloseFile(FileHandle);
        }
    } while (FindNextFileA(Find, &FindData));
    FindClose(Find);

    CGenericGameStorage::SortSaveList();
}

// #5738: PC's PopulateSlotInfo's second half, for one save, once (pSave->bChecked): the whole file's checksum, then the
// date and time its row shows, or FEC_SLC's text in place of its name if it's corrupted (PC's: the slot stays
// SLOT_FILLED, and loading it says so). It runs when the row is first drawn, so what a load in progress keeps is
// kept: the file names CheckSlotDataValid set for GenericLoad, and the error code a failed load or save left for its
// message. Each check starts with no error, where PC's checks shared one: a read error in one slot marked every slot
// after it corrupted
void C_PcSave::CheckSlot(CSaveSlotInfo *pSave)
{
    if (pSave->bChecked)
        return;
    pSave->bChecked = true;

    char FileToOpen[MAX_PATH];
    char SaveDateTime[SAVE_SLOT_DATE_LENGTH];
    char LoadFileName[SAVE_FILE_NAME_LENGTH];
    char LoadFileNameWithPath[SAVE_FILE_NAME_LENGTH];
    char *MonthName = NULL;
    char *TempCorruptedMessage;  // the original's DWARF names it
    int SavedErrorCode = ErrorCode;

    memcpy(LoadFileName, CGenericGameStorage::ms_LoadFileName, sizeof(LoadFileName));
    memcpy(LoadFileNameWithPath, CGenericGameStorage::ms_LoadFileNameWithPath, sizeof(LoadFileNameWithPath));
    ErrorCode = NO_ERR_SUCCESS;

    GenerateGameFilename(pSave->Slot, FileToOpen);
    if (!CGenericGameStorage::CheckDataNotCorrupt(pSave->Slot, FileToOpen))
    {
        // Android's text nests the Get call as the first argument, but the DWARF has this variable: cl evaluates
        // arguments right to left, and the original calls Get before any push
        TempCorruptedMessage = TheText.Get("FEC_SLC");
        CMessages::InsertNumberInString(TempCorruptedMessage, pSave->Slot + 1, -1, -1, -1, -1, -1, pSave->Name);
    }
    else
    {
        SYSTEMTIME SaveTime = pSave->SaveTime;
        switch (SaveTime.wMonth)
        {
        case 1:
            MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH1"));
            break;
        case 2:
            MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH2"));
            break;
        case 3:
            MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH3"));
            break;
        case 4:
            MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH4"));
            break;
        case 5:
            MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH5"));
            break;
        case 6:
            MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH6"));
            break;
        case 7:
            MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH7"));
            break;
        case 8:
            MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH8"));
            break;
        case 9:
            MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH9"));
            break;
        case 10:
            MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH10"));
            break;
        case 11:
            MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH11"));
            break;
        case 12:
            MonthName = GxtCharToAsciiForSaveLoad(TheText.Get("MONTH12"));
            break;
        }
        // (fix) a month outside 1-12 (a save whose header is damaged but whose checksum holds) left MonthName NULL for
        // sprintf's %s
        if (MonthName == NULL)
            MonthName = (char *)"";
        sprintf(SaveDateTime, "%02d %s %04d %02d:%02d:%02d", SaveTime.wDay, MonthName, SaveTime.wYear,
                SaveTime.wHour, SaveTime.wMinute, SaveTime.wSecond);
        AsciiToGxtChar(SaveDateTime, pSave->Date);
    }

    memcpy(CGenericGameStorage::ms_LoadFileName, LoadFileName, sizeof(LoadFileName));
    memcpy(CGenericGameStorage::ms_LoadFileNameWithPath, LoadFileNameWithPath, sizeof(LoadFileNameWithPath));
    ErrorCode = SavedErrorCode;
}
