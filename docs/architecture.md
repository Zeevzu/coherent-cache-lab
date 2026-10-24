# Cache Subsystem — Architectural Specification

Status: proposed baseline, version 0.1  
Scope: externally observable behavior, topology, component responsibilities and protocol contracts of the complete coherent cache subsystem. This is not an RTL implementation specification.

Parent: [Project requirements](project-requirements.md). Companion: [Simulator specification](simulator-spec.md). Implementation decisions belong in [RTL microarchitecture](rtl-microarchitecture.md).

The subsystem accepts ordered load/store requests from multiple CPU ports and maintains a coherent byte-addressable memory view. Its boundary includes private caches, a coherence fabric, configurable shared cache levels and a downstream memory-service port. Traffic generators, the simulation scheduler and benchmark reporting are outside this module.

## Architectural baseline

The baseline uses write-back, write-allocate MSI private caches, an ordered snoop fabric, and a composable shared storage chain. One outstanding CPU request per client and one active fabric transaction are baseline capabilities. These are deliberate initial restrictions that later revisions may relax. Architectural parameters remain symbolic; numerical experiment defaults are specified by the project requirements.

The architectural contract is independent of Python classes, SRAM macros, pipeline registers and RTL FSM encodings. Configuration depth changes must preserve the contracts below.

## 1. Baseline topology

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


## 2. Components and ownership of responsibilities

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


## 3. Adding layers without redesigning the simulator

### 3.1 Shared levels: supported in the baseline

To change private L1 → fabric → shared L2 → memory into private L1 → fabric → shared L2 → shared L3 → memory:

1. Instantiate another shared-cache node with its own capacity, associativity, latency and queues.
2. Set L2's downstream connection to that node.
3. Connect the new node to memory.
4. Validate the graph and run the same tests and benchmarks.

No CPU, scheduler, coherence-fabric, or benchmark change is permitted for this operation. Statistics are automatically emitted under the new node's ID.

All shared levels use a non-inclusive, non-exclusive allocation policy. Evicting a shared line does not invalidate private copies. A shared copy may be stale while a private cache owns the line in M; shared storage cannot be consulted as the authoritative source until coherence probes have resolved ownership.

All levels use the same line size in version 0.1. A line-size conversion adapter is a future feature, not an implicit behavior.

### 3.2 Private and clustered levels: planned extension

Inserting a private L2 between an L1 and the snoop fabric changes coherence responsibility. It is not equivalent to adding a shared storage cache.

The extension point is a coherence-agent interface implemented either by a single private cache or by a subtree proxy. A future proxy must:

- Represent its entire subtree as one external MSI participant.
- Track or probe descendant copies before granting ownership externally.
- Collect descendant invalidation acknowledgments and the newest dirty data.
- Serialize descendant accesses against external probes.
- Preserve the single-writer invariant across the subtree boundary.
- Define metadata capacity, eviction recalls, transient states and progress guarantees.

The baseline validator rejects subtree proxies, multiple snoop domains, private intermediate caches, and arbitrary mesh topologies until their controllers and tests exist. Interfaces reserve this path; this document does not claim that hierarchical coherence is already specified or implemented.


## 4. Transaction and port contracts

### 4.1 CPU interface

Request fields: request_id, client_id, per-client sequence, operation, byte address, size_bytes, store_data, byte_enable and earliest_issue_cycle. Baseline byte enables cover exactly the requested bytes.

Response fields: request_id, client_id, status, load_data and completion_cycle. Every accepted request receives exactly one response. IDs remain unique until completion; the implementation may use monotonically increasing IDs.

A store response means its bytes have committed to the coherent private line, not that DRAM has been updated. A load response contains the value observed at its serialization point.

### 4.2 Coherence interface

Messages include GetS, GetM, Upgrade, ProbeRead, ProbeInvalidate, ProbeAck, ProbeData, GrantS, GrantM, GrantAck, PutM and PutAck. Common fields include transaction_id, originating request_id, source, destination, line_address, message type, data-valid flag and optional full-line data.

A grant carrying a fill includes the entire line. ProbeData from an M owner contains the entire newest line. GrantAck confirms that the requester installed permission and completed its pending access. The fabric retains its transaction until this acknowledgment, so a second ownership transfer cannot overtake installation.

S evictions are silent because the baseline broadcasts probes and maintains no sharer directory. Dirty evictions use PutM and are acknowledged. There is no direct untracked access to memory by a private cache.

### 4.3 Storage interface

ReadLine(line_address, transaction_id) returns LineData. WritebackLine(line_address, full_line_data, transaction_id) returns WriteAck. Writebacks allocate in shared caches; on a miss, a full-line writeback does not fetch old data.

Each shared level returns a write acknowledgment only after it has safely retained the line in its array or reserved buffer. It need not flush to memory before acknowledging. ReadLine must observe earlier accepted writebacks to the same line; forwarding or stalling is required.

### 4.4 Flow control

Ports use valid/ready semantics. Acceptance occurs once when both are asserted on a clock boundary. Senders hold payload stable while stalled; receivers cannot accept beyond reserved capacity. Messages are never dropped.

Requests, responses, probes and probe replies use separate bounded channels. A controller must service probes even while a CPU miss is pending. Response and probe completion resources are reserved before launching a transaction. Unbounded software queues must not conceal RTL resource requirements.


## 5. MSI behavior and ordering

### 5.1 Stable private-cache actions

| Local event | I | S | M |
| --- | --- | --- | --- |
| Load | GetS, install S, return data | Return data | Return data |
| Store | GetM, install M, apply bytes | Upgrade, wait for invalidations, enter M, apply bytes | Apply bytes locally |
| Eviction | Nothing | Discard | PutM and await safe handoff |
| ProbeRead | Ack absent | Ack shared | Supply data and downgrade to S |
| ProbeInvalidate | Ack absent | Invalidate and ack | Supply data, invalidate and ack |

