# 2026-12-25: gtasamf's mods: radar blips in their colour, and the faster mod runtime (gtasamf#11)

**Done**
- `src/Game/Core/GtasamfGame.cpp` (not PC's): a mod's blip is recoloured with
  `CRadar::ChangeBlipColour` once it is made. Before, every one was light yellow: Collectibles on
  Radar's kinds all looked the same.
- `thirdparty/gtasamf` at 938c514 (still gtasamf's 006 branch). Mods run on WAMR's fast interpreter
  (about 30 times faster on the script runtimes), Lua's errors don't need WebAssembly exception
  handling any more, the Lua binding passes structures as their fields, the three ports of
  issue #11 (ExGangWars, Collectibles on Radar, Achievements) are in, and retail gets the same blip
  colour fix.

**Learned**
- `CRadar::SetCoordBlip` ignores its colour argument: every new coordinate blip is
  `BLIP_COLOUR_DESTINATION`, and the scripts recolour it (as PC does).
- On macOS (arm64, Metal), a run with `GTASA_PORT_TRACE` set crashes at start: `RQBackend.cpp`'s
  static `SelectTheOne` logs (its trace line) through `PortLogInfo` before the port log's
  fmtlog state is constructed (static initialisation order). Runs without the variable are fine.
  Reported as an issue.

**Checked**
- macOS arm64 (the user's Mac, a RelWithDebInfo build of main with this gtasamf): all eight mods
  load (the three ports and the five conformance mods, every one fail=0); a typed cheat
  (WHOATEALLTHEPIES) unlocks "I'll Have Two Number 9s" with gtasamf's notification, still unlocked
  after a restart; gtasamf's Mods window lists them; Collectibles' blips in their colours with this
  change (the before/after in the PR).

**Next**
- The submodule moves to gtasamf's main when its spec 006 merges.
