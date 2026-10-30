# Real workload trace study

Run `python3 benchmarks/real_traces.py` (Python standard library only). Downloads bounded prefixes from the DPC3 SPEC CPU trace archive linked by the official ChampSim README:
https://github.com/ChampSim/ChampSim
https://dpc3.compas.cs.stonybrook.edu/champsim-traces/speccpu/

Format definition: https://github.com/ChampSim/ChampSim/blob/master/inc/trace_instruction.h

This is a separate single-client locality analyzer, not the C++ coherence/timing simulator. It preserves trace line addresses without folding or compacting addresses. Records are interpreted as the standard little-endian 64-byte ChampSim input_instr format. Memory source operands precede destination operands within each instruction. Zero fields denote unused operands. Instruction fetches, branch/register dependencies and compute intervals are omitted. Access sizes and values are unavailable; each nonzero operand touches its starting 64-byte line, so crossing accesses cannot be reconstructed. Addresses are used as recorded; no claim of physical address fidelity is made.

Each workload uses the first 200,000 instruction records of its published trace (not the start of the original program). The first 10,000 data references warm caches. These short windows are preliminary, not representative whole-program SPEC scores; no SimPoint weighting is applied. The chosen windows contain real application access patterns, not synthetic accesses.

All configurations use 16 KiB 4-way L1, 64-byte lines, exact LRU and write-back/write-allocate. Shared levels are 8-way, non-inclusive/non-exclusive, and allocated on reads/full-line writebacks. No coherence is modeled. Read and writeback counters in lower caches include incoming storage operations. Dirty evictions transfer full lines; full-line writeback misses do not fetch old data. Final flush is excluded. The comparison metric is backing-memory reads per 1,000 measured data references; it is not MPKI (instructions) or latency/throughput.

The first two configurations have equal 256 KiB total shared data capacity. The other two use smaller budgets and are not equal-capacity comparisons. Equal bytes do not imply equal area or latency. No timing advantage is inferred from additional layers.

Raw prefixes are cached under ignored `build/trace-prefixes`. Results retain source URLs, prefix SHA-256, operation counts and complete geometry. The compressed streams are intentionally stopped early; full-file XZ integrity checks are not available for these prefixes. Raw third-party traces are not redistributed in git. Consult source terms before redistributing them.

Results are in `results/real-trace-locality.json`. The preferred configuration in this study means lowest observed memory-read traffic among these four candidates for these windows, not a validated optimal hardware design. Full-length weighted samples, workload diversity, latency modeling and multicore synchronization are still needed for an RTL configuration choice.
