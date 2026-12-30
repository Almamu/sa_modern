# 2026-12-30: gta3.img's size is measured from gta3.img, in 64 bits (#5998, rosa1)

**Found** while preparing the RoSA Project Evolved test of #5998. The test merges the texture pack's images into
models/gta3.img, the reporter's way, in a scratch copy of the data (never deps/game). The merged gta3.img was
9.79 GB, with 16,348 entries, and 9,114 of them started past 4 GB. The user played it on that data and it worked.

**Cause.**
- `GetGTA3ImgSize()` returned an `int32`:
  - Windows' version read `GetFileSize` without its high word;
  - the Linux port's cast `st_size` down to 32 bits;
  - `CStreaming::ms_imageSize` was a `uint32` that held the bytes before dividing them into sectors.

  An image of 2 GB or more went negative, and one of 4 GB or more wrapped.
- It also measured CdStream's slot 0, not gta3.img. By the time `CStreaming::LoadCdDirectory` asks, the audio engine
  has opened its SFX paks, so slot 0 is `audio\SFX\FEET`. A run on the RoSA data logged 172 sectors, which is FEET's
  354,020 bytes. That is PC's own behaviour too.
- Nothing a player sees changes: `ms_imageSize` is read only by `CStreaming::GetCdImageOffset`, and nothing calls it.

The CdStream reads themselves were already right past 4 GB:
- Linux: `pread` at `(off_t)posn * 2048`, and the i386 build has `-D_FILE_OFFSET_BITS=64`.
- Windows: `Offset`/`OffsetHigh` from a 64-bit product.
- The 24-bit sector field reaches 32 GB.

**Done**
- `GetGTA3ImgSize(int32 image)` returns `Int64` and takes the handle CdStreamOpen gave the image. LoadCdDirectory
  passes `ms_files[0]`'s, which is gta3.img's, the first image in the list.
- Windows measures with `GetFileSizeEx`, Linux and macOS with `fstat`. The system calls stay in the CdStream files.
- `ms_imageSize` is a `UInt64`. `GetCdImageOffset`'s two distances are cast to `int32` explicitly, which keeps the
  32-bit arithmetic they had.
- LoadCdDirectory logs `streaming: gta3.img is N MB (S sectors)`.

**Checked** (Linux x86-64, RelWithDebInfo, Vulkan, `-DGTASA_PORT_WERROR=ON`; headless sway, audio off, in a scratch
user folder; CI builds the others)
- On the RoSA data, with gta3.img at 10,513,786,880 bytes: `streaming: gta3.img is 10026 MB (5133685 sectors)`. That
  is the merged image's last sector exactly. A first try that only widened the type, still measuring slot 0, logged
  172 sectors: FEET's.
- On 1.0's data, with gta3.img at 940,064,768 bytes: `streaming: gta3.img is 896 MB (459016 sectors)`, which is right.
- Both runs reached the pause menu.
