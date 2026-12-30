# 2026-12-30: cast1, src/Game/Audio without C-style pointer casts (#6074)

**Done.** This is the Audio folder of #6074. `src/Game/Audio` had 211 C-style pointer casts, and now has none:

- **Proper types:**
  - Two typed accessors where an audio entity always belongs to one kind of entity:
    - `CAEVehicleAudioEntity::GetVehicle()`: 16 `(CVehicle *)m_pGameEntity` casts gone;
    - `CAEPedSpeechAudioEntity::GetPed()`: 16 `(CPed *)m_pGameEntity` casts gone.
  - Each is declared in its class's header and defined in the class's own .cpp, since the headers can't include
    Vehicle.h or Ped.h: those include the audio headers.
  - The mission audio calls and the sound manager's tests take a ped, an object or a vehicle as `CPhysical *` /
    `CEntity *` with no cast, now that the units include those classes' headers. Before, the classes were only
    forward-declared, so the C casts did the conversion.
- **The shared helpers:** `AsVehicle` 4, `AsTask<T>` 3, `AsPhysical` 3, `AsPed` 2, `AsPedModelInfo` 2,
  `GetRwClump` 2.
- **Named casts for the rest:**
  - 116 `static_cast`: mostly the vehicle audio's casts of its vehicle to the subclass its audio type says it is
    (`CAutomobile`, `CBike`, `CPlane`), which the code doesn't test; and `void *` data.
  - 40 `reinterpret_cast`:
    - COM's `QueryInterface` / `CoCreateInstance` `void **`;
    - the sound buffers' pointer arithmetic through `u_native`;
    - the bank files' headers;
    - the wheel states;
    - the water cannon, which PC keeps in the entity pointer;
    - the radio's attached player, which PC stores as a `CVehicle *` (the driver ped).

**Windows:** two of the rewritten casts sit in a block Linux doesn't compile (AEUserRadioTrackManager's shell link,
`_WIN32`). Both are `reinterpret_cast<void **>`, as COM wants them. Every other changed line is compiled on Linux.

**Checked.**

- the x86-64 port with warnings as errors (and i386 before the pull request);
- `format --check`;
- clang-tidy;
- ctest.
- The save round trip and the pixel compare run before the pull request opens, through the no-audio wrapper.
