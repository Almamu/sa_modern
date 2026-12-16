# 2026-12-16: streaming's error paths end with a message or give up, and its buffer fits every entry (#5711, #5712, #5713)

**Done**
- `psFatalErrorMessage` (skeleton/platform.h; osw.cpp, osw_linux.cpp): a load error the game can't go on from. The
  text goes to stderr and an error box (the Windows exes minimise their window first), then the process ends. It isn't
  a crash, so no crash report: the message already names the file.
- #5711:
  - `RetryLoadFile` reads a failed file at most `STREAMING_MAX_READ_ATTEMPTS` (8) times, then ends the game with a
    message naming the image and the byte offset.
  - Short reads are read errors: the reader's `pread` loop on the ports, and both of the Windows reads
    (`FullRead`). An end inside the last sector is still taken, with the rest of that sector zeroed.
  - A file whose conversion fails 5 times in a row is given up: logged once, and refused by `RequestModel`. So is a
    model or TXD that needs one that was given up.
  - `CTxdStore::LoadTxd(name)` ends with a message instead of trying to open a missing file for ever.
  - Windows `CdStreamOpen` no longer keeps `INVALID_HANDLE_VALUE` in its slot, and `CdStreamInit` stops with a message
    when gta3.img can't be opened.
- #5712:
  - `RequestSpecialModel` and `RequestPlayerSection` check `FindItem`'s result.
  - `RequestModelStream` refuses an entry bigger than the whole buffer.
  - The buffer is sized from `realSize`, and from the images whose files aren't registered (player.img, through
    `FitStreamingBuffer` when it's added).
  - sa.ini's `[Game] StreamingBufferKB` sets the buffer's least size (0 is PC's).
- #5713:
  - `CdStreamOpen` returns -1 for a failure on both platforms, and Windows bounds its 32 slots.
  - `AddImageToList` ends with a message when an image can't be opened or all 8 slots are in use.
  - A missing SFX pak ends with a message too.
  - Windows reads with 64-bit offsets (`OffsetHigh`, `SetFilePointerEx`).
  - The i386 port builds with `-D_FILE_OFFSET_BITS=64`.

**Learned** (x86-64 and i386 headless ports, null renderer; smeas2's shim and overlays, an ASan build)
- A lasting read error (EIO on one 2 KB read, or on all of gta3.img): before, a frozen frame for good (4 million
  failed reads in 45 s). After, the message 0.1 s after the first failure.
- A corrupt entry (zeroed data): before, 163,718 re-reads in 45 s. With #5717's time budget it's re-read several times
  a frame, far more than the 18 a second smeas2 measured before it. After, 5 reads, then "gave up", and play goes on.
- A truncated entry: before, the stale buffer was converted, failed, and was re-read 38,376 times. After, the read error
  and its message.
- Missing hud.txd: before, a hang at start-up. After, the message 0.1 s in. 8 images in gta.dat: before, a crash
  (player.img read from gta3.img). After, the message.
- ASan: realSize 2000, player_torso.txd at 2000 sectors, and a renamed cutscene object each overflowed the buffer
  before (writes of 4,096,000 and 5,451,776 bytes). After there's no overflow: the first two play on with a bigger
  buffer, and the special model is given up. With every player.img entry at 2000 sectors, the reads run past the
  file's end, which is now the read error's message.
- i386 with a 2.5 GB gta3.img: before, a crash at load (EOVERFLOW). After, it plays.
- The buffer's size: 2.6 (PC's), 8 and 16 MB change nothing. A batch holds 1.03 files at every size, in a flight and in
  a drive; the request list's files are rarely next to each other on the disk. Batches a second, the on-screen wait and
  frame times are the same too. So the default stays PC's.

**Decided**
- A lasting read error ends the game rather than skipping the file. The game waits for some files (LoadAllRequestedModels,
  a mission's model, the clothes), and those would wait for ever. A drive that can't be read will also fail the next file.
- A corrupt entry is given up, not fatal, so a modded IMG with one bad entry still plays.
- Not done, as #5713's measurements found them no practical problem: the null `FindPlayerPed` (not reproducible), audio
  and models sharing the reader thread, the semaphore's maximum of 5. The `i`/`index` bug was #5719, and NO_BUFFERING
  #5723.
- `CdStreamRemoveImages` still closes nothing on Windows (`openStreamCount` is never raised): `GetGTA3ImgSize` relies
  on the probe's handle staying in slot 0, so it's left as PC's.
