# Your PS2 disc's map, models and textures (#5949)

sa_modern can draw the PlayStation 2 version's own map, models and textures, read from **your own** PS2 disc of the
game. There's no setting: the game looks at the files in its folders and uses the PS2's when it finds them there. Nothing
of the disc is shipped with sa_modern, and nothing of it is needed otherwise.

## The disc

Only the **PAL release, SLES-52541, version 1.03** is recognised: the game checks each file below by its contents (the
images by their size, entry count and directory, the map's files by their bytes).

## What to copy

Keep a copy of your game's own files first: the copy replaces them.

| From the disc | Into the game's folder |
|---|---|
| `MODELS\GTA3.IMG`, `MODELS\GTA_INT.IMG`, `MODELS\CUTSCENE.IMG`, `MODELS\PLAYER.IMG` | `models\` (over `gta3.img`, `gta_int.img`, `cutscene.img`, `player.img`) |
| everything in `DATA\MAPS\` but `OCCLU*.IPL`, `TUNNELS.IPL` and `AUDIOZON.IPL` | `data\maps\`, folder for folder |
| `DATA\PLANTS.DAT` | `data\` |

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
  release's `ps2\` folder has them fixed, and the game reads them from there.
- **PS2 Visuals** (Display > Graphics) is separate: it gives the PS2's look to whichever models are used.

## Saves

Saves stay PC's format on disk whichever files are used:
- **With the PS2's files**, the game translates what differs: model ids by name, and the map's buildings by model and
  position.
- **What PC's map has no equal for** is kept in a record at the end of the save, which only a game with the PS2's files
  reads.
- **Moving saves between PC's files and the PS2's** works both ways: a save made with PC's files loads with the PS2's,
  and back. Anything the other set can't hold is skipped and noted in the output, never a crash.
