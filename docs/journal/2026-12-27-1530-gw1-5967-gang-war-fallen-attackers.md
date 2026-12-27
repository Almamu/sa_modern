# 2026-12-27: #5967, gang war attackers who ran off fell through the map over and over

**Done** (gw1): `CWorld::RemoveFallenPeds` removes a fallen attack-wave ped (`bPartOfAttackWave`, not in a vehicle)
when the map's collision isn't loaded where it is (`CColStore::HasCollisionLoaded`), as it removes a random ped. The
ped's blip goes with it (`CPed`'s destructor). A wave ped that falls where there is collision is still put back on the
nearest path node, as PC does.

**Cause**, PC's own: `CGangWars::CreateAttackWave` makes its peds `MISSION_CHAR`, so the population never removes them,
but they aren't in the mission's cleanup list, the entities `CColStore::LoadCollision` loads collision for. The
collision is loaded only around the player (each collision file's box grown by 120 m). An attacker who runs off past
that has no ground: it falls below z -100, and `RemoveFallenPeds` teleports every non-random ped to the nearest path
node, 2 m up, where there's still no collision. So it falls again, every 20 s or so, never damaged (it's mostly under the
map) and never killed. Two or more of these keep `AttackWaveOvercome` false, so the war stalls. The PS2 and Android code
are the same.

**Not ours**: the user suspected #5940 (#5891, gang leaders wandering). That task (`CTaskComplexGangLeader`) isn't
used by attack waves, whose peds get `CTaskComplexKillPedOnFoot` directly. #5938, #5936, #5937, #5843 and #5850 don't
touch these paths either, and the recent changes to `gangwars.cpp` and `RemoveFallenPeds` were formatting only.

**Checked**: x86-64 Linux port, headless, with a scratch hook (never committed) and a read-only copy of the user's Los
Sepulcros save. CJ was put in Willowfield, an offensive war against the Ballas started, and three peds of wave 1 were
told to flee. Before: one ran about 300 m off. With no collision loaded where it stood, it fell and was put back on a node
again and again (a fall takes about 20 s, then it reappears on the node), health 120 throughout, and the wave never ended. After: the same ped was removed the first time
it fell, its blip with it.
