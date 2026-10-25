# Coherent Cache Lab
# Simulator Specification

Version 0.2 — Draft for implementation  
Date: 2026-10-25

## Contents

1. Scope and conformance
2. Simulator organization
3. Configuration model
4. Component interfaces
5. Functional execution
6. Cycle execution and transport
7. Controller modeling rules
8. Workload interface
9. Run lifecycle
10. Observability and measurement
11. Correctness and failure semantics
12. Experiment and configuration selection
13. Command-line and result interface
14. Conformance tests

## 1. Scope and conformance

This document specifies the behavior of the software simulator used to evaluate the [cache architecture](architecture.md). It defines accepted inputs, component interfaces, execution order, modeled timing, outputs and correctness checks. **Shall** is mandatory; **may** identifies permitted alternatives. Examples are informative unless explicitly designated as normative.

The simulator shall implement the architectural data, permission and ordering contracts. It shall not use simulator-specific ordering conventions as additional hardware architectural requirements.

Two execution modes are defined:

| Mode | Required behavior | Permitted results |
| --- | --- | --- |
| Functional | Execute logical cache/coherence transactions and check data | Operation counts, cache events and correctness |
| Timing | Model finite resources, arbitration, links and cycle delays | Functional results plus cycles, latency, occupancy and throughput |

The baseline implementation profile shall support one outstanding request per client, one active coherence-home transaction, one miss slot per private cache, blocking shared caches and one active memory operation. Other concurrency values shall be rejected until implemented and independently validated.

This is a memory-subsystem simulator. It shall not report IPC, CPU execution time, measured silicon area or measured power. No simulator implementation or performance result is claimed by this specification.

## 2. Simulator organization

The simulator comprises a configuration elaborator, workload sources, modeled hardware components, an execution engine, an independent checker and a metrics collector.

| Component | Owns | Does not own |
| --- | --- | --- |
| Elaborator | Immutable configuration, graph validation, connections | Runtime protocol state |
| Workload source | Per-client issue sequence, data dependencies, barriers | Cache behavior |
| Cache model | Tags, data, permissions, replacement and pending operations | Global simulation time |
| Home model | Coherence arbitration, probe collection, grants | Benchmark generation |
| Link model | Delivery reservations, serialization, propagation | Coherence transitions |
| Memory model | Sparse bytes, FIFO and service timer | Reference expected values |
| Engine | Time, evaluation order, atomic state updates | Protocol policy |
| Checker | Reference bytes, committed-operation history and invariants | Cache lookup/transition implementation |
| Collector | Counters, distributions and output records | State changes affecting execution |

Component state shall not be shared through mutable aliases. A sender shall transfer immutable message values. The checker shall not obtain expected data from cache or backing-memory response data.

The registry shall instantiate components by kind and ID. Shared cache depth shall not appear in controller conditionals such as “if L2” or “if L3.”

## 3. Configuration model

### 3.1 Required global fields

| Field | Type / unit | Rule |
| --- | --- | --- |
| schema_version | Integer | 1 for this format |
| seed | Unsigned 64-bit integer | Required, including deterministic runs |
| address_bits | Integer | Positive |
| cpu_data_bits | Bits | Positive multiple of 8 |
| line_bytes | Bytes | Power of two |
| nodes | List | Unique nonempty string IDs |
| coherence_domains | List | Exactly one in the baseline |
| defaults | Mapping | Explicit common cache/link settings |
| run | Mapping | Phase quotas and termination limits |

Unknown fields shall be errors. Missing fields shall be errors except where a default is explicitly defined below. Boolean values shall not be accepted as integers. Physical addresses and cycle counts use nonnegative integer arithmetic without silent overflow.

### 3.2 Node types

| Kind | Required fields beyond id and kind |
| --- | --- |
| traffic_source | downstream, outstanding |
| private_msi | downstream, capacity_bytes, ways, lookup_cycles |
| snoop_fabric | downstream, protocol, active_transactions |
| shared_cache | downstream, capacity_bytes, ways, lookup_cycles |
| memory | service_cycles, concurrency, request_queue_depth |

