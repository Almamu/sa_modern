# 2026-12-24: Traffic Variety, more of the zone's car models and fewer clones (#5807)

**Done**
- sa.ini `[Game] TrafficVariety` (docs/settings.md), `0` (PC's, the default) or `1`, read at the start with the vehicle
  limit (`CStreaming::ChooseVehicleModelLimit`).
- Display > Other's Traffic Variety row, after Skip Intro (the user's choice of page; there's no Game page), in both
  menu styles (the PS2 style's page is built from PC's). It applies at once (`CStreaming::SetTrafficVariety`: the flag
  is read on every model streamed in and every car made; when switched on, PC's next-car countdown, at most 14 s,
  runs out first), and Other's Restore Defaults sets it Off. Its label, FED_TRV, is sa_data_files#24, pinned here.
- With `1`:
  - `StreamVehiclesAndPeds` calls `CStreaming::StreamVarietyCar` in place of PC's one `StreamOneNewCar` every 350
    frames. It asks for a new model every 25 of PC's frames (1 s) while fewer than 16 of the zone's models are loaded
    (`m_AppropriateLoadedCars`), and every 125 (5 s) once they are, letting the zone's most used model that has no car
    in the world go first, so the set keeps changing. The new model is still PC's own choice (`StreamOneNewCar`: the
    taxis first, a car group picked by popcycle.dat's percentages, a model of it not loaded).
  - `CCarCtrl::ChooseModel`'s normal cars come from `CLoadedCarGroup::PickVariedCar`: the zone's loaded models, each
    weighted by its vehicles.ide frequency divided by the square of one more than its copies in the world (the whole
    vehicle pool), with the player's vehicle counting as 4 copies. PC's rules stay (suppressed and script-blocked
    models, models being streamed out, 3 references).
  - The gangs', dealers', cops', boats' and parked cars are PC's. Nothing outside the zone's car groups is loaded or
    picked.
- Population.cpp includes Heli.h: the vehicle pool's storage is sized by `CHeli`, which the 32-bit builds didn't see.

**Learned** (a scratch drive hook: the user's save loaded, the player put in a new car that drives itself on the AI's
cruise autopilot (`STATUS_PHYSICS`), noon, sunny; each second the random cars within 120 m counted by model. x86-64
port, RX 5700 XT, Vulkan, headless; 3 minutes a run, the first 20 s left out of the run's figures.)
- **The cause.** PC's spawner isn't short of memory since #5705/#5708/#5779: it's how it chooses. A model of the
  zone's is streamed in every 350 frames (14 s), and one more every 64 frames only while fewer than 3 are loaded,
  so in the first minute in a zone only 6 to 9 of its models are loaded, and the cars around come from 4 or 5 at a
  time. `PickRandomCar` then picks by frequency alone, whatever is already on the road, up to 3 references a
  model (about 3 cars, the player's included), so a frequent model fills a third of the street. The player's own
  model isn't favoured by the code, but it stays loaded while he drives it and is one of those few models when it's
  in the zone's groups.
- **Off / on**, the whole runs (20 s to 3 min):

  | city | models seen | distinct per 100 cars in 120 m | most of one model (avg / max) | zone models loaded |
  |---|---|---|---|---|
  | LS (Commerce, Downtown) | 17 / 29 | 78 / 93 | 2.08 / 1.42, 3 / 2 | 10.3 / 16.8 |
  | SF (Downtown) | 18 / 30 | 77 / 92 | 1.97 / 1.46, 4 / 3 | 8.7 / 16.9 |
  | LV (The Strip) | 19 / 38 | 83 / 86 | 1.88 / 1.86, 3 / 3 | 12.5 / 16.7 |

- **The first minute** after arriving is where PC is worst: the most common model was 31%, 28% and 27% of the cars
  seen in LS, SF and LV; 13%, 16% and 10% with it on. Models seen in that minute: 8, 8, 11 against 20, 19, 20.
- **At Car Spawn Distance 200%** (#5828's branch merged locally, not in this PR) PC is worse: its 3-reference cap
  counts only cars with a model instance, so the far cars don't count, and up to 10 or 11 cars of one model were
  within 120 m (the most common model 28%, 35% and 38% of the first minute's cars). With it on: models seen 17 / 34,
  19 / 27, 20 / 28; the first minute's most common model 9%, 25%, 9%; at most 3 of one civilian model. SF's 25% is
  the Triads' Elegy in Chinatown, a gang car (ChooseModel's gang branch, PC's, untouched).
- **The player's model.** Driving a Yosemite (one of the Commerce zone's models) for 3 minutes, off and on, no other
  Yosemite was spawned either way, so the runs didn't show PC over-picking it; on, it counts as 4 copies anyway.
- **Evidence:** a minute of the LS drive recorded off and on (wiki `images/5807/`: the video, its frames and the two
  charts); in that minute 9 models off, 20 on.
- **Cost.** No frame over 50 ms in any run, off or on; the longest frame 29-40 ms either way (the drive's own
  streaming). Streaming memory is the world's, 100-150 MB either way: the 16 car models are about 4 MB.

- **The row**, headless in both styles at 2560x1440 (and the other four languages at 1280x720: every label fits):
  Off to On with the row's Right (PC style) or Enter (PS2 style), sa.ini's `TrafficVariety` written at once. With
  the harness's virtual pad, keys sent less than about 1.5 s apart were taken a step late, so the first tries' shots
  looked out of step with their keys; spaced out, every press toggled once.
- #5828 merged in from main; no conflicts.

**Next**
- Nothing open: the user accepted the statistics without a test of their own.
