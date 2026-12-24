# 2026-12-24: #5854 phase 4, mod4a's area: uninitialised reads, out-of-range compares, unused fields

**Done.** The last compiler-warning kinds of the gate's set in mod4a's area (src/Game/{Task,Event,EventHandler,Peds,
Animation,Weapons,Interiors,Objects,Effects,ModelInfo,Ragdoll,Buildings}; with #5888 and #5893 the area is clean):

- `-Wsometimes-uninitialized` (14): where the chain's last test can't fail for the values that reach it (walls 0-3,
  the rest axes, the two idling sunbathers, an interior group type 0-2, a status that isn't >= 50), it is a plain
  `else`. Where PC really read an unset value, that path now has a defined result: `CWeapon::Fire` (a weapon its
  switch doesn't handle fires nothing), `CPedGroupPlacer::PlaceGroup` (false for an unknown allocator type),
  `CCarEnterExit::GetPositionToOpenCarDoor` (the front door's offset for an unknown door),
  `InteriorGroup_c::ReferenceAnims` / `DereferenceAnims` (a group of none of the three types, `m_groupType` -1,
  references no animation block; PC indexed the blocks with an unset index) and `Interior_c::Shop_PlaceFixedUnits`
  (a shop with no room for a counter adds no counter or shopkeeper info; PC added both at an unset x).
- `-Wtautological-constant-out-of-range-compare` (17): the `AnimationId` compares with -1 cast to `int32` (clang's
  codegen keeps them; only the warning reasons from the enum's range). Two are PC quirks, kept and written out as
  always-false flags: #5894 (CMentalState's car health in a byte, never 600 or 300) and #5895 (FurnitureSubGroup_c's
  `uint8` rating compared with -1).
- `-Wunused-private-field` (15): `[[maybe_unused]]`, as removing a field changes its class's layout.

**Next.** clang-tidy's findings in the area.
