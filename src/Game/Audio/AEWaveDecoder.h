#pragma once

#include "../Core/dma.h"
#include "AEDataStream.h"
#include "AEStreamingDecoder.h"

class CAEDataStream;

// #4452: the chunk tags' 4 characters ("RIFF", "WAVE", "fmt ", "data"). A
// .wav's header as it is in the file (44 bytes): PC's had windows.h's BYTE,
// WORD and DWORD, the same sizes (#6143)

using WaveHeader = struct {
  uint8 RIFF[4];
  uint32 dwRiffSize;
  uint8 WAVE[4];
  uint8 fmt_[4];
  uint32 dwFmtSize;
  uint16 wCompression;
  uint16 wChnls;
  uint32 dwSRate;
  uint32 BytesPerSec;
  uint16 wBlkAlign;
  uint16 BitsPerSample;
  uint8 DATA[4];
  uint32 dwDataSize;
};
static_assert(sizeof(WaveHeader) == 44, "WaveHeader is a .wav's 44 bytes");

class CAEWaveDecoder : public CAEStreamingDecoder {
  bool m_bInitialised;
  CAEDataStream *m_pStream;
  WaveHeader m_header;

public:
  CAEWaveDecoder(CAEDataStream *);
  ~CAEWaveDecoder() override;
  long int FillBuffer(void *dest, long unsigned int destSize) override;
  long int GetStreamLengthMs() override;
  long int GetStreamPlayTimeMs() override;
  void SetCursor(long unsigned int ms) override;
  long int GetSampleRate() override;
  bool Initialise() override;
  static bool IsAvailable();
  int GetStreamID() override { return m_pStream->m_ID; }
};
