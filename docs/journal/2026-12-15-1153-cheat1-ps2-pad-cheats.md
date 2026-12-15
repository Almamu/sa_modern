# 2026-12-15: the PlayStation 2's button-sequence cheats on the pads (cheat1, #5701)

The user: "can we add support for ps2 cheats too so the pad can do them too?"

**Done.** `CCheat::DoPadCheats` and `AddToPadCheatString` (cheat.cpp), from the user's gtasa-ps2-matching: its
`DoCheats` (0x59D080) adds a code for each button pad 0 just pressed (Triangle, Circle, Cross, Square, Up, Down, Left,
Right, L1, L2, R1, R2, in that order) and its `AddToCheatString` (0x59D3E0) is PC's with a 12-press window, hashed
against its own `m_aCheatHashKeys` (0x64A750). Here:
- every SDL game controller's own buttons are read through `pads.h` (PC's PlayStation 2 adapter layout), not the bound
  actions, so the keyboard never adds to a pad sequence. PC's own DirectInput pads (the Windows exes without SDL2.dll)
  aren't read, their numbers being the driver's;
- the pad's presses have a string of their own: typed text and pad presses never make a cheat between them;
- `DoCheats` runs only while the timer isn't paused (not in the menus), and a cutscene takes no press, as on the
  PlayStation 2. A press is down on a frame after up on the frame before, so a button held through the menu isn't one;
  the Windows exes take none while the game's window isn't the foreground one (their SDL has no window);
- each sequence runs PC's cheat (`ActivateCheat`), with PC's message, sound, stat and cheated flag.

**Learned.** The PS2's hash table has 90 sequences; 79 were recovered by hashing known PS2 sequences (`CKeyGen::GetKey`
of the codes newest first) against it, and every one landed on the slot its effect has, so the slots are PC's. 11
(slots 40, 42, 44, 46, 48, 52, 54, 57, 59, 69, 77) are kept by their hash alone. The PS2's function table (0x64A5E0)
differs from PC's in four slots: 65 and 75 have no function (they toggle the flag; here PC's whole cheat runs), 77 runs
`CountrysideInvasionCheat`, and 81, named StaminaCheat there, is `ActivateCheat(91)`: its sequence is the taxis' nitro.
So 77's sequence runs the countryside cheat and 81's the taxi nitro here too. Four sequences run cheats PC has the code
but no typed text for: the Rancher (`STOCKCAR2`), cars on water (`BACKTOTHEFUTURE`, read by PC's cars), the Predator
and the taxis' nitro. PC's recruit-with-AK-47s and max stamina have no PS2 sequence and stay keyboard-only.

**Checked** on the x86-64 Linux port (GL ES on llvmpipe, Xvfb, bwrap without input devices, scratch HOME, XDG and user
folders, `GTASA_PORT_SELECT=skip`), a new game with the cutscenes skipped (the scene hook's `GTASA_SKIP_CUTSCENES`,
not committed) and the test pad's virtual game controller, with a trace (not committed): health/armour/$250,000,
weapon set 1, wanted up then down, foggy weather, pink traffic on then off ("Cheat deactivated"), cars on water and
taxi nitro all fired with PC's message and the cheated stat counted; a wrong sequence and a sequence pressed in the
pause menu fired nothing; typed PLEASANTLYWARM and TURNUPTHEHEAT still worked, and typing the codes of a pad sequence
(`turd21s`) fired nothing. main's build fired nothing for the same presses.
