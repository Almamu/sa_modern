# 2026-12-29: PDB layouts file and complete symbols from the PDB

**Done**:
- `tools/layouts.py` reads the build's PDB through Windows' dbghelp (ctypes, no LLVM tools needed) and writes
  `gta_sa.layouts.txt` next to the exe: `class`, `base` and `field` records with sizes and byte offsets, using the
  same header line as `gta_sa.symbols.txt`. `tools/windows.py` runs it after linking; x64 builds require the file,
  x86 builds keep the exe if dbghelp cannot read the 32-bit PDB. Releases copy it when present.
- `tools/linksymbols.py` merges the PDB's public symbols (linker-decorated names, including aliases and symbols the
  link map omitted) and private/static data symbols (readable PDB names) into `gta_sa.symbols.txt`, so one file
  describes the build. Existing map names stay authoritative; unsupported/failed dbghelp reads are reported without
  losing the map symbols.

**Learned**: the PDB public stream names decorated symbols such as `?LoadAnimFile@CAnimManager@@SAX...$$CBD@Z`
that the map reader skips when `$` appears; enumerating publics separately with `SYMOPT_PUBLICS_ONLY` recovers them.
Default symbol enumeration gives private/static globals under their readable names (`AudioEngine`,
`CTimer::ms_...`). Layout generation from the x64 release PDB matches the existing layout records for game classes
(all 1,255 field/size references in the external consumer resolve; extra template/opaque classes are harmless).

**Next**: use the shipped layouts file and complete symbols from external tools; no build-time memory-link table
needs updating just because a new sa_modern build shifts addresses.
