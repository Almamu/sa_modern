# Release notes: script and data fixes since the previous release

**What:** `tools/release-notes.py` listed every script fix (sa_scm_sources) and every data fix (sa_data_files) in each
release's notes, from PC 1.0's base on, because every release ships all of them. The user asked for the changes since
the last version instead. Now each section lists only the fixes after the commit the previous release's tag pinned the
submodule at (`git rev-parse <tag>:scm/sources`, `<tag>:datafiles/sources`). Its heading gives the count of new and of
all fixes, and it links the full list (the submodule's commits on GitHub). A release with none new says so in one line.
The first release, or a range given with `--since`, still lists every fix, as there is no previous pin to start from.

**Checked:** v0.3.0 → main lists the two data fixes pinned since v0.3.0 (FEM_SLN/FEM_SLE and FED_DTF) of 17, and no new
script fixes. The pin moved only in #5787 between the two, which matches.

**Next:** v0.3.1's notes, published with the old lists, are regenerated with this version and the release edited.
