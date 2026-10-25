# Coherent Cache Lab
# Hardware Architecture Specification

Version 0.2 — Draft for review  
Date: 2026-10-25

## Contents

1. Introduction and conformance
2. System architecture
3. Address and data model
4. Permissions and coherence
5. Interface channels and fields
6. Transport and transaction ordering
7. Operations
8. Memory consistency
9. Maintenance, initialization and errors
10. Hierarchy composition
11. Progress requirements
12. Conformance checklist
13. References and document boundaries

## 1. Introduction and conformance

This specification defines the observable behavior of a coherent, multi-client cache subsystem. It specifies the values returned to clients, permissions required to access cached data, messages exchanged between agents, and conditions under which operations complete.

**Shall** denotes a mandatory requirement. **May** denotes permitted behavior. **Implementation-defined** denotes a choice that shall be documented for a particular implementation. Examples and explanatory notes are informative.

An implementation conforms to the **CCL-MSI baseline profile** when it satisfies every mandatory rule in this document. Compliance does not imply compatibility with AXI, ACE, CHI or TileLink. The messages below form a project-specific protocol.

The baseline provides physical-address loads and stores, private MSI cache agents, one coherence domain, and a composable downstream storage hierarchy. Atomics, instruction-cache synchronization, virtual addressing, device memory, noncoherent DMA, runtime reset, error recovery and hierarchical coherence domains are not supported.

Cache capacity, associativity, hierarchy depth, replacement policy, pipeline depth, queue depth and cycle latency are implementation choices. They shall not change architectural results. The first experimental implementation uses blocking clients and a serialized snoop fabric; these restrictions belong to its implementation profile, not to the definition of MSI permissions.

## 2. System architecture

### 2.1 Agent roles

| Role | Architectural responsibility |
| --- | --- |
| Client | Issues memory operations and consumes completions |
| Caching agent | Holds private data and permissions; responds to probes |
| Coherence home | Orders permission changes and resolves authoritative data |
| Storage node | Retains line data and forwards misses/writebacks downstream |
| Memory endpoint | Supplies backing data and accepts final writes |

A home is the logical authority for a line's coherence transactions. The baseline has one home implemented by a snoop fabric. It broadcasts to all other caching agents; it does not require a sharer directory.

### 2.2 Connectivity

```mermaid
flowchart TD
  C0["Client 0"] --> A0["Caching agent 0"]
  C1["Client 1"] --> A1["Caching agent 1"]
  A0 <--> H["Coherence home"]
  A1 <--> H
  H <--> S["Shared storage hierarchy"]
  S <--> M["Memory endpoint"]
```

Each private caching agent shall belong to exactly one coherence domain. Each address shall resolve to exactly one home and one backing-memory location. No private miss path may bypass the home.

A storage hierarchy may contain zero or more shared cache nodes. The baseline storage graph is acyclic, with a single downstream destination per node. Adding a shared node shall not change client-visible operation semantics.

## 3. Address and data model

### 3.1 Parameters

| Symbol | Meaning | Architectural constraint |
| --- | --- | --- |
| N | Number of clients | Positive integer |
| A | Physical address width | Positive integer |
| D | Client data width in bits | Byte multiple; supports declared access sizes |
| B | Cache-line bytes | Power of two; common within the domain |
| T | Transaction identifier width | Sufficient for all simultaneously live identifiers |

Addresses denote bytes in the range 0 through 2^A−1. Each implementation shall declare its accessible memory range. The baseline range is ordinary cacheable memory; there are no memory-mapped control registers or device regions.

line_base(a) = floor(a/B) × B.  
line_offset(a) = a mod B.

### 3.2 Access size and byte significance

A legal client access has size 1, 2, 4 or 8 bytes, does not exceed D/8 or B, is naturally aligned, and lies entirely in the accessible range and one line.

Data is little-endian. For a store of size s at a, byte i of the operand updates address a+i for 0 ≤ i < s. All other bytes shall remain unchanged. A load returns those bytes in the low 8s bits of its response; remaining data bits shall be zero. Sign extension is a client responsibility.

The baseline does not support sparse client write masks. Full-line storage writes replace all B bytes.

## 4. Permissions and coherence

### 4.1 Stable permissions

| State | Valid data | Read permitted | Write permitted | Other private copies |
| --- | --- | --- | --- | --- |
| I | No usable copy | No | No | Unconstrained |
| S | Current shared copy | Yes | No | S copies permitted |
| M | Current exclusive copy | Yes | Yes | No usable private copy permitted |

