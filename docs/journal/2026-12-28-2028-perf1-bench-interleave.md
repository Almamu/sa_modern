# 2026-12-28: perf1, bench.py measures two builds in turn

**Done**: `bench.py run --first-run N` numbers its runs from N. A change and main can then be measured in turn, one run
per scene each, round after round, into their own folders. The runs add up in each folder's results.json.

**Learned**: the machine's frame times drift by a few percent over hours, from its load and its temperature. 2c (the
stencil shadow volume cache), measured three hours after main, looked 3-6% slower on Vulkan, including fly-ls with
almost no cars. Measured A-B-A-B (three rounds of 7 scenes on both renderers), it was within the noise either way,
and was dropped.
