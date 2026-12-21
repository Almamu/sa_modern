# 2026-12-21: the replay's placeholder names (names1, group C of #5752)

## Done

- Ported group C of gtasa-windows-matching's placeholder renames (82e5622e9) by identifier: CAddressInReplayBuffer's,
  CPacketVehicleUpdate's, CPacketNewPed's and CPacketPlayerClothes' `field_N` members, the replay's unused globals
  (`aUnusedA4308C` ... `nUnusedInit1-5`) and the two PC-only flags `CPedFlags::bUnknown117` and
  `CVehicleFlags::bUnknown59` (both bCreatedForReplay).
- sa_modern's own forms kept: StoreCar's ClFtol conversions (the ports' wrap, #4427), the packets' static_asserts and
  CMatrixSerialize (#4421): only the member names changed in them.

## Decided

- Nothing skipped. The packets' bytes and sizes are unchanged (the static_asserts hold), so replays are unaffected.
