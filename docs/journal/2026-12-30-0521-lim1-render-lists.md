# 2026-12-30: the render lists past PC's sizes (lim1, #6063 part 1)

**Done.** The first part of #6063 (lists and arrays still at PC's size): the scene's lists.
- **`CLinkList` can grow.** `Init(size, growBy)` adds another block of `growBy` links when the free links run out, where
  PC's `Insert`, `InsertSorted` and the new `InsertBefore` failed. Each block is an array of its own, so the links in use
  stay where they are, and `Shutdown` frees them all. `Init(size)` is PC's: it fails at its size, so the collision,
  animation and streaming caches (which depend on that) keep PC's behaviour. `GetNumUsed`/`GetNumFree` count all the
  blocks, so the performance overlay's alpha rows (used, size) show the size reached.
- **The alpha lists that grow**, each by its PC size: atomics 20 (a vehicle's alpha atomics, drawn at once, out of order,
  when it was full), boats 20, underwater 100, draw-last 50, and the weapon peds 100 (SilentPatch's weapon pass). The
  sorted entity list was already 8000 + 8000 + 200 (#5741), with its bisection array, and is left alone.
- **Off-screen list** (`MAX_INVISIBLE_ENTITY_PTRS`) 150 -> 1024 and **super-LOD list** 50 -> 512. Both are bounded:
  entities with pre-render effects within 30 m of the camera (200 m for a vehicle that always leaves skid marks), and a
  list PC never fills. The existing full check stays.
- **Env-map atomic data** (`NUM_ENVMAP_PIPE_ATOMIC_DATA`) 1024 -> 4096: a CPool entry for each environment-mapped vehicle
  atomic once it's drawn. Both callers already handle a full pool (no moving shine).

**Decided.** Growth only where a list is filled per frame and emptied each frame (so it can't grow without bound), and a
fixed raise where the scan bounds the count. Nothing here reaches the save.

**Checked.**
- `link_list` (new ctest): a growing list takes 500 inserts of every kind past its first 20, in order, and keeps its
  links where they were; its counts are right; Clear gives the links back for the next frame; and a list made with
  `Init(20)` fails at 20, as PC's did.
- Headless pixel compare against main (x86 port, Xvfb, llvmpipe, scene hook) on grove-noon, grove-night, car-close,
  skyline, underwater, copcar-envmap, casino-envmap and shadow-noon: within the run-to-run noise of main against itself
  (the moving water, CJ's idle and the clouds).
- Stress (scratch hook, never committed): on grove-noon, the player is put 300 times more into the draw-last and
  underwater lists each frame. Main's lists stay full at 50 and 100, and 90,000 inserts had failed by frame 200. Here
  the lists grew to 300 and 400 links, holding 300 each, and no insert failed. The frame matches main's within the
  noise (|A-B| 0.3).
