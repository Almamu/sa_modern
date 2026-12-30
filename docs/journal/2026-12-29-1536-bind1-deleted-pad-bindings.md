# 2026-12-29: bind1, deleted pad bindings came back (#6048)

**Done.** A pad control (a JOY entry) deleted in Redefine Controls now stays deleted, even when every one of them is
deleted. sa.ini's `[Controls]` has a new `PadBindingsSaved=1`, written with `[Bindings]`.

**Learned.** The port caused this, not PC:

- `LoadSavedControls` (#5954) put the PS2 pad layout back whenever sa.ini had no `Pad:` entry at all. The rule was
  for files saved before the pad defaults existed (with no pad plugged in, or imported from a `gta_sa.set`).
- So deleting them all brought them all back at the next start. The hot-plug reload (`ReloadSavedPadBindings`) did
  the same.
- Also, a deleted Center Camera pad entry came back whenever the rest matched PC's defaults: that was the migration
  for PC's untouched defaults.

**Decided.**

- A marker in sa.ini says the `Pad:` entries are the player's own. With it, neither the defaults nor the Center Camera
  migration applies.
- A sa.ini without it, from before this change, behaves as before: with no `Pad:` entry at all, the pad gets the
  defaults. Any `Pad:` entry is kept, and the next save writes the marker.
- A fresh sa.ini gets the defaults as before.
- `[Player2Bindings]` already kept an empty line as none.

**Checked.** I ran the x86-64 Linux port headless on Vulkan, with a scratch hook (not committed) that clears every
action's pad column and saves through the menu's `SaveSettings`, then restarted with the same user folder:

- Before: the next start logged "no pad controls saved: the PlayStation 2's layout", and all 30 entries were back.
- After: 0 entries.
- A copy of that sa.ini without `PadBindingsSaved` still gets the 30 defaults.
- The `user_settings` test passes.
