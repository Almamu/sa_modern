# Code style

This guide applies to all new and changed code in `src/` and `port/`. PC's own code keeps its form until a change
touches it: don't rewrite a function only to restyle it. Code you write or change follows the rules below, and
reviewers hold pull requests to them.

Formatting (indentation, braces, line length, the sort of `#include`s) is clang-format's, and static analysis is
clang-tidy's: [CONTRIBUTING.md's Code style](../CONTRIBUTING.md#code-style). This guide covers what those tools
can't check: names, where state lives, types, casts and comments.

The rules describe what the code already does. Where the code is mixed, the rule says which form wins and why,
usually the form most of the code uses, or the one the original game used in that subsystem. The examples are from
`src/Game`.

## Classes and types

**Classes take the `C` prefix**, PascalCase after it: `CStreaming` (Renderer/Streaming.h:160), `CPed`,
`CPerfOverlay` (Core/PerfOverlay.h:109). That's 940 of the 1,030 classes in `src/Game`'s headers.

**The `_c` family stays in its subsystems.** The original wrote some subsystems with a `_c` suffix and no prefix
(78 classes): the effects (`FxSystem_c`, `FxManager_c`, `List_c`, `TList_c<T>`, Effects/), the interiors
(`Interior_c`, `InteriorManager_c`, `Furniture_c`, Interiors/), the procedural and breakable objects
(`ProcObjectMan_c`, `BreakObject_c`, Objects/ProcObjects.h and BreakObject.h), the ragdoll's bones and IK chains
(`BoneNode_c`, `IKChain_c`, Ragdoll/), the water creatures (`WaterCreature_c`, Vehicles/WaterCreatures.h) and
`SurfaceInfos_c` (Core/SurfaceTable.h). A new class in one of those subsystems takes `_c`; everywhere else, `C`.
Their plain structs take `_t` (`BreakGroup_t`, `InteriorInfo_t`) and their enums `_e` (`FxQuality_e`, Effects/fx.h:13).

```cpp
class FurnitureLight_c { ... };   // Write, in Interiors/
class CFurnitureLight { ... };    // Not, in Interiors/
class CTrafficPattern { ... };    // Write, anywhere else
```

**Structs.** A struct that's a type of its own (passed around, a member's type) is named like a class:
`CStreamingStats` (Renderer/Streaming.h:146), `CMenuSettings` (Core/UserSettings.h). The original's other struct
names (`tHandlingData`, `script_effect_struct`) keep their form; don't add new ones in it. A struct nested in a class
needs no prefix: `CStreaming::StreamChannel`.

