# 2026-12-21: the Windows layer's, CPad's and the jpeg stub's placeholder names (names1, group B of #5752)

## Done

- Ported group B of gtasa-windows-matching's placeholder renames (9ac9313ea, with d4f741815's final psGlobalType names)
  by identifier: psGlobalType's `m_field0/4/14/18/1c/20/24` (hWnd, hInstance, lastRenderTime, pDirectInput,
  pMouseDevice, pJoy1Device, pJoy2Device), CGamma's four members, CPad's horn history (`field_111`, `field_116`),
  `nullsub_330`'s comments (its body was already CPad::ProcessPCSpecificStuff here), CdStreamReadInfo's `field_1c`
  (overlapped), the two unused .bss words (ControllerConfigUnusedBss, DebugUnusedBss) and the jpeg stub's pads (libjpeg
  6b's own members).
- sa_modern's own users renamed too: the Linux port's osw_linux.cpp (its CGamma and PSGLOBAL uses), PadDevices.cpp,
  cheat.cpp, Frontend.cpp's pad check, docs/linux-port.md.

## Decided

- psGlobalType's lastRenderTime takes libGTASA's type (RwUInt32) as upstream did; nothing on any platform reads it, and
  psGlobalType is never saved, so its x64 layout moving up by 4 bytes changes nothing.
- d4f741815's PedFight/PlayerPed and CUserTracksStuff parts go with groups F and D.
