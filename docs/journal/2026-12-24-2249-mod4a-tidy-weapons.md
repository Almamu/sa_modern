# 2026-12-24: #5854 phase 4, clang-tidy in mod4a's area: the bugprone checks and Weapons

**Done.** clang-tidy 21.1.8 with the gate's config over mod4a's area: about 118 findings outside modernize-*. This
first pull request takes the bugprone/misc/performance ones and the analyzer's in src/Game/Weapons:

- `CAnimBlendStaticAssociation` is `final` (its arrays are indexed; nothing derives from it, the vtable is unchanged).
- The copy assignments that call `From` skip self-assignment; the two event copy constructors that start their base
  afresh, as PC's do, are marked NOLINT with that reason, as is CCutsceneObject's call of CPhysical::ProcessControl.
- Explosion's `m_cExplosionActive < 10 && == 1` is `== 1`; a CMatrix copy only read is a const reference.
- Weapons: Fire and FireInstantHit drop a `pEntity &&` test that the rest of each function contradicts (the shooter
  is never NULL); DoBulletImpact, whose shooter is a car's `pDriver` for fixed guns, tests it before each use
  instead of in some places only; the three auto-aim functions test that a target was found (`BestOne >= 0`) along
  with the distance; AddProjectile's `TimeExpires` starts at 0; a satchel charge with no owner left is skipped where
  PC dereferenced it; CShotInfo reads the scanner's closest ped in place of the array's one-past-the-end element
  (the field after it, which PC read), so the same peds are hit.

**Next.** The analyzer's findings in the rest of the area, folder by folder.
