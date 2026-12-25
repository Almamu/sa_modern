# 2026-12-25: #5891, a gang leader standing away from the ped paths goes for a wander

**Done** (pcq1): `CTaskComplexGangLeader::ControlSubTask`'s test for a standing leader with no ped path node within
2 m now passes once every 640 ms of game time (`CTimer::IsNewStep(GANG_LEADER_LOST_TEST_MS)`, 16 frames at PC's 25
fps). Such a leader then starts a `CTaskComplexWanderGang` for 20-60 s, until he stops again at a node. PC wrote
`CTimer::m_FrameCounter & 0xf == 0`, which is `m_FrameCounter & (0xf == 0)`: always false, so its exe has nothing of
the block but the task-type read.

**Checked**: x86-64 Linux port, headless, with a scratch hook (never committed): a Grove gang of four placed with
`CPedGroupPlacer::PlaceGroup` (the random allocator, as the population does) on Grove Street's open ground, with no
ped node within 2 m of the leader. Before: the leader was 0.2 m from his start after 30 s. After: he wandered off,
30.9 m after 30 s, the gang following.

**Decided**: the step is on the game clock rather than the frame counter (CONTRIBUTING's timer rule), so how soon a
lost leader sets off doesn't change with the frame rate.