An implementation may encode or transiently represent these permissions differently. Internal state bits are not the architectural permission.

**COH-01:** At most one caching agent shall possess write permission for a line.  
**COH-02:** Write permission shall exclude read permission at other caching agents.  
**COH-03:** All simultaneously readable shared copies shall agree on every byte.  
**COH-04:** Before an owner relinquishes dirty data, another responsible agent or tracked transfer shall retain the latest bytes.  
**COH-05:** A lower-level copy shall not be treated as authoritative while a private owner may hold newer bytes.

The baseline has no exclusive-clean E state. A read acquisition grants S.

### 4.2 Permission transitions

| Event | I | S | M |
| --- | --- | --- | --- |
| Local load | Acquire S | Read | Read |
| Local store | Acquire M | Upgrade to M | Write |
| Read probe | Reply absent | Reply shared | Supply data; downgrade to S |
| Invalidate probe | Reply absent | Invalidate; acknowledge | Supply data; invalidate |
| Replacement | No action | Discard | Release dirty data |

Transitions shall obey the completion rules in Section 7. Receiving an ownership request alone does not authorize a store.

## 5. Interface channels and fields

These are logical interface fields, not RTL signal names or opcode encodings. A physical transport may serialize full-line data into beats provided it preserves these contracts.

### 5.1 Channels

| Channel | Direction | Messages |
| --- | --- | --- |
| CPU request | Client → caching agent | Load, Store |
| CPU response | Caching agent → client | LoadResult, StoreComplete |
| Acquisition | Caching agent → home | GetS, GetM, Upgrade |
| Probe | Home → caching agent | ProbeRead, ProbeInvalidate |
| Probe response | Caching agent → home | ProbeAck, ProbeData |
| Grant | Home → caching agent | GrantS, GrantM |
| Grant completion | Caching agent → home | GrantAck |
| Release | Caching agent → home | PutM |
| Release response | Home → caching agent | PutAck |
| Storage request | Upstream → downstream storage | ReadLine, WritebackLine |
| Storage response | Downstream → upstream | LineData, WriteAck |

These channels shall remain logically distinguishable even when sharing a physical link.

### 5.2 Fields

| Field | Applies to | Meaning |
| --- | --- | --- |
| client_id | CPU requests/responses | Originating client |
| request_id | CPU requests/responses | Unique live client operation |
| address, size_bytes | CPU request | Byte address and operation size |
| data | Store / LoadResult | Store operand / returned bytes |
| transaction_id | Protocol messages | Identifies the live protocol transaction |
| source, destination | Protocol messages | Routing identities |
| line_address | Line transactions and probes | B-byte-aligned address |
| data_valid | Grants and probe responses | Indicates presence of full-line payload |
| line_data | Data-bearing messages | Exactly B bytes |
| reported_state | Probe response | Absent, shared, or modified before the probe |

Responses shall retain the identifiers needed to match their initiating request. Identifiers shall not be reused until all responses and required final acknowledgments have completed. Link-local remapping is permitted only if the adapter maintains the mapping for the entire transaction lifetime.

Numeric opcode encoding, identifier widths and beat layout shall be specified in the RTL microarchitecture.

## 6. Transport and transaction ordering

**TR-01:** A transfer occurs only when the sender's valid and receiver's ready are both asserted at the sampling boundary.  
**TR-02:** Once presented, a message shall remain valid with stable payload until accepted.  
**TR-03:** A sender shall not wait for ready before asserting valid.  
**TR-04:** Acceptance shall reserve sufficient resources to retain the message or complete a safe handoff.  
**TR-05:** Each accepted client request shall produce exactly one completion.  
**TR-06:** Acceptance of a response required for progress shall not depend on acceptance of a new demand request.

No cycle latency is architecturally fixed. Client, probe and storage responses may be delayed by backpressure. A receiver shall not interpret acceptance as completion unless explicitly defined below.

The home shall establish a consistent order of conflicting permission changes for each line. It shall not grant a conflicting permission while a prior grant remains unacknowledged. Different-line operations may overlap if these rules and Section 8 remain satisfied.

A probe response acknowledges both the permission change and retention or transfer of any required data. Sending a stale acknowledgment before applying an invalidation is forbidden.

## 7. Operations

### 7.1 Load

