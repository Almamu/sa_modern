# 2026-12-24: the exit no longer waits on an audio probe stuck in ALSA's PipeWire plugin (#5859)

**Done**
- `port/linux/audio/dsound_openal.cpp`. `Device::Release` stops the watcher (`StopWatching`) before it deletes the device:
  - The watcher is told to quit and waited for, at most `STOP_MS` (2 s), in 20 ms steps.
  - If it has ended, it's joined as before. If it hasn't, it's detached (`pthread_detach`, or `CloseHandle` on Windows) and the device is left alive and never freed or closed. A line says so: `gta_sa: the audio device's watcher is still in the audio backend after 2000 ms ...`.
  - A watcher that later gets back from `alcOpenDevice` or `alcReopenDeviceSOFT` sees `Quitting()` and stops without using the device or the buffers.
- docs/linux-port.md's "No output at the start" says so.
- The code is shared by Linux, macOS and Windows, so all three get it.

**Learned**
- The user's exit hang (main thread in `Device::Release` ← `CAEAudioHardware::Terminate`, watcher in `alcOpenDevice` → `snd_pcm_open` → `_snd_pcm_pipewire_open` → `pw_thread_loop_stop`) comes from ALSA's PipeWire plugin when there's no PipeWire socket:
  - This workspace's ALSA default PCM is `type pipewire` (`/etc/alsa/conf.d/99-pipewire-default.conf`), with no `pipewire-0` socket.
  - About one `snd_pcm_open` in a thousand never returns. It waits in `pw_thread_loop_stop` for the plugin's loop thread, which stays in `epoll_wait`.
  - A plain C loop of `alcOpenDevice(NULL)` (OpenAL Soft 1.24.3, alsa-lib 1.2.16.1, the PipeWire 1.6.11 plugin) stopped at call 1,003.
  - The watcher tries once a second while there's no output (#4427 devA), so a game started without sound got stuck within about 15-20 minutes. The user's hang came after 20 minutes. From then on the hot-plug was dead too, and `~Device`'s join made the exit wait forever.
- **Reproduced headless.** I used the headless null-renderer x86-64 build on the game's files, with a scratch HOME, XDG folders and `GTASA_USER_DIR`, a runtime directory with no sockets, and bwrap without `/dev/input` or `/run/udev`. A test-only LD_PRELOAD shim (never committed) retried each of the watcher's failing `snd_pcm_open`s up to 5,000 times, so the real plugin's hang came within seconds.
  - Before: 10 s after the last frame the hang watchdog reported the user's stacks. The process was killed at 240 s.
  - After, in four runs: the exit's line came 2.1 s after the last frame, and the process exited 0. The shim's exit check showed the stuck call still in the plugin (14.6-24.1 s).
- **Unaffected:**
  - No output and no stuck probe: exits 0.11 s (before) and 0.15 s (after) after the last frame.
  - `ALSOFT_DRIVERS=null`, a working device: exits 0, nothing left behind.
  - The hot-plug, with the shim failing every open until a file appears, ALSA's `null` PCM behind it: "an audio device is there: ALSA Default (3 buffers)" before and after, then a normal exit.

**Decided**
- A bounded wait, then the watcher is left behind, rather than skipping probes. The hang can't be seen coming, and a probe that never returns can't be cancelled.
- The leaked device keeps every pointer the watcher holds valid until the process ends. 2 s is far above a working backend's open or reopen, which takes a few ms here.

**Next**
- The stuck probe also ends the hot-plug for the rest of the run, which is PipeWire's to fix. A watcher that gave up on the ALSA backend when PipeWire's own connection fails would avoid it. That wasn't asked for.
