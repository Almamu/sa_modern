// The CD image streaming layer's interface (eecdstream_osw.cpp). Android
// declares these where it calls them; this is their home, with PC's signatures
// (eecdstream_osw.cpp's matched definitions).
#pragma once

#include "../../Core/dma.h"

// names ours, not the original's (unconfirmed)
// image files open at once. #6065: PC's 32, which the SFX paks (9 with
// 1.0's files), Windows' test open of gta3.img and CStreaming's images
// (NUM_STREAMING_FILES) share. A handle is the image's index in a position's
// top 8 bits, so 255 at most: index 255 would make a handle of 0xff000000 and
// up, and -1 (0xffffffff, CdStreamOpen's failure) has that top byte. A handle
// from index 128 up is negative as an int, so it's taken apart unsigned
// (CdStreamGetImageIndex)
#define MAX_CDIMAGES 255
// #6065: an image name's bytes, a path from gta.dat's IMG lines. Android's
// (#4452) and PC's were 64, which PC filled with strcpy, so a longer path
// wrote past the table; CdStreamOpen now refuses one that doesn't fit
#define CDSTREAM_IMAGE_NAME_LENGTH 256
#define CDSTREAM_SECTOR_SIZE 2048 // the unit of a stream position and size
// a stream position holds the image in its top 8 bits and the sector in the
// rest
#define CDSTREAM_IMAGE_SHIFT 24
#define CDSTREAM_SECTOR_MASK 0xffffff
// Not PC's (#6065): a handle's image index (its top 8 bits), unsigned, so a
// handle from index 128 up (negative as an int) gives its index and not a
// negative one. Real name unknown
inline uint32 CdStreamGetImageIndex(uint32 handle) {
  return handle >> CDSTREAM_IMAGE_SHIFT;
}
// CdStreamGetStatus's codes, besides 0 (idle). Real names unknown: named from
// their use in CdStreamGetStatus, as Android's streaming.cpp names them (was
// 255, 250 and 254)
#define CDSTREAM_STATUS_READING 255
#define CDSTREAM_STATUS_QUEUED 250
#define CDSTREAM_STATUS_READ_ERROR 254

extern char gCdImageNames[MAX_CDIMAGES][CDSTREAM_IMAGE_NAME_LENGTH];

// PC only: gta3.img's size in bytes, from the handle CdStreamOpen gave it
// (#5998). PC took no handle and measured slot 0, which by then is the first
// SFX pak (audio\SFX\FEET, opened before the images), into an int32 that
// wraps for an image of 2 GB or more (a texture pack merged into gta3.img)
Int64 GetGTA3ImgSize(int32 image);
void CdStreamInit(int numChannels);
void CdStreamShutdown();
// The image's handle (its index in a position's top 8 bits), or -1 if it can't
// be opened, all MAX_CDIMAGES are in use, or its name is too long for
// gCdImageNames (#5711, #5713, #6065: PC returned 0, the first image's handle,
// or wrote past its tables)
int CdStreamOpen(const char *pFilename, bool bUseHardDrive);
int CdStreamRead(int cid, void *pBuffer, unsigned int posn, unsigned int size);
int CdStreamGetStatus(int cid);
int CdStreamGetLastPosn();
int CdStreamSync(int cid);
// Not PC's (#5706): wait at most `microseconds` for channel cid's read to end.
// 1 if no read is queued or in flight on it (then CdStreamGetStatus gives its
// result), 0 if the time ran out first. Unlike CdStreamSync it doesn't take the
// read's error: CdStreamGetStatus still reports it. Real name unknown: there's
// no such function in PC or Android
int CdStreamWait(int cid, unsigned int microseconds);
// Not PC's (#6066): how many times the main thread waited in CdStreamSync and
// CdStreamWait since the start, and for how long in all, in nanoseconds (the
// performance overlay's, through CStreaming::GetStats). Real name unknown
void CdStreamGetWaits(uint64 *pWaits, uint64 *pNanoseconds);
#if defined(PLATFORM_LINUX)
// The ports' (#5705, improvement 9): a hint that the `size` sectors at `posn`
// (an image's handle in the top 8 bits, as CdStreamRead's) will be read soon.
// The reader's helper thread asks the OS to read them into its cache ahead
// (posix_fadvise WILLNEED, macOS' F_RDADVISE), so the disk works while it would
// otherwise be idle between frames. It never waits and never changes what a
// read gives. Real name unknown: there's no such function in PC or Android
void CdStreamPrefetch(unsigned int posn, unsigned int size);
#endif
void CdStreamRemoveImages();
