# Cache Subsystem — RTL Microarchitecture

Status: PLACEHOLDER — pending simulator experiments and configuration selection.

References: [Project requirements](project-requirements.md), [Architectural specification](architecture.md), [Simulator specification](simulator-spec.md).

This document will describe the selected SystemVerilog implementation. No cache geometry, pipeline depth, SRAM organization, queue sizing or RTL timing target is frozen here. The architectural baseline remains the simulator's initial study point.

## Entry criteria

- The simulator passes functional, timing, sharing and hierarchy-depth regressions.
- A reproducible comparison identifies a preferred configuration for a stated workload mix and objective.
- A configuration-selection report records measured results, assumptions and tradeoffs.
- Architectural changes implied by the selected configuration are reviewed and reflected in the architecture document.

“Optimal” means preferred under the stated constraints and model, not universally best. Simulation does not establish achievable clock frequency, area or power; synthesis and implementation feedback may require iteration.

## Sections to complete after selection

| Section | Required content | Status |
| --- | --- | --- |
| Selected configuration | Exact parameters, configuration digest and selection-report link | TBD |
| Target and constraints | FPGA/ASIC target, clock/reset, area and timing goals | TBD |
| Module hierarchy | RTL modules, instance counts and ownership of state | TBD |
| Port specification | Signal names, widths, handshakes, tags and errors | TBD |
| Storage organization | Data/tag/state arrays, SRAM ports, byte enables and read/write behavior | TBD |
| Pipeline | Stage boundaries, lookup/refill/probe latency and hazards | TBD |
| Controller FSMs | Stable/transient state encodings and transition tables | TBD |
| Arbitration | Contention rules, fairness and probe priority | TBD |
| Queues and buffers | Depths, reservation, allocation, release and backpressure | TBD |
| Datapath | Fill assembly, byte updates, forwarding and dirty writeback | TBD |
| Reset and maintenance | Initialization, flush sequencing and unsupported reset cases | TBD |
| Timing and resources | Critical paths, resource estimates and synthesis results | TBD |
| Verification mapping | Assertions, formal assumptions, UVM coverage and scoreboard hooks | TBD |
| Model correlation | Simulator-to-RTL mapping and accepted timing differences | TBD |

## Completion gate

Replace each TBD with a concrete design decision tied to the selected configuration. Confirm architectural compatibility, finite-resource progress and verification coverage. Record any simulator-model changes required by real SRAM timing or hardware arbitration before claiming cycle agreement.
