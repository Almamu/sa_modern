# 2026-12-24: Keep Traffic When Turning, the street behind the camera kept (#5851)

**Done**
- sa.ini `[Game] KeepTrafficWhenTurning` (docs/settings.md), `0` (PC's, the default) or `1`.
- A Display > Other row, Keep Traffic When Turning, right after Traffic Variety:
  - Display > Other rather than Draw Distance, because it changes how the traffic behaves, as Traffic Variety does (the user picked that page for it). Draw Distance's rows are distances.
  - It appears in both menu styles; the PS2 style's page is built from PC's.
  - It applies from the next frame (`CCarCtrl::SetKeepTrafficSetting`), and Other's Restore Defaults sets it Off.
  - Its label, FED_KTR, is sa_data_files#25, pinned here.
- `CCarCtrl::KeepSeenEntity` replaces the keep time each vehicle's `Render` sets: `now + 3000` in `CAutomobile`, `CBike`, `CBoat`, `CHeli` and `CPlane`. It also replaces the two in `CPopulation::ManagePed`: `now + 4000`, or 10000 for a cop, while a ped past 25 m is on screen and while one is within 25 m. When the setting is off it does exactly what PC did. With it on:
  - anything seen on screen gets `KEEP_TRAFFIC_SEEN_TIME`, 20 s;
  - a ped within 25 m that isn't on screen gets PC's time, without the long keep;
  - a keep time already further ahead (a set piece's, a roadblock's, a criminal's) is never shortened.
- `CCarCtrl::IsKeepLeftBehind` drops the long keep of an entity the player has left behind. That means he's moving faster than `CAR_GEN_PLAYER_MOVING_SPEED` (5 m/s), the entity is behind his direction of travel, and it was last seen more than PC's time ago.
  - `PossiblyRemoveVehicle` uses it in the full-range test, and `ManagePed` in the off-screen removal test.
  - A keep further ahead than 20 s isn't the setting's, so it still counts.

**Learned** (scratch hooks, never committed: the user's save loaded, x86-64 port, RX 5700 XT, Vulkan, headless.)
- **The mechanism.** A random car keeps the full removal range, 170 m, only while it's on screen or was drawn in the last 3 s (`PossiblyRemoveVehicle`). Past that it goes at 45 m.
  - A random ped past 25 m goes once it's off screen and hasn't been on screen for 4 s (`ManagePed`).
  - New ones fill the count back up out of view: cars at 38 m (`GenerateCarCreationCoors2`), peds at 15-25 m.
  - The look-behind button already keeps everything (the `Looking*` tests); the orbit camera doesn't.
  - Parked cars, police, ambulances, fire trucks and car-park cars always have the full range.
  - Car generators make parked cars at their 160 m ring with no visibility test.
- **The flick test.** The player stands on foot with a fixed camera at head height. Each trial:
  1. List the cars seen on screen past 45 m (drawn in the last 0.5 s) and the on-screen peds 25-60 m away.
  2. Turn the camera 180° for the hold time, then turn it back.
  3. Count the survivors 1.5 s later.
  - The spots are SF Downtown and LV's Strip, 3 runs each, 2 trials per hold per run.
  - Cars in the 150-170 m creation ring that were never drawn don't count: they're alpha 0, and the player never saw them.

  | spawn distance | | 3 s | 6 s | 12 s |
  |---|---|---|---|---|
  | 1x | PC cars / peds | 31% / 89% | 15% / 12% | 3% / 4% |
  | 1x | on cars / peds | 99% / 89% | 93% / 80% | 87% / 81% |
  | 3x | PC cars / peds | 89% / 100% | 85% / 100% | 61% / 94% |
  | 3x | on cars / peds | 100% / 100% | 100% / 100% | 100% / 94% |

  At the user's 3x Car/Ped Spawn Distance (#5828), PC already keeps most: the off-screen rings grow to 135 m and 75 m. Even with the setting on, some cars and peds go: they drive past 170 m or walk past 54.5 m during the hold.
- **The drive test.** The player's car drives on the AI's cruise autopilot (about 16 m/s), in LS and SF, 3 runs each, 3 minutes, without the first 20 s. Each second counts the random cars within 120 m (all, on screen), the walking peds within 60 m (all, on screen), the new cars and peds, and the pools' peaks:

  | | cars | on screen | peds | on screen | new cars/s | new peds/s | vehicle / ped pool peak |
  |---|---|---|---|---|---|---|---|
  | LS 1x PC / on | 6.0 / 6.6 | 3.35 / 3.40 | 16.0 / 17.1 | 5.3 / 7.0 | 0.76 / 0.76 | 3.2 / 3.4 | 17 / 16, 35 / 36 |
  | SF 1x PC / on | 6.3 / 6.3 | 2.96 / 2.71 | 16.9 / 17.2 | 5.6 / 7.0 | 0.87 / 0.68 | 3.5 / 3.4 | 17 / 19, 34 / 35 |
  | LS 3x PC / on | 22.7 / 19.1 | 5.4 / 4.3 | 3.9 / 4.9 | 1.3 / 2.1 | 1.22 / 1.22 | 3.3 / 4.1 | 48 / 43, 80 / 90 |
  | SF 3x PC / on | 25.2 / 28.8 | 4.7 / 5.7 | 4.1 / 4.6 | 1.7 / 1.7 | 1.70 / 1.65 | 3.6 / 3.3 | 55 / 57, 91 / 94 |

  The run-to-run spread is wide: on-screen cars ±0.4-0.7 at 1x and ±0.8-1.8 at 3x, so the on-screen differences are within the noise. The peds' pool peak is about 10 higher at 3x, still well under 140.
- **Ruled out, measured with the same harness:**
  - The long keep unconditionally, the prototype: while driving, on-screen cars fell from 2.96 to 1.7-1.95 in SF. The traffic count was spent on cars behind the player, and fewer were made ahead.
  - No long keep while the player is above `CAR_GEN_PLAYER_FAST_SPEED` (20 m/s): never triggered at the autopilot's speed, so the same loss.
  - Only within 100 m: a standing player lost the cars he'd seen 100-170 m away. The flick's car survival at 1x was 65% / 50% / 17%.
- **Cost:** the change is a few comparisons per entity when it's drawn and when it's managed; nothing new runs every frame. Frame times: see below.
- **The row**, headless:
  - checked in both styles at 2560x1440, and in all five languages at 1280x720 in both styles;
  - the first French, German and Italian labels ran into the value at 1280x720, so they're shorter now (GARDER LE TRAFIC, VERKEHR BEHALTEN, MANTIENI IL TRAFFICO).
- **Evidence:** in wiki `images/5851/`:
  - an LV look-away, PC and on side by side, 6 s at 1x: 1 of 9 seen cars left on PC, 8 of 8 with it on;
  - its frames;
  - the menu rows.

**Next**
- The user's test of the draft.
