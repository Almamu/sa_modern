# 2026-12-24: #5854 phase 3, FAKEMATCH forms in Buildings, Clothes, Effects, EventHandler, Objects, Ragdoll and win (clnC)

**Done.** 16 of the 17 FAKEMATCH notes in these folders are gone: the event handler's dead block under the
always-NULL pPersonalityResponse (#1233), CheckCodeSum's unused locals, diPadInit's while loop (a for loop again),
IsExtendedKey's `?:`, the includes IplStore.cpp and ClothesBuilder.cpp read only for their IL (#4829, #4331), the
matching log ahead of MainWndProc and the notes on the accepted forms.

**Left.** `messages.h`'s `AddMessage(GxtChar *)` declaration (#4831): it has no caller, but the Linux port's
`port/linux/platform/aliases.cpp` defines it, so removing it is a port change (clnB's area). ClothesBuilder's CLAMP8
macro stays as it is (its mixed int/uint8 arms decide the result's type).
