# Companion mods and the symbols file

sa_modern ships `gta_sa.symbols.txt` and, in the Windows release archive, `gta_sa.pdb`. Those two files are enough for
an external companion mod to verify the build, resolve functions and globals by name, and read structure layouts
without changing sa_modern or linking against its source. This note records what an external mod (SA:COOP on the
v0.4.0 x86-64 release) already relies on, and lists optional additions maintainers may want to consider. None of the
items below is required for external mods to work today.

## What works today

- **Build identity and names.** `gta_sa.symbols.txt` starts with `# gta_sa.exe ... sha256 <sha256>` and lists
  `<hex address> <linker name>` lines, with an optional tab-separated readable name. Comparing the running module's
  SHA-256 with the header and rejecting unknown builds catches a mismatch before any address is used. Addresses are
  file addresses relative to the image base, so the same resolver works for any base.
- **Structure layouts.** The PDB carries class sizes, base classes and field offsets. A mod can read it with
  `llvm-pdbutil` once per release and cache a layout table keyed by the executable SHA-256. This is how SA:COOP
  obtains field offsets for x86-64; no format or build change in sa_modern is needed.
- **Loading.** A launcher or small injector can start the game suspended, load the mod's DLL and resume it. A
  built-in loader or plugin directory would be convenient, but it is not a prerequisite; injection leaves release
  archives and normal game startup unchanged.
- **Display settings.** Companion overlays drawn through Direct3D 9 depend on the D3D9 renderer and on `sa.ini`'s
  `WindowMode` setting being file-configurable. Writing `WindowMode=windowed` while leaving the resolution list alone
  works for windowed multi-client sessions.

## Optional things that would help external mods

1. **Private data symbols.** `gta_sa.symbols.txt` lists public functions and data. Some variables a mod needs are
   private or static in the PDB (about 6,300 in v0.4.0 x64); they can be dumped with
   `llvm-pdbutil dump -globals gta_sa.pdb` and matched by module/RVA, but that requires carrying the PDB on the user's
   machine. If the symbols file ever gains an optional private-globals section (or a sibling file), mods would need
   only shipped symbol data. Keeping the current format stable is enough for now.
2. **Inlining and hook points.** Link-time code generation inlines some functions that a legacy mod hooks by address,
   so they have no entry in the symbols file. In v0.4.0 x64 this affected `CRunningScript::ReadArrayInformation`,
   `CCutsceneMgr::CreateCutsceneObject`, `CCutsceneMgr::SetCutsceneAnim` and
   `CAEVehicleAudioEntity::ProcessPlayerTrainBrakes`. A mod can detect the missing symbol and skip or replace the
   hook, which is safe; if any of these is later considered part of an external contract, keeping it out-of-line (or
   documenting that it is inlined) would make the behaviour consistent across releases.
3. **Folded aliases.** Several functions share one address after folding (for example 189 aliases at
   `CDebug::DebugDisplayTextBuffer`). The symbols file lists all aliases; documenting that duplicate addresses are
   expected would keep name-based resolvers from treating them as an error.
4. **Optional layout artifact.** A generated `gta_sa.layouts.txt` next to the symbols file, produced during the
   build from the same debug information, would save mods from parsing the PDB. SA:COOP currently generates its own
   table from the shipped PDB, so this is only a convenience.

## Compatibility expectations

The most useful guarantees for a companion mod are the ones already present: the SHA-256 in the symbols header,
name addresses relative to the image base, PDB availability in the Windows archive, and `sa.ini` remaining
file-editable. A short section in the modding documentation pointing at those facts would let other mods follow the
same path.
