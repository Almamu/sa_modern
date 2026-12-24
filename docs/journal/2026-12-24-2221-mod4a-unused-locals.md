# 2026-12-24: #5854 phase 4, unused locals in Task, Peds, Animation and the rest of mod4a's area

**Done.** The gate's `-Wunused-variable` and `-Wunused-but-set-variable` (clang 21.1.8, x86-64) are gone from
src/Game/{Task,Event,EventHandler,Peds,Animation,Weapons,Interiors,Objects,Effects,ModelInfo,Ragdoll,Buildings}:
about 270 sites. Locals, function-local statics and file statics that nothing reads are deleted, with the comments that
only documented them (DWARF line numbers, "no location", cl's handling of unread statics, the matching notes on
ProcessAnimGroups). Where the initialiser or the assignment had an effect, the call stays and only the variable goes:
the random numbers PC draws and drops (each now says so), `RwStreamRead` in LoadAnimFile (its `size +=` /
`animSize +=` totals went), `AddEvent`, `AddPassenger`, `BlendAnimation`, `GetWaterLevel`, `NormaliseAndMag` and
`GetPositionToOpenCarDoor`. Pure getters went with their variables. AnimManagerData's 31 arrays that no definition
uses are deleted. `CMemoryHeap::IntegrityCheck` walked the heap and totalled it into locals nothing read; it is
now empty, with a comment saying what PC's did.

**Decided.** Behaviour-neutral only: no condition or call order changed. Unused private fields
(`-Wunused-private-field`) are left for their own pull request, since removing a field changes a class's layout.

**Next.** The rest of the area's warnings (reorder-ctor, sign-compare, tautological compares, sometimes-uninitialized
and the small kinds), then clang-tidy.
