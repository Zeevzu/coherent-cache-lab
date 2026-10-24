# Coherent Cache Lab — Project Requirements

This is the preserved project baseline. Its original requirements, defaults and planning material are retained below. Detailed subsystem behavior is maintained in [architecture.md](architecture.md); simulator behavior in [simulator-spec.md](simulator-spec.md). The [RTL microarchitecture](rtl-microarchitecture.md) remains pending configuration selection. Original numerical defaults are experiment starting points, not selected RTL parameters.

Status: proposed implementation baseline, version 0.1  
Date: 2026-10-25  
Scope: architecture, simulator contracts, experiments, and verification plan. No simulator or RTL is implemented by this document.

## 1. Goals and design decisions

Build a configurable multicore memory subsystem, explore it using a deterministic simulator and reproducible benchmarks, then implement a selected configuration in SystemVerilog with formal checks and UVM verification.

The main architectural requirement is composability: cache controllers must depend on ports and capabilities, not hard-coded L1/L2/L3 classes or a fixed number of levels.

Baseline decisions:

- Parameterized CPU request generators, each connected to a private data cache.
- Write-back, write-allocate MSI coherence among the private caches.
- One ordered snooping coherence fabric, followed by zero or more shared cache levels and a memory model.
- A blocking private cache and one globally active coherence transaction initially; local hits can still proceed subject to snoop arbitration.
- Physically addressed, byte-addressable memory; one clock domain.
- Python functional and cycle-stepped simulator front ends using common configuration and transaction definitions.
- Explicit byte data and an independent architectural reference memory; timing-only correctness is insufficient.
- Configurable shared hierarchy depth from the first implementation.

These are engineering choices for the first version, not results of performance experiments. Later versions can add nonblocking caches, hierarchical coherence, or more detailed memory timing behind the same interfaces.

## 2. Baseline topology

```mermaid
flowchart TD
    C0["CPU 0 traffic"] --> P0["Private cache 0"]
    C1["CPU 1 traffic"] --> P1["Private cache 1"]
    P0 <--> F["MSI snoop fabric"]
    P1 <--> F
    F <--> L2["Shared cache"]
    L2 <--> L3["Optional shared cache"]
    L3 <--> M["Main memory"]
```

The diagram shows two clients; client count is configurable. The optional node is removed by connecting its upstream node directly to memory. Any number of shared cache instances can be inserted in the same way.

Two independent graphs are represented in configuration:

1. The downstream storage graph routes reads, fills, and writebacks toward memory.
2. The coherence domain identifies the agents that must observe probes and the fabric that serializes ownership changes.

Baseline storage is a rooted tree with one downstream parent per cache and a single shared chain below the fabric. Cycles, multiple homes for an address, or an unconnected client are errors. Cache level numbers are display metadata derived from topology, never routing logic.

## 3. Components and ownership of responsibilities

| Component | Responsibility | Must not assume |
| --- | --- | --- |
| Traffic source | Generate/replay loads, stores, delays and barriers; obey issue limits | Cache depth or hit latency |
| Private cache controller | MSI state, local data, allocation, eviction and CPU completion | Number or names of shared levels |
| Coherence fabric | Fair arbitration, broadcast probes, collect acknowledgments, select current data source, complete ownership transfer | Shared cache geometry |
| Shared cache controller | Generic line read/writeback service, replacement and downstream misses | CPU count or MSI sharer identities |
| Memory controller | Sparse backing data, bounded queue and modeled service latency | Upstream cache count |
| Link | Buffering, bandwidth, latency and backpressure | Message meaning beyond channel class |
| Scheduler | Cycle phases and deterministic ordering | Cache protocol details |
| Reference checker | Check architectural data and ordering independently | Implementation cache states |
| Metrics collector | Component counters, latency samples, traffic and run metadata | Fixed L1/L2 field names |

A cache instance combines a storage array, a controller policy, a replacement policy, bounded queues, and port bindings. Shared caches are instantiated from one implementation regardless of hierarchy depth.

## 4. Adding layers without redesigning the simulator

