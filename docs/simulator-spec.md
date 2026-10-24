# Cache Lab — Simulator Specification

Status: proposed baseline, version 0.1  
Scope: simulator software, configuration, execution semantics, workloads, measurement and validation. No simulator is implemented yet.

Parent: [Project requirements](project-requirements.md). The modeled hardware behavior is defined by the [architectural specification](architecture.md). This document owns software execution and measurement rules; it must not introduce a different coherence protocol.

## Purpose and outputs

The simulator must first establish correctness, then compare candidate cache configurations with repeatable workloads. It is a memory-subsystem simulator, not an instruction-set simulator. Results characterize the selected traffic and timing model; they do not establish a universal optimal cache.

Inputs are a validated topology/configuration, workload description or trace, and explicit seed. Outputs are expanded configuration, machine-readable metrics, correctness status and a replayable failure log. Functional mode must never emit cycle-performance results.

## 1. Configuration format

The proposed input is YAML, validated into immutable typed configuration before simulation. This example describes a two-client, two-level system; other values use the defaults above.

```yaml
schema_version: 1
seed: 1
address_bits: 32
cpu_data_bits: 64
line_bytes: 64
defaults:
  cache:
    replacement: lru
    request_queue_depth: 2
    response_queue_depth: 2
    probe_queue_depth: 2
    writeback_depth: 1
  link:
    latency_cycles: 1
    bytes_per_cycle: 16
nodes:
  - {id: cpu0, kind: traffic_source, downstream: p0, outstanding: 1}
  - {id: cpu1, kind: traffic_source, downstream: p1, outstanding: 1}
  - {id: p0, kind: private_msi, capacity_bytes: 16384, ways: 4, lookup_cycles: 1, downstream: coh}
  - {id: p1, kind: private_msi, capacity_bytes: 16384, ways: 4, lookup_cycles: 1, downstream: coh}
  - {id: coh, kind: snoop_fabric, protocol: msi, active_transactions: 1, downstream: shared0}
  - {id: shared0, kind: shared_cache, capacity_bytes: 262144, ways: 8, lookup_cycles: 8, downstream: mem}
  - {id: mem, kind: memory, service_cycles: 100, concurrency: 1, request_queue_depth: 2}
coherence_domains:
  - {id: domain0, fabric: coh, agents: [p0, p1]}
run:
  warmup_ops_per_cpu: 1000
  measured_ops_per_cpu: 10000
  max_cycles: 10000000
  no_progress_cycles: 10000
```

For a third level, change shared0.downstream to shared1 and append:

```yaml
- {id: shared1, kind: shared_cache, capacity_bytes: 1048576, ways: 16, lookup_cycles: 20, downstream: mem}
```

Each downstream edge creates bidirectional request/response links. Domain membership creates probe/acknowledgment connectivity. Connection overrides may later specify bandwidth and latency per edge; defaults must be expanded into the saved run configuration.

Unknown keys, unsupported kinds, duplicate IDs, invalid geometry, missing destinations, mismatched capabilities, cycles, disconnected nodes and invalid domain membership are fatal configuration errors. The baseline requires each private cache to belong to exactly one domain and connect directly to its fabric. Shared caches may not bypass that fabric to service CPU traffic.


## 2. Simulator architecture and timing

Proposed package boundaries:

| Module | Contents |
| --- | --- |
| config | Parsing, defaults, topology validation, capability checks |
| core | Messages, ports, scheduler, component registry |
| cache | Arrays, replacement policies, private MSI and shared controllers |
| coherence | Fabric, arbitration, transaction context, future agent adapters |
| memory | Sparse bytes and fixed-latency service |
| workloads | Synthetic generators, trace replay and synchronization |
| verification | Reference memory, invariants, failure traces |
| metrics | Counters, latency distributions, result serialization |
| cli | Run, configuration validation and parameter sweeps |

These are planned modules, not existing paths.

Functional mode executes logically serialized transactions and checks data/protocol behavior. It does not report cycle performance. Timing mode uses bounded resources and a cycle-stepped scheduler. Both use the same configuration semantics and workloads; independent reference checking must not reuse cache lookup or coherence transition code.

