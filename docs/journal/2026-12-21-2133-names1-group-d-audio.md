# 2026-12-21: the audio code's placeholder names (names1, group D of #5752)

## Done

- Ported group D of gtasa-windows-matching's placeholder renames (e262b1955, with 88d93b45b's EAX state and d4f741815's
  vcxproj comment) by identifier: CAEAudioHardware's `field_DA0/DA4/DAC/E0C` and `m_nDA8` (m_pDirectSound,
  m_dwSpeakerConfig, m_dsCaps, m_pDirectSound3DListener, m_nEAXState; `_padDA9` goes, as the compiler's alignment before
  DSCAPS's DWORDs puts the same bytes there), CAEBankLoader's `field_18 ... field_66c`, the stream threads' `field_4` and
  `unk_4`, `CUserTracksStuff`/`userTracksStuff`/`Func4f2fb0` (CAEUserRadioTrackManager, AEUserRadioTrackManager,
  Shutdown) and `bSomething` (bApplyEnvironment).
- sa_modern's own users renamed too: the Linux port's DirectSound shim (dsound_openal.cpp), its user-track stub
  (usertracks_null.cpp), win32.cpp and win32_handles.cpp's comments, docs/linux-port.md.

## Decided

- Skipped: AudioFileQT.cpp's pads (CmpSoundHeader's members): sa_modern has no AudioFileQT.cpp (the QuickTime decoder
  went with the ports' FFmpeg user tracks).
- The asm's label `userTracksStuff` stays where a comment names the label itself.
- Upstream's comment on m_nEAXState says "(was m_nEAXState)"; here it says "(was m_nDA8)", the old name.
