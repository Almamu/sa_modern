# 2026-12-31: no audio device: the game plays on without sound (#6220)

**Done.** On the user's Windows laptop the default speakers fail WASAPI's `IAudioClient::Initialize` with 0x80070651
("device removed"). OpenAL Soft opened the device and failed its context, and the game showed PC's WIN_NSC box ("cannot
find Audio card installed") and quit. Now it plays on without sound, tells the player once, and opens the output when
one works.

The chain:

- **Windows** (the three renderers' exes): `psInitialize` (osw.cpp) calls `checkDirectSound`, whose `DirectSoundCreate8`
  is the port's DirectSound over OpenAL (`port/linux/audio/dsound_openal.cpp`, the movies' device, `withEax` false).
  `Device::Open` failed when `alcCreateContext` failed, so PC's box showed and `psInitialize` returned FALSE.
- **Linux and macOS** (no `checkDirectSound`): the game's device (`EAXDirectSoundCreate8`) failed the same way. Its
  `Open` already handled no device at all (#4427, devA) but kept a device whose context had failed, and returned
  failure. Then `CAEAudioHardware::Initialise` failed, `CAudioEngine::Initialise` returned before the event volumes,
  and the game crashed at the menu's first sound. `InitialiseCoreDataAfterRW`'s result isn't read, so the start itself
  never gave up.

The fix:

- `OpenOutput` closes a device that fails after opening (no context, or an OpenAL without the extensions), at the
  start too. The game's device then takes devA's path: buffers play silently on the watcher's clock, and the default
  output is tried again. The tries are once a second for 10 s, then every 5 s, because OpenAL Soft prints its error at
  each one. Only the first failure is logged by the port.
- `checkDirectSound`'s failure is logged and the start goes on.
- `PortAudioWithoutOutput()` (`port/linux/audio/audio_port.h`; false in `stubs/audio_null.cpp`) tells the game the
  device started without an output and none has opened since. `CAudioEngine::Service` then shows FES_NAD once, as a
  help message. It waits until the HUD has been free for 3 s (no menu, cutscene, widescreen, fade, or help message of
  the game's own). A message set before then is lost: first on a new game's black screen before the intro, then when
  the intro mission's own hint replaced it. So it counts as told only once CHud draws it, and is set again otherwise.
- FES_NAD (0x14D70AF5) is in sa_data_files, in all five languages.

**Checked.**

- **Linux x86-64 headless (Xvfb, bwrap, no sound server):**
  - **Device opens, context fails:** an ALSA `plug` to `null` in DSD_U32_BE, so `alcOpenDevice` succeeds and
    `alcCreateContext` fails with `ALC_INVALID_DEVICE`, as on the laptop. Before the fix: SIGSEGV in game state 7,
    frame 1. After: new game, intro cutscene, play with the notice, Audio Setup (volumes, EQ, auto-tune, radio
    station preview), no crash.
  - **No backend at all** (`ALSOFT_DRIVERS=wasapi`): plays on, notice shown.
  - **`ALSOFT_DRIVERS=null`:** no notice, as before.
- **The laptop's real endpoint** (x64 D3D11 exe, no ALSOFT_DRIVERS): main's exe shows WIN_NSC and gets no further in
  88 s. The branch's reaches play with the notice in Spanish.

**Learned.**

- OpenAL Soft picks one playback backend per process, so its null backend can't be opened after WASAPI or ALSA fails.
  The port's silent clock is the fallback.
- ALSA's `file` plugin doesn't fail `hw_params` when its file can't be opened: it writes to a bad descriptor.
- On the laptop, `WScript.Shell.SendKeys` doesn't reach the game's menus, but `SendInput` with scan codes does.
