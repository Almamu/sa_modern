# 2026-12-29: Direct3D 12 submits the scene before it waits for a swap chain buffer (dxfin, #6019)

**Done.** `d12::SubmitSoFar` sends what's recorded of the frame to the GPU just before the swap's wait for the
frame-latency object (#6041). The frame records on in the same allocator, and `Submit` still signals its fence at the
end. Before this, the frame's one command list was submitted only with the swap's pass, after the wait, so the GPU
started nothing of frame N until frame N-1 was on screen. The CPU and GPU took turns.

**Found** while timing Frame Pacing (#6053) on the laptop, with DXGI's frame statistics logged each frame by a
test-only build. On the HD 630 at a frame limit of 60 (120 Hz panel), Direct3D 12 gave 40.0 fps, each frame shown for
3 refreshes, where Direct3D 11 gave 47.6.

**Checked on the laptop** (grove, 1920x1080, Vertical Sync on):
- HD 630: 40.0 → 47.9 fps with Frame Pacing off, and 30 → 47.9 with it on (#6053's branch).
- GTX 1050: 60 fps, every frame shown for 2 refreshes, before and after.

**Learned.** A command list can be closed, executed and reset on the same allocator while the GPU still runs what it
recorded. Only the allocator's own reset has to wait for the frame's fence, as `BeginFrame` already does.
