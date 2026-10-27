# Coherent Cache Lab

Compact C++17 multicore MSI simulator, without third-party dependencies.

## Build and run

```sh
make
make test
./build/cachelab examples/two-level.cfg examples/sharing.trace
```

Configuration: `private SETS WAYS LATENCY` configures private caches. Each `shared SETS WAYS LATENCY` adds a shared level in upstream-to-downstream order. Remove all shared entries for direct memory. Capacity = sets × ways × line_words × 8 bytes.

Trace rows: `CLIENT EARLIEST_CYCLE R BYTE_ADDRESS` or `CLIENT EARLIEST_CYCLE W BYTE_ADDRESS VALUE`. Numbers are decimal. Accesses are aligned 64-bit words. Each client issues in trace order with one outstanding operation.

## Structure

- `src/simulator.hpp`: reusable LRU arrays, shared storage chain, MSI controller, cycle loop and independent reference memory.
- `src/main.cpp`: config/trace parser and JSON summary.
- `tests/test.cpp`: directed timing, dirty transfers, contention, overlapping hits and 8,000 seeded random operations across zero to three shared levels.

The loop completes due requests, arbitrates clients and advances one cycle. Misses and upgrades contend for one home service slot. Unrelated private hits overlap that service. Runtime checks verify permissions and data; quiescent flush checks backing memory against the reference.

## Modeling limits

This is a simplified transaction-timing prototype, not full conformance to the detailed simulator specification. Protocol state changes commit atomically at service start; responses arrive after lookup, probe and storage service delays. The pending fabric transaction locks its target line. It models aggregate contention, not individual message timing or transient coherence races.

Not implemented: bounded hardware message queues, ready/valid backpressure, link bandwidth, subword operations, barriers, warmup phases, sweep tools and full metric schema. Input queues hold workload traces, not modeled hardware queues. Functional and timing modes are not separate. Invariants run every cycle for clarity rather than maximum speed.

JSON reports operations, final response boundary, summed acceptance-to-response latency, blocked client-cycles, shared depth and separate flush service cost. Initial idle trace time is included in elapsed cycles. Flush cost is an estimate outside the cycle loop. Private miss counts include upgrades. These are prototype conventions, not the detailed specification's full metrics.

Use results for initial correctness and service-cost exploration, not a validated optimal multicore configuration or cycle-exact RTL prediction. Next: bounded message queues and delayed protocol transitions, retaining the cache arrays and test harness.

## Specifications

- [Project requirements](docs/project-requirements.md)
- [Hardware architecture](docs/architecture.md)
- [Detailed simulator specification](docs/simulator-spec.md)
- [RTL placeholder](docs/rtl-microarchitecture.md)
