# 2026-12-30: Display > View Distance's Streaming Memory row (#6066, stream1)

**The request.** The user (2026-12-29): "these new settings must be exposed in the game's settings, under the new
menu structure" (#6026's pages, #6071). #6061 had asked for 512 MB / 1 GB / 2 GB / 4 GB / Auto. The engine part is
#6077.

**Done**
- **Where:** a **Streaming Memory** row on Display > View Distance, after Pedestrian Spawn Distance. That page is about
  how much of the world is there around the player, which is what the budget decides.
- **Values:** Auto (the default), 512 MB, 1 GB, 2 GB, 4 GB, round with the arrows.
  - The 32-bit builds (the x86 Windows exe, the i386 port) have Auto and 512 MB only. Their fixed choices stop at
    512 MB, since the address space is the limit. Hidden rather than greyed: a greyed value would still have to be
    stepped over.
  - A value sa.ini has that isn't one of these (`StreamingMemory=300`, the hidden override) is shown as it is
    ("300 MB"), and the arrows step to the next value of the row.
- **Used at once, no restart** (`CStreaming::SetMemoryChoice`): a bigger budget applies at once, and a smaller one is
  stepped down to, 16 MB a frame, the least used models first. Auto starts again from where it would start, never
  under what's loaded. So it isn't on #6071's restart notice list.
- **Presets don't set it** (#6072's Graphics Preset): the budget is about the machine, not the look, and Auto suits
  every preset.
- **Texts:** sa_data_files#37 adds `FED_SMM` (Streaming Memory), `FED_SMA` (Auto), `FED_SMB` and `FED_SMN` (MB and GB:
  French has MO and GO) in the five languages. `datafiles/sources` points at its commit until it merges.
- docs/settings.md: the View Distance page's rows and `StreamingMemory`'s row.

**Checked**
- Linux x86-64 port, Vulkan, 1920x1080, headless (sway, bwrap without input devices, scratch HOME/XDG/GTASA_USER_DIR).
  A scratch hook (never committed) opened View Distance from the main menu and from the pause menu, and the test pad
  pressed the keys.
- **Main menu:** Right went Auto → 512 MB → 1 GB → 2 GB → 4 GB → Auto. sa.ini kept each one, and the row showed
  sa.ini's 2048 as 2 GB before the first load.
  - Before #6077's Init2 (the main menu comes before the first load) the row reads sa.ini itself and changes only it,
    and Init2 sizes the budget from it. Without that it showed Auto whatever sa.ini said.
- **In play (pause menu):** from sa.ini's 4096 MB with 211 MB loaded, Right gave Auto (512 MB, stepped down at once),
  512 MB, then 1 GB, each in the log at once.
- **Pages:** both menu styles, the five languages (French's 1 GO), and main's page for BEFORE.
