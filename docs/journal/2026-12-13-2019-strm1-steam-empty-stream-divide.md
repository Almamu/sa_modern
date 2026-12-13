# 2026-12-13: a track with no audio no longer divides by zero on the stream thread (strm1, #5676)

The first crash report from an outside player, through #5619's template: v0.2.4's x64 exe on a Steam install's data
crashed twice with `EXCEPTION_INT_DIVIDE_BY_ZERO` at `CAEStreamThread::MainLoop+0x235 (AEStreamThread.cpp:106)`, once
in free roam and once on the mission after INTRO_1.

**Done.** `CAEStreamThread::Service` (src/Game/Audio/AEStreamThread.cpp) seeks a new track to `StartOffsetMs %` its
length only when the length isn't 0; a track with no length starts at 0.

**Learned.**
- Line 106 of v0.2.4's AEStreamThread.cpp is `_this->Service()` (CAEStreamThread's, inlined), not the channel's. In
  the release's gta_sa.exe, +0x3a475 is `div ecx` right after the decoder's `GetStreamLengthMs` (vtable +0x10), its
  result in ecx; the minidumps' registers give ecx 0, eax the start offset (91981 and 32329 ms) and r12 the track
  (1741 and 1152, with 1745 and 1157 lined up next).
- The Steam version's `audio/streams` keep the 122 songs it removed as 4429-byte Ogg Vorbis streams with their headers
  and no audio (the last page's granule position 0): RG 38, DS 21, CR, MR and RE 14 each, MH 13, CH 7 and one in
  BEATS (track 177). `ov_time_total` is 0 for them, so the radio starting one crashed PC's code. 1.0's streams have no
  track shorter than a second. The Steam `TrakLkup.dat` differs from 1.0's; the game's radio lists (in the exe) still
  name the removed tracks.
- Reproduced on the Linux port (x86-64, headless, OpenAL's null output) on a symlink copy of the Steam install's files,
  with a local-only hook making the reports' two `PlayTrack` calls: SIGFPE in `CAEStreamThread::Service` before, and
  after the fix the channel goes on to the next track (1745, 1157) and the run goes on to its end. On 1.0's data both
  builds play the same tracks as before. A radio in a car couldn't be driven headless (`StartRadio` alone plays nothing
  on foot), so the radio manager's own choice of a removed song wasn't played.

**Next.** A removed song lined up as the *next* track (not the one started) makes no division, but the channel plays
its silence and stops; what the radio then does on Steam data wasn't looked at.
