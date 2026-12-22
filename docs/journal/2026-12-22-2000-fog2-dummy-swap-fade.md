# 2026-12-22: traffic lights and street lamps no longer vanish and fade back in when driving up to them (#5794)

**Done**
- The user's report, after #5784 (#5782's `FogFadeInMs`): "when driving a car i see things like the semaphores on
  the road briefly disappear to then fade in".
- **Cause.** `CPopulation::ConvertToRealObject` swaps a map dummy (traffic light, street lamp, bin, bench) for an
  object made from it as the player comes within reach, and `ConvertToDummyObject` swaps it back.
  - #5784 faded every new entity in a pool slot in from nothing, except just after a cut, so the new object started
    at alpha 0 while the dummy drawn in its place went away.
  - Dummies had no fade-in state.
  - #5782's pop probe had counted those swaps as lamp posts "popping in at 100 m". That was wrong: the probe follows
    each entity, and a swap looks like an appearance to it.
- **Fix.**
  - The dummy pool gets fade-in state, as the building and object pools have.
  - `CRenderer::TakeEntityFadeIn(from, to)`, called from both swaps, gives the entity taking the other's place its
    state. If the old one was just drawn, the new one goes on as it was: whole, or the rest of its fade. If it wasn't
    drawn, the new one gets its last out-of-range sightings, so it still fades in if it came into range.
  - Genuinely new entities (an IPL loading late, what a script makes) still fade in.

**Learned**
LEARNED
