# 2026-12-29: bind1, the mouse wheel on the weapons and the zoom (#6047)

**Done.** Binding the sniper's zoom no longer clears the third-person actions bound to the same control. Before this,
the result of Redefine Controls depended on the order. With the mouse wheel put on Next / Previous Weapon and then on
Zoom In / Out, the weapons lost the wheel. Done the other way round, both kept it.

**Learned.** The bug is PC 1.0's own, and Android's ControllerConfig.cpp has the same rules:

- `DeleteMatchingActionInitiators` clears the new control from every action in the groups of the action's type
  (`GetActionType`).
- The zoom is `FIRST_THIRD_PERSON`, which clears the third-person group (the weapon cycling, jump, sprint, center
  camera...) and enter/exit too.
- The weapon cycling is `THIRD_PERSON`, which never clears the first-person group (the zoom).
- PC means them to share a control. Its defaults put the wheel on both (`InitDefaultControlConfigMouse`), and its pad
  defaults put the zoom on the jump and sprint buttons. The zoom is read only in the first-person aim
  (`AffectControllerStateOn_ButtonDown_FirstPersonOnly`), and the weapon cycling only out of it
  (`..._ThirdPersonOnly`, and `ProcessWeaponSwitch` skips the first-person modes).

**Decided.** The zoom now clears only the actions whose own binding clears the zoom: Left and Right (GO_LEFT,
GO_RIGHT), as well as the common, first-person and first/third-person groups it cleared already. Every other pair of
groups already worked the same both ways, so nothing else changes.

**Checked.** I drove the menu's own `CheckCodesForControls(MOUSE)` from a scratch hook (not committed) in the x86-64
Linux port, run headless on Vulkan. Weapons then zoom: before, the weapons had no wheel; after, both have it. Zoom then
weapons: both have it, before and after.