Cache nodes inherit replacement, request_queue_depth, response_queue_depth, probe_queue_depth and writeback_depth from defaults.cache; explicit node fields override inherited values. The baseline accepts only replacement=lru. All capacities and queue depths shall be positive integers. lookup_cycles and service_cycles shall be at least one.

For every cache, sets = capacity_bytes / (line_bytes × ways) shall be an integral power of two. Each domain lists id, fabric and agents. Every private cache shall appear exactly once and shall connect directly to its listed fabric.

### 3.3 Link elaboration

Each downstream connection creates independent request and response logical lanes. Domain membership additionally creates probe, probe-response and grant-completion lanes. Dirty release uses the request lane; grants and release acknowledgments use the response lane.

Every lane uses defaults.link.latency_cycles and defaults.link.bytes_per_cycle, both positive integers. The baseline has no per-edge overrides. Every lane has independent serialization capacity; results shall identify this assumption. Modeling multiple channels on a single physical bus requires a separately specified arbitration model.

Destination queue capacity is supplied by the receiving component. Grant-completion and probe-response receive storage shall be reserved by the home for the active transaction, with one completion slot and one reply slot per probed agent.

### 3.4 Validation and expansion

The elaborator shall reject cycles, missing destinations, disconnected nodes, multiple memories, unsupported node kinds, invalid geometry, mismatched domains and unsupported concurrency. After the fabric, only a chain of shared caches ending in memory is supported. Zero shared nodes is legal.

It shall expand defaults and derived geometry into a canonical configuration and emit a SHA-256 digest of canonical JSON (sorted mapping keys, UTF-8, compact separators). Node lists shall be normalized by ID before hashing. List order shall not change component scheduling.

To insert a shared level, a configuration shall add one shared_cache node and redirect the upstream downstream field. No workload or controller change is permitted.

### 3.5 Complete example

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
  - {id: p0, kind: private_msi, capacity_bytes: 16384, ways: 4, lookup_cycles: 1, downstream: home}
  - {id: p1, kind: private_msi, capacity_bytes: 16384, ways: 4, lookup_cycles: 1, downstream: home}
  - {id: home, kind: snoop_fabric, protocol: msi, active_transactions: 1, downstream: shared0}
  - {id: shared0, kind: shared_cache, capacity_bytes: 262144, ways: 8, lookup_cycles: 8, downstream: mem}
  - {id: mem, kind: memory, service_cycles: 100, concurrency: 1, request_queue_depth: 2}
coherence_domains:
  - {id: domain0, fabric: home, agents: [p0, p1]}
run:
  warmup_ops_per_cpu: 1000
  measured_ops_per_cpu: 10000
  max_cycles: 10000000
  no_progress_cycles: 10000
  max_functional_ops: 1000000
  flush_at_end: true