Every timing cycle uses snapshot/evaluate/commit phases:

1. Deliver transfers scheduled for this cycle and expose current queue heads.
2. Resolve probe service and round-robin arbitration using current state.
3. Evaluate controller transitions and ready/valid transfers against that snapshot.
4. Commit accepted transfers, data updates and architectural observations simultaneously.
5. Record counters and advance the clock.

No zero-time recursive call may traverse multiple cache levels. A transfer accepted at t becomes visible after its configured propagation and serialization delay. A payload of P bytes uses max(1, ceil(P/link_width)) serialization cycles; control messages occupy one serialization cycle. Link next-free time and propagation are distinct. Lookup latency is charged once per lookup, service latency once per memory operation, and contention delay is additional.

Baseline shared caches serialize their line operations, including victim writebacks. Memory accepts into its bounded FIFO and services one operation at a time. Later pipelining must be an explicit configuration capability.

Round-robin pointers advance on actual acceptance, not merely on presentation. Requests waiting for resources remain pending; retries are not counted as new demand operations. Identical expanded configuration, workload, seeds and code revision must produce identical results.


## 3. Workloads and benchmark plan

Start with controlled synthetic workloads so expected behavior can be derived before importing application traces.

| Workload | Purpose | Primary observation |
| --- | --- | --- |
| Repeated read of one line | Cold miss then hits | Hit latency; one initial fill |
| Sequential stream | Spatial locality and bandwidth | Miss rate, bytes/cycle |
| Stride sweep | Set conflicts and line use | Conflict sensitivity |
| Capacity sweep | Working-set transitions | Miss rate versus capacity |
| Dependent pointer chase | Serialized miss cost | Latency per load |
| Independent private regions | Client scaling without sharing | Throughput, fairness |
| Shared read-only region | Read sharing | Fills, S copies |
| Alternating same-word writers | True sharing | Ownership-transfer latency |
| Different words in one line | False sharing | Invalidations and transfers |
| Producer/consumer with barriers | Data visibility | Correct values and transfer cost |
| Dirty conflict thrashing | Eviction correctness | Writebacks and stalls |
| Mixed hot/cold random traffic | Reproducible stress | Tail latency and correctness |

Sharing workloads include explicit phase dependencies or barriers. A static trace cannot adapt to changed load results; dependent pointer chasing therefore uses a response-driven generator.

Trace schema: client_id, sequence, operation, address, size_bytes, store_data, earliest_issue_cycle, and optional barrier identifier. Trace version and digest are recorded. Imported application traces are a later milestone; no application performance claim is made from synthetic traffic alone.

Sweeps vary client count, per-level capacity/ways/latency, shared depth, line size, link width and workload working set. Unsupported parameter combinations fail before running.

Compare both equal-total-capacity hierarchies and unconstrained capacity additions. Adding a level can increase hit latency or contention; it is not assumed to improve performance.


## 4. Measurement rules

Each run has initialization, warmup, measurement, drain and optional flush phases.

After every client completes its warmup quota, stop new issue and drain in-flight traffic without flushing caches. Reset measurement counters and start the measured phase together. After the measured quotas are issued, drain their responses; measure elapsed cycles from measurement release through the final measured completion. Flush traffic is reported separately.

Required output:

- Per node: demand lookups, hits, misses, permission misses, evictions, dirty writebacks and queue-stall cycles.
- Per coherence domain: GetS/GetM/Upgrade counts, probes, invalidations and ownership transfers.
- Per link: control messages, payload bytes, busy cycles and backpressure cycles.
- Per client and aggregate: completed loads/stores, throughput, mean/p50/p95/p99 latency and maximum latency.
- Per queue: occupancy distribution and maximum occupancy.
- Run metadata: schema version, expanded configuration, code revision, workload digest, seed, phase lengths and pass/fail status.

A demand miss is counted once for an accepted demand lookup requiring a fill; an S-to-M upgrade is a permission miss, not a data miss. Probe and writeback traffic have separate counters. Each shared level reports its own incoming ReadLine hit ratio, not a ratio divided by CPU operations.

