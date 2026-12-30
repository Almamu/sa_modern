# 2026-12-30: the vehicle cheats spawn again with Car Spawn Distance above 1 (#6090, cheat1)

**The report.** The user, on main at 21f32de49 plus #6083 (Linux x86-64, Vulkan): the vehicle cheats (JUMPJET's
Hydra, the Hotring Racer) said "cheat activated" and made nothing. It was thought to be one of the night's merges: the
cast cleanups (#6078, #6082, #6086) or the streaming budget (#6077).

**Not a merge.** On the x86-64 port at origin/main 56e48c5d6, with default settings, JUMPJET typed through
`CCheat::AddToCheatString` after a new game made the Hydra, and so did `CCheat::VehicleCheat(520)` called directly.
cast1's semantic diff of its three merges found only cast spellings. The user's sa.ini has `[Display]
CarSpawnDistance=3.00`, `PedSpawnDistance=3.00` and `DrawDistance=4`.

**The cause.** `VehicleCheat` keeps PC's limit: it gives up, saying nothing, when the vehicle pool holds more than
`CHEAT_MAX_VEHICLES` (50 of its 110) vehicles. PC's own traffic and parked cars stayed under it. #5824's Car Spawn
Distance spreads them over a wider ring: up to 70 random cars, and parked cars until 30 slots are left
(`CARGEN_SPAWN_MIN_FREE_SLOTS`). With the user's settings, a new game standing in Grove Street's alley had 38 to 58
vehicles in the pool, against 5 to 10 at Car Spawn Distance 1. The cheat failed each time the pool held more than 50
(53 -> 53, 51 -> 51).

**The fix** (src/Game/Control/cheat.cpp). With the setting above 1, the cheat refuses only when the pool is down to the
free slots `CCarCtrl::RemoveCarsIfThePoolGetsFull` keeps for the game (`CAR_POOL_MIN_FREE_SLOTS`, 8: at most 102 of
110 in use). At 1 the limit is PC's. The tanker cheat's trailer is a second vehicle, which those 8 slots cover.

**Other pool gates checked** for the same mistake (a fixed count that #5824's larger traffic outgrows):
- `CCarGenerator::DoInternalProcessing` (cargen.cpp: no free slot) is PC's and the pool's real end.
- `CCarGenerator::CheckIfWithinRangeOfAnyPlayers`' range past PC's (cargen.cpp) and `CCarCtrl::GenerateOneRandomCar`'s ped pool test
  (carctrl.cpp) are #5824's own, written for the larger counts.
- `RemoveCarsIfThePoolGetsFull` (8 free) and `CPopulation::RemovePedsIfThePoolGetsFull` are PC's margins, independent of the
  setting.
- The scripts' car creation has no count gate.
So the cheat's 50 was the only one.

**Checked.** Linux x86-64 port, headless (Xvfb, bwrap without input devices or /run/user, scratch HOME, XDG and
GTASA_USER_DIR, no audio), the user's three settings, a new game with the cutscenes skipped, a scratch hook (never
committed) typing the cheat through `AddToCheatString` once the pool held more than 50 vehicles. Before: JUMPJET and
NOTFORPUBLICROADS made nothing (51 -> 51). After: the Hydra and the Hotring Racer appear (51 or 52 -> one more).