```

No implicit domain-based routing is permitted; every private node explicitly names its downstream home.

## 4. Component interfaces

### 4.1 Messages

CPU requests contain client_id, request_id, sequence, operation, address, size_bytes and store_data for stores. CPU responses contain client_id, request_id and load_data for loads. Architectural protocol fields and message meanings are defined in the architecture document.

Timing metadata—creation boundary, acceptance boundary, delivery boundary, phase and parent request ID—shall be separate from the protocol payload. It shall not affect protocol legality.

### 4.2 Component execution contract

| Interface | Contract |
| --- | --- |
| inspect | Return a read-only state snapshot |
| evaluate(snapshot, inputs, time) | Produce proposed transfers and state updates without mutation |
| commit(resolved_actions) | Apply engine-approved changes once |
| is_quiescent | True only with no pending operation, message or timer |
| observe | Export checker/metrics events without changing state |

An implementation may use different function names, but shall preserve these semantics. Components shall not recursively execute downstream components in timing mode.

## 5. Functional execution

Functional mode shall choose the next eligible client in round-robin order over sorted client IDs, starting with the first ID. It shall complete one logical client operation, including required coherence and storage work, before choosing another.

It shall exercise allocation, dirty replacement, MSI transitions and data checking. It shall not simulate contention or claim to validate transient timing races. Cycles, latency and utilization fields shall be absent or null with mode=functional.

Earliest-issue timing constraints are ignored in functional mode; per-client order, response dependencies and barriers remain binding. All completed operations count toward max_functional_ops. An unsatisfiable barrier or lack of any eligible operation before completion shall terminate with an explicit workload-progress failure.

## 6. Cycle execution and transport

### 6.1 Time convention

Time t denotes an integer clock boundary, starting at zero. The interval [t,t+1) is cycle t. A latency L begun at boundary t makes its result available at boundary t+L. It cannot be consumed earlier.

At boundary t the engine shall:

1. Deliver messages and timer expirations scheduled for t into previously reserved destinations.
2. Freeze the current state.
3. Evaluate components, applying probe priority over same-line local access and round-robin resource arbitration.
4. Resolve transfers against available reservations and commit all selected state changes.
5. Record observations and occupancy for interval [t,t+1).

A queue item newly accepted in step 4 shall not be serviced until the next boundary. An item delivered in step 1 may be serviced at boundary t. Newly freed queue slots in step 4 are not available to other step-4 acceptances until t+1. These rules remove evaluation-order-dependent fall-through behavior.

### 6.2 Link timing

For payload P bytes and width W bytes/cycle, serialization S = max(1, ceil(P/W)). Control-only messages use P=0. With propagation L, a message accepted by a free lane at t arrives at t+S+L. The lane can start its next message at t+S.

Headers occupy the control transfer implicitly; payload-bearing messages have no additional header beat in this simplified model. CPU messages carrying data serialize their configured CPU data width; line-data messages serialize B bytes.

Acceptance reserves a destination queue slot including in-flight messages. No unbounded delivery queue is permitted. The sender shall retain stable valid/payload while blocked.

Example: a 64-byte line over a 16-byte lane with propagation 1, accepted at t=10, occupies [10,14) and arrives at boundary 15.

### 6.3 Lookup and memory timing

A cache starts a lookup when it dequeues a request and reserves its lookup resource. The result appears after lookup_cycles. The resource remains busy through that boundary; no second lookup starts on that same resource until the following boundary.

The blocking shared controller retains its operation slot through victim writeback and response acceptance. Memory dequeues one request, completes service after service_cycles, and retains its operation slot until the response lane accepts its response. Reads and full-line writes use the same service latency.

Queueing, lookup, serialization, propagation and service are separate delays; no configured latency shall be charged twice.

### 6.4 Determinism

Simultaneous independent observations are ordered by normalized component ID and then local event ordinal for logging and reference replay. Arbitration is round-robin and advances only on acceptance. Components shall use isolated pseudorandom streams derived from the run seed and stable component ID; adding an unused component shall not perturb another component's stream.

The implementation shall record the pseudorandom algorithm/version. Identical inputs and implementation revision shall produce identical architectural event logs and metrics.

## 7. Controller modeling rules

The simulator shall implement the architectural transaction contracts, including grant completion, data preservation on downgrade and dirty eviction, and revalidation before presenting an acquisition or release.

Private controllers shall process probes during pending CPU misses. A queued Upgrade invalidated before presentation shall become GetM. A queued dirty release consumed by a probe shall not later overwrite newer data. Presented messages shall obey stable-under-stall rules.

Cache replacement shall choose an invalid way first, then exact LRU; lowest way index breaks ties. Completed local demand accesses and fills update recency. Probes do not. Shared writeback updates and allocations make the line most recently used. A reserved victim cannot be allocated by another operation.

Miss counts shall be latched once per originating lookup. Replays caused by permission loss shall generate explicit replay events rather than new CPU requests.

The home shall reserve response/probe completion resources before starting a transaction. Waiting for a resource shall stall, never allocate an unbounded substitute.

## 8. Workload interface

### 8.1 Trace records

A versioned JSON-lines trace begins with a header containing schema_version, client_ids and initial_memory. Remaining records have:

| Field | Rule |
| --- | --- |
| client_id, sequence | Sequence starts at zero and increases by one per client |
| operation | load, store or barrier |
| address, size_bytes | Required for memory operations; architecture legality applies |
| store_data | Required only for store; unsigned value fitting size |
| earliest_issue_cycle | Nonnegative; optional default 0 |
| barrier_id, participants | Required for barrier; same participant list at every arrival |

Initial memory is a list of nonoverlapping address/byte-array regions; unspecified bytes are zero. Both simulated memory and independent reference memory receive the same initialization input through separate storage.

A source shall issue only its next record, after the preceding response, at or after earliest_issue_cycle. Barriers do not count toward memory-operation quotas. A barrier releases when all listed clients have arrived and their preceding requests have completed; subsequent issue begins no earlier than the next boundary.

### 8.2 Generated traffic

Generators shall expose next_request and accept_response behavior and record their parameters. A dependent pointer chase shall compute its next address from returned data. Precomputed independent addresses shall not be labeled a dependent workload.

Required workload families are repeated-line reads, sequential streams, strides, capacity sweeps, private disjoint regions, shared reads, synchronized true sharing, false sharing, producer/consumer, dirty conflict thrashing and seeded mixed traffic.

Cross-client dependencies shall use explicit barriers or response-driven synchronization. Traces whose barriers cannot be reached within phase quotas shall be rejected.

## 9. Run lifecycle

| Phase | Issue policy | Exit condition |
| --- | --- | --- |
| Initialization | No client issue | Memory initialized; caches invalid; checker ready |
| Warmup | Each client issues its warmup quota | Every client reaches quota |
| Warmup drain | No new issue | All components and links quiescent |
| Measurement | Each client issues measured quota | Every quota issued |
| Measurement drain | No new issue | All measured responses and protocol work complete |
| Flush | No client issue | Dirty data reaches memory, if enabled |
| Finalization | No issue | Checks and artifacts complete |

Each client stops independently when its phase quota is reached. Caches, replacement state and workload state survive warmup drain. Counters reset at measurement release; memory is not reinitialized.

Measurement window [t_start,t_end) ends at the boundary when the final measured CPU response is accepted. Subsequent protocol drain and flush cycles are recorded separately. Traffic accepted inside the window is counted in window traffic statistics even if it arrives later; request latency samples include only measured CPU operations.

max_cycles bounds the whole timing run, including warmup and flush. no_progress_cycles measures boundaries without a transfer, service completion or architectural completion; elapsed service time alone is not progress. It is a diagnostic threshold and shall exceed expected legitimate quiet delays. A timeout is not proof of deadlock.

## 10. Observability and measurement

Every event shall include run ID, phase, component ID, time/functional ordinal, event type and relevant request/transaction IDs. Payload logging may be limited to a bounded recent-event buffer; invariant failures shall capture affected line data.

| Metric | Definition |
| --- | --- |
| CPU latency | Response acceptance boundary − request acceptance boundary |
| Issue delay | Request acceptance boundary − first eligible issue boundary |
| Throughput | Measured CPU completions / (t_end−t_start) |
| Private data miss rate | Demand accesses requiring an initial fill / initial demand lookups |
| Permission miss count | Initial S-to-M demands requiring upgrade |
| Shared read miss rate | ReadLine misses / incoming ReadLine lookups |
| Link payload bytes | Sum of P for messages accepted in window |
| Link busy cycles | Serialization intervals intersected with measurement window |
| Queue occupancy | Committed occupancy sampled for each interval in window |
| Backpressure cycles | Intervals with valid and no acceptance |

Probe traffic, writebacks and permission replays shall have separate counters. Occupancy shall distinguish resident queue entries from in-flight reserved slots. Mean latency is the arithmetic mean; percentile p uses sorted sample index ceil(p×n), with one-based indexing. Empty distributions and zero denominators yield null, never zero.

Functional mode shall not populate time-based metrics. Per-node metrics are keyed by node ID; adding layers shall require no report-schema changes. Per-client counts shall sum to aggregate CPU counts.

## 11. Correctness and failure semantics

At every architectural commit, an independent reference memory shall apply stores and check loads in the observed commit order. This order shall preserve each client's request order and real completion dependencies. Checker state shall not reuse cache-model lookup, replacement or MSI transition logic.

Runtime checks shall cover unique write permission, exclusion of other readable copies, agreement of shared data, latest-data responsibility, bounded resources, matched transaction IDs and exactly-once completion. Transient permissions and eviction buffers shall participate in these checks.

If flush is enabled, final simulated backing bytes shall match reference bytes over all initialized or accessed addresses. Without flush, backing-memory equality shall not be required while dirty owners exist.

On failure, stop issuing requests, preserve the failure state and emit a failed run record. The simulator shall not silently repair state, drop a request or rank partial metrics as successful performance.

## 12. Experiment and configuration selection

A sweep manifest shall identify a base configuration, explicit parameter combinations, workload definitions, seed list, constraints and ranking objective. Each valid combination shall retain its expanded configuration and raw run results. Invalid combinations are recorded with a reason.

Experiments shall compare equal-total-capacity hierarchies separately from configurations that add capacity. Latency and bandwidth assumptions shall accompany every comparison. Stochastic results retain per-seed measurements and dispersion.

The selection report shall state workload weights, objective, constraints, baseline, correctness status and sensitivity to assumed timing. If candidates trade throughput against latency or storage, report the tradeoff rather than declaring an unspecified universal optimum.

Only successful measured runs may support a selection. The chosen configuration digest and supporting results become inputs to the RTL microarchitecture document; simulation alone does not establish achievable clock rate, area or power.

## 13. Command-line and result interface

The following commands are specified interfaces, not existing executables:

```text
cachelab validate --config CONFIG
cachelab run --config CONFIG --workload WORKLOAD --mode functional|timing --output DIR
cachelab sweep --manifest MANIFEST --output DIR
```

Existing output directories shall be rejected. Exit codes: 0 success; 2 invalid input; 3 correctness failure; 4 termination limit/progress failure; 5 internal simulator failure.

A run directory shall contain expanded-config.json, workload.json, run.json and metrics.json. A failed run additionally contains failure-trace.json when execution began. run.json contains schema version, mode, status, termination reason, configuration/workload digests, implementation revision, seed, PRNG version and phase boundaries. Functional phase boundaries use operation ordinals, not fabricated cycles.

A sweep additionally emits an index of all combinations and their statuses. Any aggregate report shall link each value to the originating run ID.

## 14. Conformance tests

| Test group | Required evidence |
| --- | --- |
| Configuration | Reject illegal geometry, cycles, missing edges, unknown fields and unsupported concurrency |
| Composition | Identical controllers pass with zero through three shared levels, including a smaller intermediate cache |
| Data | Subword stores preserve neighboring bytes; loads use correct endianness and zero extension |
| Coherence | All stable-state actions, competing upgrades, dirty handoff and probes against queued releases |
| Timing | Hand-calculated lookup/service delays and the link example in Section 6 |
| Flow control | Stable stalled messages, bounded reservations and probe progress during misses |
| Ordering | Reference-check all operations and explicitly test same-line races |
| Lifecycle | No warmup counts in measurement; flush traffic separate; quotas and barriers consistent |
| Determinism | Repeated run produces identical event/metric digests |
| Reporting | Counts conserve requests; failed runs excluded; null metrics handled correctly |

Passing functional tests shall not substitute for timing-race tests. A watchdog shall not substitute for a progress proof.

This specification owns simulator semantics. [Project requirements](project-requirements.md) retains the original planning baseline; the [architecture](architecture.md) owns hardware-visible behavior; [RTL microarchitecture](rtl-microarchitecture.md) remains pending configuration selection. The organization follows the contract-oriented style of the HAS reference inspected in SpecLLM, while defining an original simulator interface.