MSI always grants S on a read miss, even when there are no other copies. There is no E state.

### 5.2 Fabric transactions

For GetS, probe all other agents. If an M owner supplies data, write that current line into the shared storage hierarchy and await WriteAck before granting S. Otherwise fetch through the shared hierarchy. Downgrading M to S without preserving current data below the private caches is forbidden.

For GetM, invalidate all other agents and await every acknowledgment. Use M-owner data if supplied; otherwise read the shared hierarchy. Grant M only after data and all invalidation acknowledgments are available. Shared storage may remain stale while the new owner is M.

For Upgrade, retain the requester's S data and invalidate other agents. If the requester loses its S copy before its request wins arbitration, convert the operation to GetM. Never grant M based on an invalidated saved copy.

For PutM, retain the latest data in the private line or eviction buffer until ownership of that data has safely transferred. Write the line through the storage port and return PutAck after WriteAck. A line address in an eviction buffer remains snoop-visible.

Queued private requests are revalidated at arbitration. If a probe consumes an eviction buffer and transfers its data, cancel the queued PutM before it can issue a stale writeback. Transaction IDs prevent delayed acknowledgments from completing a reused slot.

### 5.3 Transient state requirements

Controller implementation must explicitly represent waiting for shared data, waiting for exclusive permission, upgrade pending, dirty eviction pending and fill installation. Stable MSI states alone are insufficient.

Probes take priority over CPU operations on the same line at a cycle boundary. A pending, ungranted store has no architectural effect. CPU operations cannot read uninstalled fill data or modify a line whose ownership is being revoked. A pending request that loses permission retries internally without generating a second CPU completion.

The single-active fabric transaction simplifies races but does not remove races between local hits, queued upgrades, evictions and probes. Directed tests must cover each.

### 5.4 Architectural ordering

Baseline clients issue in program order with one outstanding operation and no store buffer. Loads linearize when their data is sampled; stores linearize when bytes are committed with M permission. Probe arbitration precedes local CPU commits in the cycle.

The simulator assigns an observation ordinal to same-cycle commits using stable component ID order. The independent reference memory consumes this total order, checks every load, then applies committed stores. This supplies an executable sequential-consistency contract for the baseline; coherence alone is not treated as a memory-ordering proof.

Traffic barriers release only when all named clients arrive and their previous requests complete. Barriers are harness controls, not an implemented ISA instruction.


## 6. Inclusion, replacement and data preservation

Shared arrays are non-inclusive/non-exclusive: a private line can exist without a lower-level copy, and duplicate clean copies are permitted. While M exists, only that private owner or its snoop-visible eviction buffer is authoritative.

A shared dirty eviction writes its retained data downstream before reusing the victim storage. It may contain an older snapshot while a private M owner exists; this is safe only because all private miss traffic passes through the fabric and probes resolve ownership before any lower-level response is used.

Once no private M owner exists, the newest value must be retained by the shared hierarchy, backing memory or an explicitly tracked in-flight buffer. Read-after-write forwarding/stalling enforces this across each shared interface.

Replacement uses invalid ways first, then exact LRU. Completed demand accesses and fills update recency; probes do not. Writeback allocation/update makes the written shared line MRU. A reserved victim is not available to a second request.

A flush operation used at experiment termination recalls private M lines, drains dirty shared levels from top to bottom, and waits for memory acknowledgments. After flush, physical memory must equal the reference memory. Ordinary store completion does not imply this equality.


## Parameter and access contract

CPU count, address width, data width, common line size, cache capacity and associativity are configuration parameters. Capacity must be divisible by line_bytes × ways, with a power-of-two set count. All agents in a coherence domain use the same line size.

Addresses are physical and byte-addressed. Supported accesses are naturally aligned 1-, 2-, 4- or 8-byte loads/stores, bounded by the CPU data width and contained within one line. Data is little-endian. Unsupported accesses must be rejected before execution; RTL error signaling will be specified in the implementation document.

The memory port supplies full-line reads and acknowledged full-line writes. A backing-memory implementation may change latency without changing the architectural contract.

## Reset, completion and correctness contract

Initial reset invalidates all cache tags and clears outstanding transaction state. The test environment initializes backing data before releasing clients. Runtime reset with in-flight traffic is not supported in this revision.

A store completion establishes coherent visibility, not persistence in memory. A load observes the latest preceding committed bytes in an ordering consistent with the per-client order and coherence ownership. With the baseline single-outstanding clients and no store buffer, the target is sequential consistency.

Each accepted CPU request completes once. Every ownership grant waits for the required probe responses. The most recent committed line is always held by an owner, storage node, memory or tracked transfer buffer. An M owner excludes other usable private copies; valid S copies agree. All queues are bounded, and probe servicing remains possible during pending misses.

Flush is a maintenance operation initiated only after new CPU issue stops and outstanding CPU operations drain. It recalls dirty private data, drains shared levels top-to-bottom and completes after downstream acknowledgments. No CPU request may race this baseline flush.

## Architecture acceptance criteria

- The same shared-cache controller composes into zero, one, two and three shared levels.
- Directed tests exercise all stable MSI transitions and transient races described above.
- Randomized sharing and backpressure preserve data and exactly-once completion.
- A smaller intermediate cache works without assuming inclusion.
- After quiescent flush, memory matches all committed stores.
- Safety and progress are evaluated separately; progress requires fair arbitration and eventual memory responses.

Extensions that change coherence domains, ordering or supported topology require an architectural revision, not just a new performance configuration.