### 4.1 Shared levels: supported in the baseline

To change private L1 → fabric → shared L2 → memory into private L1 → fabric → shared L2 → shared L3 → memory:

1. Instantiate another shared-cache node with its own capacity, associativity, latency and queues.
2. Set L2's downstream connection to that node.
3. Connect the new node to memory.
4. Validate the graph and run the same tests and benchmarks.

No CPU, scheduler, coherence-fabric, or benchmark change is permitted for this operation. Statistics are automatically emitted under the new node's ID.

All shared levels use a non-inclusive, non-exclusive allocation policy. Evicting a shared line does not invalidate private copies. A shared copy may be stale while a private cache owns the line in M; shared storage cannot be consulted as the authoritative source until coherence probes have resolved ownership.

All levels use the same line size in version 0.1. A line-size conversion adapter is a future feature, not an implicit behavior.

### 4.2 Private and clustered levels: planned extension

Inserting a private L2 between an L1 and the snoop fabric changes coherence responsibility. It is not equivalent to adding a shared storage cache.

The extension point is a coherence-agent interface implemented either by a single private cache or by a subtree proxy. A future proxy must:

- Represent its entire subtree as one external MSI participant.
- Track or probe descendant copies before granting ownership externally.
- Collect descendant invalidation acknowledgments and the newest dirty data.
- Serialize descendant accesses against external probes.
- Preserve the single-writer invariant across the subtree boundary.
- Define metadata capacity, eviction recalls, transient states and progress guarantees.

The baseline validator rejects subtree proxies, multiple snoop domains, private intermediate caches, and arbitrary mesh topologies until their controllers and tests exist. Interfaces reserve this path; this document does not claim that hierarchical coherence is already specified or implemented.

## 5. Configurable parameters and starting values

Starting values are experiment defaults, not claims about a commercial processor.

| Parameter | Default | Constraint |
| --- | --- | --- |
| CPU clients | 4 | Positive integer |
| Physical address width | 32 bits | All requests in range |
| CPU data width | 64 bits | Byte multiple |
| Line size | 64 bytes | Power of two; common across the domain |
| Private capacity / ways | 16 KiB / 4 | Integral, power-of-two set count |
| Shared capacity / ways | 256 KiB / 8 | Same geometry constraints |
| Replacement | LRU | Invalid way first; lowest way breaks ties |
| Private lookup latency | 1 cycle | Positive integer |
| Shared lookup latency | 8 cycles | Positive integer |
| Memory service latency | 100 cycles | Positive integer; simplified fixed service |
| Link propagation latency | 1 cycle | Positive integer |
| Link data width | 16 bytes/cycle | Positive integer |
| CPU outstanding requests | 1 per CPU | Baseline supports exactly 1 |
| Private miss slots | 1 | Blocking baseline |
| Active coherence transactions | 1 globally | Baseline serialization limit |
| Request / response / probe queue depth | 2 each | Positive and independently bounded |
| Writeback buffer depth | 1 | Positive |
| Memory service concurrency | 1 | FIFO service baseline |
| Reset data | Zero | Sparse memory defaults to zero |
| Random seed | 1 | Explicit and recorded |

For capacity C, line bytes B and ways W, sets = C / (B × W). The offset is address mod B; set = floor(address/B) mod sets; tag = floor(address/(B × sets)).

Baseline accesses are naturally aligned loads/stores of 1, 2, 4 or 8 bytes, contained within a line and within the configured CPU width. Data is little-endian. Unsupported or crossing accesses fail validation rather than being silently split. Instruction caches, virtual memory, atomics, DMA, MMIO, prefetchers, ECC and speculative execution are out of scope.

## 6. Configuration format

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

## 7. Transaction and port contracts

### 7.1 CPU interface

Request fields: request_id, client_id, per-client sequence, operation, byte address, size_bytes, store_data, byte_enable and earliest_issue_cycle. Baseline byte enables cover exactly the requested bytes.

Response fields: request_id, client_id, status, load_data and completion_cycle. Every accepted request receives exactly one response. IDs remain unique until completion; the implementation may use monotonically increasing IDs.

