# 2026-12-26: the script compiler takes a subscript's missions (tp2p1, #5954)

**Why.** #5954 brings back the PS2's two-player games, which are 16 missions and the pickups' loop that launches them.
The loop has to be at the very end of the main section so that no saved script's offset moves. The main section's end
is the last `LAUNCH_MISSION` file's code (mobile.sc), not main.sc's: code appended to main.sc moved 84 KB of the
subscripts' code. sc.exe takes mission files from main.sc only, so a subscript can't launch a mission main.sc doesn't
name.

**Done.** `scm/compiler` is moved to Almamu/sa_script_compiler#2 (`a09f78d`). On the Linux command line, a
subscript's `LOAD_AND_LAUNCH_MISSION` registers its mission, numbered after main.sc's. It's under `#ifndef _WIN32`, so
sc.exe's matching build is unchanged. The compiler's new test is `tools/test-subscript-missions.sh`.

**Checked.**
- `python3 tools/build-scm.py --check` matches both 1.0 files with this compiler: no 1.0 subscript launches a mission,
  so the base compiles as before.
- The release's fixed scripts (sa_scm_sources' master) compile the same.
- The test passes with the change and fails without it ("THIS LABEL DOESN'T EXIST").