**Initiator:** client. **Precondition:** legal address and size.  
The caching agent shall obtain readable data, acquiring S if necessary. The returned bytes shall satisfy Section 8. LoadResult completes the client operation. A cache hit shall not bypass a conflicting probe or permission revocation.

### 7.2 Store

**Initiator:** client. **Precondition:** legal address and size.  
The agent shall obtain M before modifying bytes. StoreComplete shall be emitted only after the byte update commits with write permission. Completion does not imply that backing memory has been updated.

### 7.3 GetS

**Initiator:** caching agent lacking read permission.  
The home probes other agents with ProbeRead. If a modified owner exists, its data shall be used. The home shall retain this data in downstream storage and receive WriteAck before completing the shared grant. Otherwise it obtains authoritative data through ReadLine.

GrantS carries the full line. The requester installs S, services the pending load, and returns GrantAck. The home may then retire the transaction.

### 7.4 GetM

**Initiator:** caching agent lacking a usable shared copy.  
The home sends ProbeInvalidate to all other agents. It shall collect every required acknowledgment and any modified data before granting M. If no modified data is supplied, it obtains the line from storage.

GrantM carries full-line data. The requester installs exclusive permission, commits the pending store and sends GrantAck. A lower-level snapshot may remain stale while the requester holds M.

### 7.5 Upgrade

**Initiator:** an agent with a usable S copy.  
The home invalidates all other private copies and waits for acknowledgments. GrantM may omit data only if the requester still retains its valid S copy. The requester then commits the store and acknowledges the grant.

If a conflicting probe invalidates the requester's copy before its acquisition is accepted, it shall request GetM instead. A queued request may be revalidated internally before presentation; an already presented valid message shall obey TR-02. Implementations shall prevent presenting an Upgrade that can become invalid without a defined recovery path.

### 7.6 ProbeRead and ProbeInvalidate

An absent agent returns ProbeAck reporting I. An S agent returns ProbeAck and either retains S for ProbeRead or becomes I for ProbeInvalidate. An M agent returns ProbeData containing the latest entire line and downgrades to S or I respectively.

The agent shall serialize a local access against the probe: either the local operation commits before the probe observes its data, or the probe takes effect first and the local operation rechecks permission. No store may commit in the revoked interval.

### 7.7 PutM

**Initiator:** modified owner releasing a line.  
The line shall remain probe-visible until responsibility for its latest data transfers. The home writes the full line downstream and returns PutAck after WriteAck. PutAck permits the releasing agent to discard retained data.

If a probe consumes dirty data before a queued release is presented, the release shall be canceled or revalidated so stale bytes cannot later overwrite newer data. An already presented PutM shall not be withdrawn. The home shall order its acceptance and competing probes so that ownership and data responsibility remain unambiguous; the first serialized implementation shall arbitrate these before presentation.

### 7.8 Storage operations

ReadLine returns an entire authoritative storage snapshot. WritebackLine accepts an entire line without fetching old bytes. WriteAck means the receiver has safely retained the bytes; it does not require all downstream levels to be updated.

For each line, a read ordered after an acknowledged writeback shall observe that writeback or a later writeback. A node may forward from retained data or wait; it shall not return an older array copy.

### 7.9 Illustrative ownership transfer

```mermaid
sequenceDiagram
    participant R as Requester
    participant H as Home
    participant O as Modified owner
    R->>H: GetM
    H->>O: ProbeInvalidate
    O->>H: ProbeData and invalidation acknowledgment
    Note over H: Await all other probe acknowledgments
    H->>R: GrantM with latest line
    R->>R: Commit pending store
    R->>H: GrantAck
```

The diagram is informative. It omits other agents and transport delays.

## 8. Memory consistency

The baseline client contract is sequentially consistent: there shall exist a total order of completed memory operations that preserves each client's program order and in which each load returns the most recent preceding store to each addressed byte, or its initialized value.

One outstanding operation per client and no store buffer are the initial implementation restrictions used to realize this contract. Coherence alone is not a proof of sequential consistency.

A legal aligned load/store shall be indivisible relative to overlapping accesses by other clients. Different bytes of a store shall not become visible separately.

Concurrent operations without an ordering dependency may have multiple legal outcomes. Component iteration order or simulator event ordinals are not architectural tie-breaking rules. A verification environment shall distinguish deterministic replay conventions from externally required ordering.

## 9. Maintenance, initialization and errors

