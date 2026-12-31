// The ports' audio device, for the game's code: audio/dsound_openal.cpp's
// DirectSound over OpenAL (the Linux and macOS ports and the Windows exes), or
// stubs/audio_null.cpp's device with no sound.
#pragma once

// true while the game's audio device has no output: none could be opened at
// the start (no device, or one that failed, #6220) and none has opened since.
// The game plays on without sound, and on the first output that opens;
// CAudioEngine tells the player once. The null device is never without one
bool PortAudioWithoutOutput();