A store response means its bytes have committed to the coherent private line, not that DRAM has been updated. A load response contains the value observed at its serialization point.

### 7.2 Coherence interface

Messages include GetS, GetM, Upgrade, ProbeRead, ProbeInvalidate, ProbeAck, ProbeData, GrantS, GrantM, GrantAck, PutM and PutAck. Common fields include transaction_id, originating request_id, source, destination, line_address, message type, data-valid flag and optional full-line data.

A grant carrying a fill includes the entire line. ProbeData from an M owner contains the entire newest line. GrantAck confirms that the requester installed permission and completed its pending access. The fabric retains its transaction until this acknowledgment, so a second ownership transfer cannot overtake installation.

S evictions are silent because the baseline broadcasts probes and maintains no sharer directory. Dirty evictions use PutM and are acknowledged. There is no direct untracked access to memory by a private cache.

### 7.3 Storage interface

ReadLine(line_address, transaction_id) returns LineData. WritebackLine(line_address, full_line_data, transaction_id) returns WriteAck. Writebacks allocate in shared caches; on a miss, a full-line writeback does not fetch old data.

Each shared level returns a write acknowledgment only after it has safely retained the line in its array or reserved buffer. It need not flush to memory before acknowledging. ReadLine must observe earlier accepted writebacks to the same line; forwarding or stalling is required.

### 7.4 Flow control

Ports use valid/ready semantics. Acceptance occurs once when both are asserted on a clock boundary. Senders hold payload stable while stalled; receivers cannot accept beyond reserved capacity. Messages are never dropped.

Requests, responses, probes and probe replies use separate bounded channels. A controller must service probes even while a CPU miss is pending. Response and probe completion resources are reserved before launching a transaction. Unbounded software queues must not conceal RTL resource requirements.

## 8. MSI behavior and ordering

### 8.1 Stable private-cache actions

| Local event | I | S | M |
| --- | --- | --- | --- |
| Load | GetS, install S, return data | Return data | Return data |
| Store | GetM, install M, apply bytes | Upgrade, wait for invalidations, enter M, apply bytes | Apply bytes locally |
| Eviction | Nothing | Discard | PutM and await safe handoff |
| ProbeRead | Ack absent | Ack shared | Supply data and downgrade to S |
| ProbeInvalidate | Ack absent | Invalidate and ack | Supply data, invalidate and ack |

MSI always grants S on a read miss, even when there are no other copies. There is no E state.

### 8.2 Fabric transactions

For GetS, probe all other agents. If an M owner supplies data, write that current line into the shared storage hierarchy and await WriteAck before granting S. Otherwise fetch through the shared hierarchy. Downgrading M to S without preserving current data below the private caches is forbidden.

For GetM, invalidate all other agents and await every acknowledgment. Use M-owner data if supplied; otherwise read the shared hierarchy. Grant M only after data and all invalidation acknowledgments are available. Shared storage may remain stale while the new owner is M.

For Upgrade, retain the requester's S data and invalidate other agents. If the requester loses its S copy before its request wins arbitration, convert the operation to GetM. Never grant M based on an invalidated saved copy.

For PutM, retain the latest data in the private line or eviction buffer until ownership of that data has safely transferred. Write the line through the storage port and return PutAck after WriteAck. A line address in an eviction buffer remains snoop-visible.

Queued private requests are revalidated at arbitration. If a probe consumes an eviction buffer and transfers its data, cancel the queued PutM before it can issue a stale writeback. Transaction IDs prevent delayed acknowledgments from completing a reused slot.

### 8.3 Transient state requirements

Controller implementation must explicitly represent waiting for shared data, waiting for exclusive permission, upgrade pending, dirty eviction pending and fill installation. Stable MSI states alone are insufficient.

Probes take priority over CPU operations on the same line at a cycle boundary. A pending, ungranted store has no architectural effect. CPU operations cannot read uninstalled fill data or modify a line whose ownership is being revoked. A pending request that loses permission retries internally without generating a second CPU completion.