Latency = CPU response cycle minus CPU acceptance cycle. Throughput = measured completed CPU operations / measured elapsed cycles. Report cache-access throughput rather than IPC because no instruction-executing CPU exists. Miss rate denominators and zero-denominator behavior must be explicit (null when undefined).

Use multiple fixed seeds for stochastic workloads, retain per-seed results and report dispersion. Do not claim measurements until the simulator exists and correctness checks pass.


## 5. Correctness and verification

Runtime invariants:

- At most one private M owner per line, including snoop-visible buffers.
- An M owner excludes other private S/M copies after completed ownership transfer.
- All valid S copies agree on data.
- No CPU store commits without exclusive ownership.
- Grants wait for all required probe acknowledgments.
- Every accepted CPU request completes exactly once.
- No buffer or queue exceeds its configured capacity.
- The most recent committed bytes are never lost during eviction, transfer or flush.

Transient states are checked using ownership/permission tokens and data-responsibility tracking; simply counting stable state bits is not a sufficient invariant.

Directed regressions cover every stable-state table entry, concurrent read/store misses, competing upgrades, probes against queued eviction, full response queues, dirty shared victims, arbitrary stalls, and reset. Reset is initially allowed only before traffic; runtime reset semantics are deferred.

Random tests use small address spaces to force sharing and conflicts. On failure save seed, expanded configuration, recent messages, per-line state and accepted/completed request logs.

Mandatory depth regression: zero, one, two and three shared levels using the same controllers. Each must match reference values and flushed memory. Include a hierarchy whose intermediate cache is smaller than its upstream cache to exercise non-inclusion.


## Proposed command-line contract

These commands define intended behavior; they are not currently installed:

```text
cachelab validate --config configs/example.yaml
cachelab run --config configs/example.yaml --workload workloads/example.yaml --mode functional --output results/run
cachelab run --config configs/example.yaml --workload workloads/example.yaml --mode timing --output results/run
cachelab sweep --manifest experiments/example.yaml --output results/sweep
```

A run directory contains expanded-config.json, workload.json, metrics.json and run.json. Failure additionally produces failure-trace.json. run.json records code revision, schema version, seed, status and termination reason. Existing output directories are rejected unless an explicit overwrite option is supplied.

Exit status is zero only for successful validation or a completed, checked run. Invalid input, correctness failure and timeout are distinct nonzero outcomes. Timed-out or failed runs must never enter aggregate performance rankings.

A sweep manifest specifies a base configuration, parameter combinations, workload set and seeds. Each expanded combination gets a stable identifier; invalid combinations are recorded as rejected rather than silently substituted.

## Configuration selection experiment

Before ranking candidates, record the intended workload mix and selection objective. Candidate variables include shared hierarchy depth, capacities, ways, lookup latencies and link widths. Latencies supplied to the simulator are assumptions until implementation evidence supports them.

Use equal-total-capacity comparisons alongside unconstrained capacity additions. Report per-workload results and tradeoffs between throughput, mean/tail latency and total storage. Storage bits are a proxy, not a measured silicon area or power estimate.

A candidate can be recommended only after:
1. Its functional and timing correctness regressions pass.
2. Fixed workloads, warmup policy, measured quotas and seeds are recorded.
3. Results include baseline comparisons and stochastic dispersion.
4. Sensitivity to assumed latency and workload mix is examined.
5. The selected objective and reasons for accepting tradeoffs are documented.

Archive a selection report with configuration digest, code revision, raw results and limitations. This report supplies the selected starting point for the RTL microarchitecture; no numerical winner is assumed in advance.

## Simulator delivery gates

1. Typed messages, immutable configuration and topology validation.
2. Byte-accurate functional MSI model with independent reference checking.
3. Bounded cycle model with deterministic arbitration and link timing.
4. Directed latency checks, sharing/race tests and depth regressions.
5. Workload runner, sweep runner and machine-readable reports.
6. Configuration-selection report suitable for RTL planning.

Tests must verify observable behavior rather than duplicate controller code. Small hand-calculated cases establish hit/miss and transfer timing; stressed finite queues establish that the simulator has not hidden resource dependencies behind unbounded buffers.
