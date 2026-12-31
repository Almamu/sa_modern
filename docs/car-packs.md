# Car packs (#6065)

A car pack adds vehicles to the game with new model ids, handling lines, colours, sounds and car groups. sa_modern
reads the same data files as PC 1.0, and each of them accepts new entries without needing them: a stock game is PC's,
and a file a pack doesn't change stays PC's. This page says what each file takes past PC's limits. docs/saves.md
("Mod models and the ids past PC's") says how a save keeps a pack's cars and colours, and what happens when the pack is
taken out.

## Model ids

A vehicle's `.ide` line can use any id below PC's 20000 that's free, or one past the stock ranges, 26316 to 32767
(docs/saves.md, "The ids"). PC's own 400-611 bound (#6102's) is gone. A vehicle that isn't one of PC's 400-611 is saved
by name, with PC's look-alike of it in PC's form of the save.

## handling.cfg

The file is PC's. Each line's name is matched whole (PC took the first of its 210 names that started the line's, so a
pack's `INFERNUS2` overwrote PC's `INFERNUS`).

- A main line with a name PC's list hasn't is an entry of its own, after PC's (handling ids 210 and up, up to 1024 of
  them). PC wrote it past its table, over the bikes' data.
- A bike (`!`), flying (`$`) or boat (`%`) line for such a name gives that entry its own bike, flying or boat data (up
  to 256 of each). One for a name that has no main line is left out, with a log line: PC wrote it past its tables.
- An `.ide` line naming a handling no line gives takes PC's first (LANDSTAL's), with a log line: PC read the bikes'
  data as its handling.

`cHandlingDataMgr` (`mod_HandlingManager`) keeps PC's layout; the new entries are in its static members.

## carcols.dat

Up to 256 colours in the `col` section (PC's 128; PC wrote the ones past its table over what followed it). A `car` or
`car4` line may use any of them. A line for a car the game hasn't loaded is passed over, with a log line: PC wrote its
colours through a null model and crashed.

A save holds a car's colours in bytes, and PC 1.0 has 128: a colour past them is written in PC's form as the nearest
of PC's 128 (by RGB), and kept in the save's record. A generator's 255 still means "the car's own colours", as on PC.

## data\gtasa_vehicleAudioSettings.cfg

Optional. The vehicles' engine, horn, door and radio settings by their `.ide` names, the file Open Limit Adjuster and
fastman92's limit adjuster read. One vehicle a line: its name and the 14 values of PC's `tVehicleAudioSettings`, in
the structure's order:

| column | field | type |
|---|---|---|
| 1 | the model's `.ide` name | text |
| 2 | `VehicleAudioType`, the kind of vehicle sound (as in PC's table) | integer |
| 3 | `PlayerBank`: the engine bank for the player's vehicle | integer |
| 4 | `DummyBank`: the engine bank for the others | integer |
| 5 | `BassSetting` | integer |
| 6 | `BassFactor` | float |
| 7 | `EnginePitch` | float |
| 8 | `HornType` | integer |
| 9 | `HornPitch` | float |
| 10 | `DoorType` | integer |
| 11 | `EngineUpgrade` | integer |
| 12 | `RadioStation` | integer |
| 13 | `RadioType` | integer |
| 14 | `VehicleAudioTypeForName` | integer |
| 15 | `EngineVolumeOffset` | float |

Values are separated by spaces or tabs. A line starting with `;` or `#` is a comment, and `;the end` ends the file. A
line for a name that isn't a loaded vehicle, or with fewer values, is left out with a log line. A vehicle the file
names takes its line; any other takes PC's table's entry (models 400-630), and a vehicle past that table takes its
look-alike's (PC read past the table). The file is read once, after the `.ide` files.

## cargrp.dat

A group's line can list 256 cars (PC's 23; #6064 took it to 64), and a line can be 4096 characters long. The game keeps
up to 512 vehicle models streamed in at once in its loaded group and vehicle structures (PC's 23 and 50; #5778 took
them to 212).
