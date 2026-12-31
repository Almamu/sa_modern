# Your PS2 disc's map, models and textures (#5949)

sa_modern can draw the PlayStation 2 version's own map, models and textures, read from **your own** PS2 disc of the
game. There's no setting: the game looks at its files and uses the PS2's when it finds them, in either of two places:

- **a resource pack** (since gtasamf 0.7): the disc's files in a folder of their own, which you turn on and off in the
  Mods window (F10) and which leaves the game's own files as they are;
- **the game's own folders**, copied over its files.

Nothing of the disc is shipped with sa_modern, and nothing of it is needed otherwise.

## The disc

Only the **PAL release, SLES-52541, version 1.03** is recognised: the game checks each file below by its contents (the
images by their size, entry count and directory, the map's files by their bytes).

## What to copy

The same files in both places:

| From the disc | Into the pack, or the game's folder |
|---|---|
| `MODELS\GTA3.IMG`, `MODELS\GTA_INT.IMG`, `MODELS\CUTSCENE.IMG`, `MODELS\PLAYER.IMG` | `models\` (over `gta3.img`, `gta_int.img`, `cutscene.img`, `player.img`) |
| everything in `DATA\MAPS\` but `OCCLU*.IPL`, `TUNNELS.IPL` and `AUDIOZON.IPL` | `data\maps\`, folder for folder |
| `DATA\PLANTS.DAT` | `data\` |

### As a resource pack

Make a folder in gtasamf's resource packs' folder, `resourcepacks/PS2 (your disc)/` (any name; the folder is beside
gtasamf's `mods/`, in the user folder on Linux and macOS, and the `PACKS` line of gtasamf's session log names it), and
copy the files above into it, `models/` and `data/` as in the table. The disc's `DATA\GTA.DAT` may go in too: it's PC's, line
for line. Then start the game: the pack is on in the Mods window's resource packs, and turning it off, or moving
packs that replace its files above it, takes effect at the next start.

- **The check.** At its start gtasamf asks the game about each pack it's going to use. A pack with any of the disc's
  map (its `gta3.img`, its `gta_int.img`, or a map file where PC's differs) must have all of it, by the same
  checks as below: otherwise it's refused, the Mods window says why next to it (for example "models\gta3.img is
  the PS2 disc's, but these aren't: DATA\MAPS\LA\LAn.IDE"), and the game starts with PC's map. Every other pack is
  used as it is.
- **In use** when the map's files in effect are the pack's: gtasamf serves them in place of the game's, alone or merged
  with a pack above it. The output says `PS2 assets: the PS2 disc's map, models and textures from the resource pack
  "<name>"`, with where `gta.dat` came from.
- **Packs above it** win by name, as for any packs: a pack with one of PC's textures shows that texture. One that
  replaces every map file of it leaves PC's map; one that replaces only some stops the game at start-up with a
  message naming them, as a half-copied folder does.

### Over the game's own files

Keep a copy of your game's own files first: the copy replaces them. Copy the files above into the game's folder.

**Don't copy anything else.** The disc's `AUDIO`, `TEXT` and `MOVIES` aren't PC's formats, and the rest of its `DATA`
(the script, `OBJECT.DAT`, `POPCYCLE.DAT`, `TIMECYC.DAT`...) is kept as PC's on purpose. If one of the files PC's are
kept for was copied anyway, the game's output says so (`PS2 files: ... is the PS2 disc's`); put your own back.

On Linux, where names differ by case, `data\maps` may end up with both your `LAn.IDE` and the disc's `LAN.IDE`. That's
fine: the game takes the one that matches the rest of the map.

The map goes together: the IDs in its IDE files, its IPL files and the two big images refer to each other. With some of
them the PS2's and some PC's, the game stops at start-up with a message naming the files to copy (or to put back),
rather than starting a broken world. `cutscene.img`, `player.img` and `plants.dat` work either way.

## What the game does with them

- **The PS2's:** the textures and models are read and decoded natively, for every renderer. Also taken from the disc:
  the map's placement, the PS2's population culling (`cull.ipl`) and its plants.
- **PC's:** the script, the texts, the audio, the occlusion, the tunnels, the audio zones, `object.dat` and
  `popcycle.dat`. Where a PS2 model has a shorter draw distance than PC's, PC's is used: release archives carry PC's
  distances in `data\pc-map.txt`, as names and numbers only.
- **Two fixes:** the disc's `GEN_INTB.IPL` and `GEN_INT5.IDE` carry the two bugs that sa_data_files fixed for PC. The
  release's `ps2\` folder has them fixed, and the game reads them from there, in both layouts (a pack's, while the pack
  is the only one with that file).
- **The release's map fixes pack** (`resourcepacks/sa_modern map fixes/`, sa_data_files' fixes of PC's map: its
  `pack.ini` says `requires = pc-map`) is refused while the PS2's map is in use, copied over the game's files or as a
  pack checked before it (gtasamf checks packs from the top of its list down, and the release's sit at the bottom):
  the Mods window shows why. With the PS2's pack below it, the game stops at start-up naming the map files it takes
  over, as for any pack that replaces them: move it down, or turn it off. The other pack, `sa_modern fixes` (the time
  cycle, `object.dat`, `peds.ide`, which the PS2's set keeps as PC's), stays on.
- **PS2 Visuals** (Display > Graphics) is separate: it gives the PS2's look to whichever models are used.

## Saves

Saves stay PC's format on disk whichever files are used, and whichever layout:
- **With the PS2's files**, the game translates what differs: model ids by name, and the map's buildings by model and
  position.
- **What PC's map has no equal for** is kept in a record at the end of the save, which only a game with the PS2's files
  reads.
- **Moving saves between PC's files and the PS2's** works both ways: a save made with PC's files loads with the PS2's,
  and back. Anything the other set can't hold is skipped and noted in the output, never a crash.
