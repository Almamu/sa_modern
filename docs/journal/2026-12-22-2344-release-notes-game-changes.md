# Release notes: a Game changes section

**What:** `tools/release-notes.py` sorted every change to `src/` that wasn't a fix of PC's own bug into the
**Decompilation** count, a leftover from before the repository split, when src/ changes were the decompilation itself.
Since the split (2026-12-07) the decompilation comes in through the upstream merges, and src/ changes here are this
repository's own: features, settings and fixes of its own regressions. So v0.3.1's notes didn't list the fog fade-in
(#5784) or the Draw Into Fog row (#5787), and v0.3.2's didn't list its only game change (#5795, the traffic lights).
Now they go in a new **Game changes** section after **Fixes**. The upstream merges and titles that name the
decompilation (FAKEMATCH, .pch, count windows...) still count as decompilation. A title that went on from its issue
number in lower case ("#5794 (fog2): traffic lights ...") now starts with a capital.

**Checked:** v0.3.0 (19 game changes), v0.3.1 (#5784, #5787) and v0.3.2 (#5795) now list them. The three releases' notes
were regenerated with this version and the releases edited, keeping v0.3.1's known-issue note.