The single-active fabric transaction simplifies races but does not remove races between local hits, queued upgrades, evictions and probes. Directed tests must cover each.

### 8.4 Architectural ordering

Baseline clients issue in program order with one outstanding operation and no store buffer. Loads linearize when their data is sampled; stores linearize when bytes are committed with M permission. Probe arbitration precedes local CPU commits in the cycle.

The simulator assigns an observation ordinal to same-cycle commits using stable component ID order. The independent reference memory consumes this total order, checks every load, then applies committed stores. This supplies an executable sequential-consistency contract for the baseline; coherence alone is not treated as a memory-ordering proof.

Traffic barriers release only when all named clients arrive and their previous requests complete. Barriers are harness controls, not an implemented ISA instruction.

## 9. Inclusion, replacement and data preservation

Shared arrays are non-inclusive/non-exclusive: a private line can exist without a lower-level copy, and duplicate clean copies are permitted. While M exists, only that private owner or its snoop-visible eviction buffer is authoritative.

A shared dirty eviction writes its retained data downstream before reusing the victim storage. It may contain an older snapshot while a private M owner exists; this is safe only because all private miss traffic passes through the fabric and probes resolve ownership before any lower-level response is used.

Once no private M owner exists, the newest value must be retained by the shared hierarchy, backing memory or an explicitly tracked in-flight buffer. Read-after-write forwarding/stalling enforces this across each shared interface.

Replacement uses invalid ways first, then exact LRU. Completed demand accesses and fills update recency; probes do not. Writeback allocation/update makes the written shared line MRU. A reserved victim is not available to a second request.

A flush operation used at experiment termination recalls private M lines, drains dirty shared levels from top to bottom, and waits for memory acknowledgments. After flush, physical memory must equal the reference memory. Ordinary store completion does not imply this equality.

## 10. Simulator architecture and timing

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

## 11. Workloads and benchmark plan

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

## 12. Measurement rules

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

## 13. Correctness and verification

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

## 14. RTL, formal and UVM mapping

Implement the first RTL target only after a simulator baseline passes the above acceptance tests. Initial RTL uses the same blocking MSI protocol and a selected small parameter set.

Map components to private_cache, snoop_fabric, shared_cache, memory_adapter and ready/valid channels. Software transaction IDs map to bounded hardware tags with explicit lifetime and reuse checks. Storage arrays are separate from control FSMs; reset invalidates tags instead of clearing every data bit.

Formal safety targets include valid/ready stability, queue conservation, unique ownership, no stale responses, no double completion and data preservation across eviction. Use reduced geometries and symbolic tracked addresses. Liveness requires explicit assumptions of fair arbitration and eventual downstream response; bounded watchdog tests are not proofs of deadlock freedom.

UVM agents drive CPU ports and memory backpressure. Monitors collect architectural completions and protocol events; an independent scoreboard checks data and permitted ordering. Functional coverage crosses MSI state, request type, snoop type, hit/miss, victim state and stalls.

Simulator/RTL comparison initially checks architectural results and protocol invariants. Cycle-exact comparison is enabled only after arbitration, buffering, SRAM timing and reset behavior are aligned. Different legal concurrent interleavings must not be mistaken for data failures.

## 15. Implementation milestones and exit criteria

1. Configuration and interfaces: parse/validate configurations and instantiate zero-to-three shared levels without level-specific code.
2. Functional model: byte-accurate loads/stores, MSI transitions, dirty eviction and independent reference checks.
3. Timing model: finite queues, deterministic scheduling, arbitration and backpressure; hand-calculated latency tests pass.
4. Benchmarks: reproducible synthetic suite, parameter sweeps, metrics and saved run metadata.
5. RTL baseline: selected configuration, synthesizable controllers and matching architectural tests.
6. Verification: formal safety properties, UVM stress/coverage and documented liveness assumptions.
7. Extensions: multiple outstanding misses, banked shared caches, subtree coherence agents, alternative policies and richer memory models.

Before implementation starts, this document is the reviewable baseline. Algorithmic extensions must update supported configuration capabilities and add a regression; they must not silently change existing experiment semantics.
