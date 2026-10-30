# Cache parameter sweep

Reproduce with `make && python3 benchmarks/parameter_sweep.py`; validate with `python3 tests/parameter_sweep_test.py`.

This is a one-factor-at-a-time study, not a joint optimization. Baseline: 16 KiB 4-way L1, 256 KiB 8-way L2, 64-byte lines, LRU, write-back/write-allocate. Cache capacities remain fixed when ways or line size change. Replacement and write-policy selections apply to both levels. Random replacement uses seeds 1, 2 and 3.

Three real SPEC trace prefixes use 200,000 instructions and 10,000 warmup data references. The warmup variants use 0/20,000 references; trace-length variants use prefixes of 50,000/100,000 instructions. Those variants change the measured window as well as warm state: they show sensitivity, not an isolated warmup convergence test. Source URLs and prefix hashes are in the raw results.

## Memory traffic

Each cell is **reads per 1,000 data references / bytes per data reference**, counting reads and writes in the byte metric. Lower is better within the same model.

| Variant | GCC | MCF | LBM |
| --- | ---: | ---: | ---: |
| baseline | 18.13 / 1.16 | 291.00 / 19.50 | 99.01 / 8.55 |
| l1_ways=1 | 18.13 / 1.16 | 291.05 / 19.51 | 99.01 / 8.58 |
| l1_ways=2 | 18.13 / 1.16 | 291.06 / 19.51 | 99.01 / 8.56 |
| l1_ways=8 | 18.13 / 1.16 | 291.10 / 19.51 | 99.01 / 8.55 |
| l2_ways=2 | 18.16 / 1.16 | 300.09 / 20.15 | 99.01 / 9.17 |
| l2_ways=4 | 18.13 / 1.16 | 293.72 / 19.70 | 99.01 / 8.69 |
| l2_ways=16 | 18.13 / 1.16 | 290.34 / 19.48 | 99.01 / 8.53 |
| line_bytes=32 | 26.48 / 0.85 | 387.30 / 12.75 | 158.97 / 5.81 |
| line_bytes=128 | 13.28 / 1.70 | 268.09 / 36.46 | 48.60 / 9.06 |
| replacement=fifo | 18.13 / 1.16 | 302.51 / 20.37 | 99.07 / 8.86 |
| replacement=random:seed=1 | 18.13 / 1.16 | 298.23 / 20.00 | 103.72 / 9.28 |
| replacement=random:seed=2 | 18.13 / 1.16 | 297.75 / 19.99 | 104.07 / 9.36 |
| replacement=random:seed=3 | 18.13 / 1.16 | 297.73 / 20.00 | 103.93 / 9.34 |
| write_policy=wt_wa | 18.13 / 3.93 | 291.08 / 19.22 | 99.01 / 9.09 |
| write_policy=wt_nwa | 18.12 / 3.93 | 290.62 / 19.19 | 24.15 / 4.30 |
| warmup=0 | 19.44 / 1.24 | 286.06 / 19.07 | 109.69 / 8.85 |
| warmup=20000 | 17.50 / 1.12 | 305.67 / 20.53 | 96.71 / 8.99 |
| instructions=50000 | 21.99 / 1.41 | 179.54 / 11.75 | 108.20 / 6.92 |
| instructions=100000 | 21.18 / 1.36 | 286.98 / 19.23 | 102.86 / 6.58 |

## Interpretation and limitations

- L2 16-way reduces MCF memory reads slightly versus 8-way; this study does not measure the latency/area cost of extra ways. L1 miss rates are available in the JSON; memory traffic alone is insufficient to choose L1 associativity.
- 128-byte lines reduce read requests, while 32-byte lines reduce transferred bytes in these windows. No bandwidth or miss-latency timing model is applied to these real traces, so neither is a universal performance winner.
- LRU has lower memory-read traffic than FIFO/random on MCF and LBM in these samples.
- Write-through/no-write-allocate benefits LBM traffic in this model, but the input format lacks store sizes. Partial writes are assumed to transfer 8 bytes. Traffic omits request headers, bus transaction overhead, write combining and write buffers. Results are conditional on that assumption, not evidence to change the hardware write policy.
- Operand-start addresses are preserved. Missing access sizes also prevent reconstructing accesses spanning a line. Changing line size therefore remains an approximate locality experiment.
- Final dirty flush is excluded consistently. The write-back traffic metric counts dirty evictions during the measured window, not eventual persistence of every store.
- Short prefixes are not weighted whole-program SPEC scores. MCF changes substantially with window length; do not freeze an RTL configuration from this study.

## Multicore timing study

Separate C++ model, synthetic traffic, fixed 16 KiB private caches per client and 256 KiB shared cache. Each client issues 1,000 operations, so total operations and total private capacity grow with client count. Private-hot clients read separate lines; shared-write clients write the same line. All earliest issue cycles are zero, no warmup, fixed aggregate service costs. These are scaling tests, not equal-total-capacity comparisons. They do not replay shared-memory application traces or model message-level backpressure.

| Clients | Workload | Ops/cycle | Mean accepted latency (cycles) |
| --- | --- | ---: | ---: |
| 1 | private_hot | 0.9009 | 1.110 |
| 1 | shared_writes | 0.9009 | 1.110 |
| 2 | private_hot | 1.6380 | 1.110 |
| 2 | shared_writes | 0.3274 | 3.054 |
| 4 | private_hot | 2.7720 | 1.110 |
| 4 | shared_writes | 0.3304 | 3.027 |
| 8 | private_hot | 4.2395 | 1.110 |
| 8 | shared_writes | 0.3318 | 3.014 |

Raw results: [parameter-sweep.json](../results/parameter-sweep.json). No claim of a globally optimal configuration is made.
