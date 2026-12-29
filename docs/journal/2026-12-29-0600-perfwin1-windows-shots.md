# 2026-12-29: perfwin1, bench.py's shots on Windows (#6005)

**Done**: `tools/bench.py shots --ssh` takes each scene's shot on the Windows PC with the scene hook's switches:
the clock stepped 20 ms a frame, the repeatable switch, no traffic and the shot 60 frames after ready. They come back
for `compare`. `bench-run.ps1 -done` names the marker a run waits for: "shot done" here, "bench done" for `run`.

**Learned**:
- **What still varies:** Windows keeps address randomisation, and the hook's repeatable CD reads are the Linux port's.
  A change's shots are compared with two runs of main's, to see how much two runs of the same build differ.