**Enums** are plain `enum`s named `eName` (88 of the 201 named enums in the headers; 8 are `EName`, and the rest
the original's plain names such as `AnimationId`): `eCrimeType`
(Core/Crime.h:6), `eShadowQuality` (Renderer/ShadowQuality.h:29), `ePerfOverlayRow` (Core/PerfOverlay.h:41). The
`_c` subsystems use `Name_e`. Values are upper case, with a prefix shared by the enum's values: `CRIME_NONE`,
`SHADOW_QUALITY_LOW`, `PERF_ROW_PEDS`. `src/Game` has no `enum class`: don't start one. An enum that a saved
structure holds keeps its size (docs/saves.md).

```cpp
enum eRainQuality { RAIN_QUALITY_LOW, RAIN_QUALITY_HIGH };   // Write
enum class RainQuality { Low, High };                        // Not
```

**Type aliases** use `using` (156 of them; the 27 `typedef`s left are in jpeg/ and RenderWare's C): `using int32 =
int;` (Core/dma.h). clang-tidy's `modernize-use-using` checks it.

**Templates** follow the class rules (`CPool<T, S>`, Templates/Pool.h:28; `TList_c<T>`, Effects/fxList.h:45) and take
their parameters as `template <typename T>` (63 of 79; `template <class T>` is the original's in a few headers).

## Members and variables

**Members take `m_`, static members `ms_`.** `m_pLod` (Core/Entity.h:118), `CStreaming::ms_memoryUsed`
(Renderer/Streaming.h:471). The original also has static members named `m_s...` (`CTimer::m_snTimeInMilliseconds`,
Core/Timer.h:36) and `s_...`: they keep their names, and new static members take `ms_` (761 static declarations with
`ms_`, 532 with `m_`).

**A type letter follows `m_` in the `C` classes.** After `m_` or `ms_` comes a letter for the type, then PascalCase:

| prefix | type | example |
|---|---|---|
| `m_b` | `bool`, `bool8` | `CStreamingBudget::ms_bTrace` (Renderer/StreamingBudget.h:59) |
| `m_n` | integer, an id or an enum held as one | `CPed::m_nPedState` (Peds/Ped.h:365) |
| `m_f` | `float` | `CPed::m_fCurrentHeading` (Peds/Ped.h:377) |
| `m_d` | `double` (sa_modern's few: the clocks' fractions) | `CTimer::ms_dTimeFraction` (Core/Timer.h:273) |
| `m_p` | pointer | `CPed::m_pPedIntelligence` (Peds/Ped.h:337) |
| `m_a` | array (then the element's letter: `m_af`, `m_an`) | `CPerfOverlay::ms_afGraphMs` (Core/PerfOverlay.h:132) |
| `m_vec` | `CVector` | `CPed::m_vecGroundOffset` (Peds/Ped.h:382) |
| `m_i` | `int`, in the tasks and peds as the original had it | `CTaskTimer::m_iStartTime` (Task/TaskTimer.h:7) |

That's 2,336 of 3,955 `m_` names and 422 of 650 `ms_` names in the headers; the rest are the original's PascalCase
(`m_LastWeapon`) or plain words (`m_flags`), which stay. A name known from Android or the DWARF stays as it is, even
where its letter is wrong (`float m_nHealth`, Peds/Ped.h:372).

The `_c` subsystems don't use type letters: `FxSystemBP_c::m_length`, `m_loopIntervalMin` (Effects/fxSystem.h:105),
`TList_c<FxSystem_c> m_fxSystemList` (Effects/fxManager.h:40). Only 23 of their 296 member names have one. New
members there are `m_camelCase`.

```cpp
float m_fFadeTime;        // Write, in a C class
float m_fadeTime;         // Write, in a _c class
float fadeTime;           // Not: no m_
static float m_sFadeTime; // Not: a new static is ms_
```

**Locals and parameters are camelCase; pointers take `p`.** 92% of the pointer parameters in the headers (3,967 of
4,322) and 90% of the pointer locals (4,165 of 4,644) start with `p`: `const char *pText`, `bool8 *pValid`
(CStreamingBudget::ParseChoice, Renderer/StreamingBudget.h). Other parameters and locals are plain camelCase
(`sinceLetGo`, `index`, `wide`): about 4,000 of the 9,900 scalar locals, against 3,250 with a type letter (`fDist`)
and 2,400 in PascalCase, the original's. The type letter is allowed where the code around it uses one; don't add
PascalCase locals.

**Constants and macros are upper case with underscores**, named for their subsystem: `STREAMING_BUDGET_AUTO_START`
(Renderer/StreamingBudget.h), `PERF_OVERLAY_GRAPH_FRAMES`, `USER_SETTINGS_VOLUME_MAX` (Core/UserSettings.h). A
constant is a `#define` (4,900 of them) or a `static const` with the same name (709). A macro that is an expression is
bracketed whole and brackets each argument (Core/dma.h's shared helpers).

### The game's integer and bool types

`src/Game` uses the game's own types from Core/dma.h, not `int32_t` and its family. dma.h defines two families, and
both are the original's (Android's dma.h has the same two, and its source uses both):

- lower case: `int8`, `uint8`, `int16`, `uint16`, `int32`, `uint32`, `uint64`, `bool8`;
- capitalised: `Int8`, `UInt8`, `Int16`, `UInt16`, `Int32`, `UInt32`, `Int64`, `UInt64`, `Bool8`.

The lower-case family is the larger one (about 13,400 uses against 10,400 in `src/Game`), and most folders use it
almost alone: Animation, Collision, Effects, Interiors, Ragdoll, Task, Pipes. Audio (1,778 capitalised against 45),
the scripts (Control, 2,618 against 883) and Text use the capitalised one; Core, Renderer, Peds, Vehicles and
SaveLoad have both.

- **Everything sa_modern adds uses the lower case family,** in a new file and in an existing one, even where the
  file around it uses the capitalised family (Audio, Control, Text): a new member, function, local or parameter is
  `int32`, not `Int32`. The one exception is a signed 64-bit integer: dma.h has no `int64`, so it's `Int64`.
- **PC's own declarations keep their family.** Don't change one only to restyle it; a declaration sa_modern added
  earlier in the capitalised family moves to lower case (#6145).
- **`bool` for locals, parameters and return values; `bool8` for a byte flag the original's layout holds** (a saved
  structure's member, a member PC had as a byte). `src/Game` has `bool` on 7,110 lines and `bool8`/`Bool8` on 2,400.
- `int`, `float` and `char` stay where PC has them; `u_native` and `s_native` (Core/dma.h) hold a pointer's bits.
- A unit that includes no game header and is tested alone (Core/UserSettings.h, SaveLoad/SaveTranslationCore.h,
  the PS2 disc reader) uses the C++ library's types (`int`, `uint8_t`).

```cpp
int32 numSlots = 0;        // Write, in a new file of src/Game
int32_t numSlots = 0;      // Not
```

## Where state lives

**State belongs to the class that owns it.** A value the game keeps between calls is a member (`m_`) of the object it
describes, or a static member (`ms_`) of the subsystem's class. Find the class that owns it before adding a variable,
and add it there. **No new loose globals**: no new `extern` variable in a header, and no new file-scope `static`
variable in a `.cpp`.

```cpp
// Write: the overlay's state is CPerfOverlay's (Core/PerfOverlay.h:150)
static PsMemoryInfo ms_Memory;
static bool ms_bMemoryRead;

// Not: a loose file-scope global in PerfOverlay.cpp
static PsMemoryInfo gMemory;
```

`src/Game` still has about 1,170 file-scope `static` variables in its `.cpp` files and 310 `extern` variables, most
of them PC's. **PC's globals keep their names and places** (`TheCamera`, Core/Camera.h:1180; `gfLaRiotsLightMult`,
Core/Globals.h): don't move them into a class or rename them, since their names are the original's. The few added
before this guide (Renderer.cpp's `ChosenLookAhead`) are being moved into their classes.

**Counters and statistics belong to their subsystem's class.** The streaming's figures are `CStreamingStats`' `m_`
fields (Renderer/Streaming.h:146), filled by `CStreaming::GetStats`; the budget's counts are `CStreamingBudget`'s
statics (`ms_nLetGo`, `ms_nThrash`, Renderer/StreamingBudget.h). The performance overlay reads them; it doesn't keep
its own copies of another subsystem's counts.

**New settings go through sa.ini**, never a new file, registry value or environment variable for players:

1. add the key to `CUserSettings::ms_aKeys` in Core/UserSettings.cpp (its section and the comment written above it);
2. add its name, range and default to `CUserSettings::ms_aNamedKeys` there (`NamedKey::BOOL`, `NUMBER` or `TEXT`), so
   it's checked as it's read;
3. read it with `CUserSettings::GetNamed` (or `CUserSettings::Get` for a whole section) into the owning class's `ms_`
   member, and write it with `CUserSettings::SetNamed`;
4. add its row to [docs/settings.md](settings.md).

`CStreamingBudget::ms_nMemoryChoice` and the `StreamingMemory` key (#6066) are the model. An environment variable is
for tests and traces only (`GTASA_STREAMING_TRACE`), read once into a member.

## Methods and functions

**Methods are PascalCase** (10,856 of 10,923 declarations in the headers): `CStreamingBudget::StartSecond`,
`CPerfOverlay::BeginFrame`. RenderWare plugin callbacks keep RenderWare's names (`pluginExtraVertColourStreamWriteCB`).

**Accessors and tests take `Get`, `Set`, `Is`, `Has`, `Can`**: `CTimer::GetTimeStep` and `SetTimeStep`
(Core/Timer.h:130), `CPed::IsPlayer`, `CTimer::HasPassed` (Core/Timer.h:214), `CStreamingBudget::IsWide`. A test
returns `bool`.

**Free functions only where PC has them** (`FindPlayerPed`, the `As...` helpers below). New code is a static member
of the class it belongs to, and a helper only that class's `.cpp` uses is a private static member, not a file-scope
`static` function.

```cpp
class CStreaming {
  static Int64 GetBudgetStep(); // Write
};
static Int64 GetBudgetStep();   // Not, in streaming.cpp
```

**Const-correctness, as #6130 did it.** A method that doesn't change its object is `const`
(`CEntity::GetRwClump() const`, Core/Entity.h:220). A pointer or reference parameter the function only reads is
`const`. A function that keeps or writes through a pointer takes it non-const, so its callers need no `const_cast`
(the events that `REGREF` their entity, Event/Events.h). A const method that has to update a cache marks those
members `mutable` (`CTaskTimer::m_iStartTime`, Task/TaskTimer.h:7). A method that changes its object isn't `const`,
even if PC's was (`CVehicle::CanPedJumpOutCar`).

**Virtual overrides say `override`, without `virtual`** (2,747 `override`s; no line has both): `bool
IsSimpleTask() const override` (Task/Task.h). clang-tidy's `modernize-use-override` checks it.

## Inlines go in their own header

An inline function, or an inline method defined outside its class, is in the header of the class it belongs to, never
in another unit's header or in the `.cpp` that first needed it. `AsBoat` is in Vehicles/Boat.h, `AsPed` in
Peds/Ped.h:723, `CPtrNode::GetEntity` in Core/PtrList.h:29. Don't move an inline to another header to make something
compile; include the right header.

## No system calls in src/Game

The game's code doesn't call the operating system. Files, memory, time, threads, windows and input go through the
platform layer: `skeleton/platform.h`'s `ps...` functions (`psGetMemoryInfo`, `psTimer`, `psPathGetSeparator`,
`psWindowSetText`), `win/osw.h`'s, `CFileMgr` (Core/FileMgr.h) for files, `CTimer` for time and `CMemoryMgr`
(RwStuff/MemoryMgr.h) for memory. Each platform implements them: Windows in `src/Game/win/osw.cpp`, Linux and macOS in
`port/linux/platform/` (`memory_linux.cpp`, `memory_macos.cpp`, `osw_linux.cpp`, and `ps_files.cpp` and
`ps_threads.cpp` on POSIX). Otherwise porting the game to
another system is close to impossible.

```cpp
PsMemoryInfo memory;
psGetMemoryInfo(&memory);          // Write (streaming.cpp:2026)
GlobalMemoryStatusEx(&status);     // Not, in src/Game outside win/
```

A new platform need is a new `ps...` function in `skeleton/platform.h`, with each platform's definition, as #6066
added `psGetMemoryInfo`. #6143 moved PC's own Win32 calls and the `getenv` reads there, so `src/Game` has none left
outside `src/Game/win/`: the test switches (`psGetEnvironment`), the clocks (`psGetPerformanceCounter`,
`psGetLocalTime`), threads and locks (`psThreadCreate`, `psMutexCreate`, `psSleep`), files and folders
(`psFileOpenRead`, `psFileFindFirst`, `psFileReplace`, `psFolderSetCurrent`; `skeleton/platform_files.h`'s
`psFileCommit` and `psFileMoveOver` for a unit that reads no game header, CUserSettings), the shell's links
(`psShellLinkGetTarget`) and the input devices' reads (`psMouseGetState`, `psPadGetCaps`). A structure the platform fills keeps the game's own copy of its
layout (`PsLocalTime`, SYSTEMTIME's in the save; `CJoyState`, DIJOYSTATE2's), asserted against the system's in its
platform unit.

The only exceptions are device APIs, as RenderWare's Direct3D 9 driver in `src/RenderWare` is one: the DirectSound
device units (AEAudioHardwarePC.cpp, AEAudioChannel, AEStaticChannel_PC.cpp, AEStreamingChannel.cpp,
AESmoothFadeThread.cpp's DirectSound calls, eax.h; the ports compile them on OpenAL) and RenderWare's Direct3D 9 code
in the game (the pipelines, d3d9raster.c, d3d9texdic.c, TexturePool.cpp, and the D3D9 render state names a few units
set through RenderWare). `tools/check-system-calls.py`, run by gates' `format` job, fails on an operating system's
header or function anywhere else in `src/Game`, and lists those exceptions with their reasons.

**Platform code sits behind its platform's define** (`PLATFORM_LINUX`, `_WIN32`, `_WIN64`, `__APPLE__`), never a
project-wide switch, and lives in the platform layer: a `ps...` function's definitions in `src/Game/win/` and
`port/linux/platform/`, not an `#ifdef` around a system call in the game's code.

## Casts

**No C-style pointer casts in new code** (#6074). `src/Game` went from about 8,400 to the exceptions below. In order
of preference:

1. **A typed helper**, where one fits. Each is in its class's own header, tests the type in a debug build
   (`GTASA_TYPE_ASSERT`, Core/TypeCheck.h) and has a `const` overload:

   | helper | from | header |
   |---|---|---|
   | `AsPed`, `AsVehicle`, `AsObject`, `AsBuilding`, `AsPhysical` | `CEntity *` | Peds/Ped.h, Vehicles/Vehicle.h, Objects/Object.h, Buildings/Building.h, Core/Physical.h |
   | `AsAutomobile`, `AsBike`, `AsBmx`, `AsBoat`, `AsHeli`, `AsPlane`, `AsTrain` | `CVehicle *` | Vehicles/Automobile.h, Bike.h, Bmx.h, Boat.h, Heli.h, Planes.h, train.h |
   | `AsPlayerPed`, `AsCopPed` | `CPed *` | Peds/PlayerPed.h, Peds/copped.h |
   | `AsVehicleModelInfo`, `AsPedModelInfo` | `CBaseModelInfo *` | ModelInfo/VehicleModelInfo.h, PedModelInfo.h |
   | `AsTask<T>`, `AsEvent<T>` | `CTask *`, `CEvent *` | Task/Task.h:76, Event/Events.h:155 |
   | `CEntity::GetRwClump`, `GetRwAtomic` | `m_pRwObject` | Core/Entity.h:220 |
   | `CPtrNode::GetEntity` | a list node's `void *` | Core/PtrList.h:29 |
   | `CPedIntelligence::GetNearbyPed`, `GetNearbyVehicle` | the scanners' `CEntity **` | Peds/PedIntelligence.h:941 |
   | `CPool<T, S>::SlotPtr` | a pool slot | Templates/Pool.h:53 |
   | `TList_c<T>` | `List_c`'s items | Effects/fxList.h:45 |
   | `RwRenderStateSetValue` | a render state's value (no `(void *)` cast) | RwStuff/RenderState.h:13 |
   | `REGREF`, `TIDYREF` with a `CPed **` or `CVehicle **` | `(CEntity **)&m_pX` | Core/dma.h, Core/Entity.h |

   Use a checked helper only after the type test it repeats (`GetIsTypePed()`, `GetVehicleType()`), or where the
   code knows the type; a cast without a test stays a `static_cast`, so a debug build never asserts on PC's own
   assumptions. A new helper of this kind goes in its class's header, in the same form.
2. **Better types**: a parameter or member declared as the type it always holds, `void *` data given its real type,
   a `const` that's right, so no cast is needed.
3. **A named cast**: `static_cast` (1,311 now) for a downcast without a test or `void *` data;
   `reinterpret_cast` (711) only for raw bytes, file data and pointer-integer conversions; `const_cast` (35) only
   where an API forces it (RenderWare's const returns).

```cpp
if (pEntity->GetIsTypePed())
  AsPed(pEntity)->SetMoveState(PEDMOVE_STILL);           // Write
if (pEntity->GetIsTypePed())
  ((CPed *)pEntity)->SetMoveState(PEDMOVE_STILL);        // Not
AnimBlendUpdateData *pUpdate =
    static_cast<AnimBlendUpdateData *>(pData);         // Write, void * callback data
                                                       // (Animation/AnimBlendUpdate.cpp:266)
```

**Left as they are, on purpose:**

- **Script variables**: `*(float *)&ScriptParams[n]`, the `pGlobalVar` / `pLocalVar` reads and
  `pCurrentProgramCounter` (Control/script8.cpp:202).
- **SaveLoad's serialisers**: their reads and writes keep their exact form and bytes (PCSave.cpp:142, docs/saves.md).
- **RenderWare plugin offsets**: `RWPLUGINOFFSET`-style access such as `ms_envMapAtmPluginOffset`
  (Pipes/MBR/CustomCarEnvMapPipeline.h:111) and the DN pipeline's geometry extension.
- **RenderWare's C files** (`src/RenderWare`, 99 `.c` files): C has no named casts.

## Fixes and comments

**A fix replaces PC's code** (no switch, no setting) **with a comment saying what PC did and why it changed**, at the
fix, in the past tense:

```cpp
// PC read the last %d straight into m_produceSparks, a byte, so sscanf
// wrote three bytes past it (...); it's read into an int now and its low byte
// kept, PC's value                               (Core/FileLoader_overlay.cpp:1300)
```

**A fix taken from SilentPatch** says so at the fix, in this form (186 of them):
`// Fix from SilentPatch (MIT, by Silent): <what>` (Audio/AEPedSpeechAudioEntity.cpp:247). The pull request says
"from SilentPatch" too.

**Names stay honest.** A name from Android's source, libGTASA's DWARF or the RenderWare SDK is used as it is. Where
none is known, choose a name in these conventions and say so: `// real name unknown: named for what it returns (was a
(CPed *) cast at each use)` (Peds/Ped.h:721), `// ... (was unk_60090)` (Audio/AEStreamingChannel.h:60). Code that
isn't PC's at all says that instead: "Real names unknown: none of this is PC's" (Renderer/StreamingBudget.h).

**Issue numbers** are written `#NNNN` in brackets or as the comment's start: `// #5721: Renderer.cpp's
STREAMING_LOOK_AHEAD_MS`, `(#6066)`, `(#4427, ubG)`. Another repository's issue is `Almamu/<repo>#NNNN`. Comments
say what the code does and why, in plain sentences; code that isn't PC's says so at its start (`// Not PC's (#6075):
the performance overlay`, Core/PerfOverlay.cpp:3).

## Times

A time compared with a clock, or a step of the clock, goes through CTimer's helpers (`HasPassed`, `HasReached`,
`IsAhead`, `GetTimeSince`, `IsNewStep`, `GetStepsElapsed`): [docs/timers.md](timers.md).

## Includes and files

**Headers use `#pragma once`** (407 of 419; the 12 without are the precompiled headers), at the top, after the
header's opening comment where it has one.

**Includes are relative to the including file** (`"../Core/dma.h"`, `"Fire.h"`), with RenderWare's and the system's
in `<>`. A new `.cpp` includes its own header first, then a block of `<...>` headers, then the game's, and clang-format
sorts each block (Core/PerfOverlay.cpp:1-43). An include that only one name needs says which:
`#include "../skeleton/platform.h" // psGetMemoryInfo`. Where order matters, give it its own block with a comment
([CONTRIBUTING.md](../CONTRIBUTING.md#code-style)).

**Adding, moving or removing a file**: the CMake and `ide/vs2025` project steps are in
[CONTRIBUTING.md](../CONTRIBUTING.md#adding-moving-or-removing-a-file). A new file starts with a comment saying what
it's for and whether it's PC's.

## Other forms

- **`nullptr`**, not `NULL` or `0`, for a null pointer (6,717 against 518 `NULL`s left in RenderWare-facing and
  Windows-only code). clang-tidy's `modernize-use-nullptr` checks it.
- **`auto`** only where the type is spelled on the same line or is an iterator or lambda (63 uses:
  `auto found = ms_idsByKey.find(key);`). Write the type everywhere else.
- **The C++ standard is C++17** (`ide/vs2025`'s `stdcpp17`). The C++ library is fine in new code that isn't saved
  or hot (`std::vector`, `std::string` in CUserSettings); the game's own structures keep their fixed arrays, and saved
  structures keep their layout (docs/saves.md).
- **`static_assert`** a size or a bound that code relies on (the save layouts, `NUM_SCRIPT_CHECKPOINTS` against
  `MAX_NUM_CHECKPOINTS`).
- **No new `#ifdef` switch for a fix or a feature**; a feature a player chooses is a setting (above).
