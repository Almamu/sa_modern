# 2026-12-24: clang-analyzer's findings in Audio and Control (mod4b, #5854 phase 4)

**Done.** The gate's clang-analyzer checks (core, cplusplus, unix, security.ArrayBound) are clean in
`src/Game/Audio/` and `src/Game/Control/` (but `script.cpp`'s START_NEW_SCRIPT index and `shopping.cpp`'s paint-job
key, which #5904 fixes). Each finding was read on its path:

- **Crash and memory guards** (PC crashed, or read or wrote out of bounds, on inputs the stock game doesn't give):
  `CAECollisionAudioEntity::ReportCollision` returns without both entities; `CAEMP3BankLoader::GetSoundBuffer`
  rejects a sound ID past a slot's table, and `LoadBankSlotFile` a file with no slots; the scripts' plane/heli
  follow-entity commands register the target only when one is given (both -1 registered through NULL), the trailer
  tests and `DETACH_TRAILER`-style commands need one of the two vehicles, `STORE_CAR_CHAR_IS_IN` skips a char on foot,
  the attractor-script command sends its event only to a ped; `CReplay::DealWithNewPedPacket` restores the player's
  clothes only from a packet that has them; `CPathFind::SwitchOffNodeAndNeighbours` writes its second node only when
  asked for one; `CShopping::AddPriceModifier` stops at its 20 slots (PC wrote past them), `GetPrice`/`Buy` skip a
  key the shop doesn't have; `CPhoneInfo::GrabPhone` and `CTagManager::GetNearestTag` (nothing calls either) return
  when there's nothing near.
- **Garbage reads fixed**: `CGarage::Update`'s `bChangedColour` (read for the respray message with no car); the radio's
  DJ banter duplicate flag (the result was -1 either way).
- **Impossible paths made explicit**: the gang war's ferocity switch has Android's default (case 0), the checkpoint
  colour switch a default (the tube's), the path graph switches `default:` for the peds' graph, the replay's vehicle
  packet a default (a car), `GetIndexOfGlobalVariable` returns 0 for an argument the compiler never writes,
  `CCarCtrl::GenerateOneRandomCar`'s link pick is a do/while (the while always ran once), `GotoEntryExitVC` checks the
  slot, `FindNextNodeWandering`'s pCurrentNode (never NULL: its one caller) is no longer tested, the vehicle audio's
  transmission is always the handling's (every vehicle has one), `PrepareStream`'s stream is never NULL past its
  first test, the ped speech's phrase list starts zeroed.
- NOLINT with a reason: the collision table's surface index (every surface is below the table's size), the road
  block's gang index (pedType is GANG1 there), the price modifier loop, the new script's locals (an idle script
  exists: AllScriptsRunning is tested first).

**Next.** Core and Vehicles.