### 9.1 Initialization

At initial reset, no cache shall expose valid data or live transaction state. Backing-memory initialization is an environment responsibility; the simulator's zero-filled memory is one environment choice, not a hardware reset guarantee. Traffic begins only after initialization and reset release.

### 9.2 Quiescent flush

The environment shall stop new client issue and drain accepted operations before requesting flush. Flush shall transfer all private dirty data to storage, then drain dirty shared data to memory. Completion requires all final memory write acknowledgments. On completion, backing memory shall equal the latest committed byte values. Clean copies may remain valid.

Flush does not provide an atomic operation concurrent with client traffic. Such use is outside the baseline.

### 9.3 Illegal traffic and failures

Malformed addresses, unsupported sizes, reused live identifiers and unexpected response types are protocol violations. The baseline defines no architectural recovery result for them. Verification shall detect them; a hardware integration shall prevent them. Error response encodings require a future profile revision.

Memory responses are assumed reliable. ECC, bus faults, cancellation, timeout recovery and runtime reset are outside this profile. A verification watchdog reports failure; it shall not fabricate a successful completion.

## 10. Hierarchy composition

A shared storage node shall implement the ReadLine/WritebackLine contract on its upstream side and use the same contract downstream. It shall preserve acknowledged data across replacement and backpressure. Consequently, inserting another conforming shared node changes capacity and timing but not architectural behavior.

The baseline permits non-inclusive, non-exclusive storage: shared eviction does not require private invalidation. An older storage snapshot is permitted only while a private owner retains responsibility for the newer data. Once private modified ownership ends, the latest bytes shall remain in storage, memory or a tracked transfer.

Common line size is mandatory. Line-size conversion, multiple homes and coherent private subtrees are extensions. A private subtree cannot be added as a passive storage node: a future proxy must aggregate permissions, locate newest descendant data and complete descendant recalls before acknowledging an external probe.

## 11. Progress requirements

Under fair arbitration, eventual memory response and clients that eventually accept responses, every accepted legal request shall eventually complete.

Agents shall service probes while awaiting demand completions. A home shall retain the response capacity needed by accepted transactions. A storage node shall preserve a path for victim writeback completion while waiting for a fill. New demand traffic shall not indefinitely starve completion traffic.

These requirements do not constitute a deadlock proof. Each implementation shall document its resource-dependency graph and show that its buffering, channel sharing and arbitration satisfy them. Queue depths and virtual-channel realization belong in the microarchitecture.

## 12. Conformance checklist

| Area | Required observable property |
| --- | --- |
| Data | Correct byte selection, little-endian interpretation and indivisible accesses |
| Permissions | Single writer, no conflicting readers, shared-copy agreement |
| Transactions | Matched IDs, stable stalled payloads, exactly-once completion |
| Ownership | Grants follow required acknowledgments; no lost dirty data |
| Storage | Acknowledged writebacks cannot be followed by stale reads |
| Ordering | Results admit the sequentially consistent order of Section 8 |
| Composition | Additional conforming shared levels preserve results |
| Maintenance | Quiescent flush leaves backing memory current |
| Progress | Eventual completion under declared fairness/environment assumptions |

## 13. References and document boundaries

Structural reference: [SpecLLM HAS collection](https://github.com/hkust-zhiyao/SpecLLM/tree/main/HAS), specifically [SiFive TileLink Specification 1.9.3](https://github.com/hkust-zhiyao/SpecLLM/blob/main/HAS/Bus%20%26%20Network/TileLink%20Specification.pdf), inspected at repository revision 6fd8b68cbec5cbd404ad12453252d2e840cf667f. Its organization around architecture, channels, serialization, operations and progress informed this document. This is an original project specification, not an implementation of TileLink; in particular, our stable-under-stall rule is an independent contract.

[Project requirements](project-requirements.md) retains the original project baseline. [Simulator specification](simulator-spec.md) defines software execution, workloads and measurements. [RTL microarchitecture](rtl-microarchitecture.md) remains a placeholder for the selected implementation.

Revision 0.2 separates architectural requirements from experimental restrictions: global single-transaction serialization, exact LRU, numerical geometry, cycle ordering and queue sizing are implementation-profile choices. It also clarifies that reset does not initialize backing data and that pre-presentation request revalidation cannot violate the transport contract. These clarifications supersede conflicting wording in the preserved planning baseline; they do not select a new performance configuration.
