# 2026-12-24: modernize-use-nullptr/override/using in Core and Control (mod4b, #5854 phase 4)

**Done.** The same fix run as Vehicles' and Audio's (#5923) for `src/Game/Core/` and `src/Game/Control/`, with the
same clean-ups, and `Entity.h`'s `TweakFloat` put back to `const float` (modernize-use-using dropped the `const`, and
`Object.cpp`'s own `typedef const float TweakFloat` no longer matched it).
