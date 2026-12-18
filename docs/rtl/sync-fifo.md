# Parameterized synchronous FIFO

Coherent Cache Lab · RTL block specification · v0.3 · Implementation and verification contract

## 1. Assignment

Implement `rtl/common/sync_fifo.sv` in synthesizable SystemVerilog. The FIFO stores opaque words in arrival order. A word can carry a cache request, response or writeback record. The caller packs and unpacks the fields. Choose the storage and control implementation.

The block has one clock, one producer and one consumer. It can accept one word and deliver one word on the same rising edge. It has no combinational bypass from the input data to the output.

Put the self-checking testbench in `tests/rtl/sync_fifo/tb_sync_fifo.sv` and the run command in that directory's `README.md`. See the [RTL implementation guide](README.md) for branch setup and submission.

Follow the [SystemVerilog RTL coding guidelines](coding-style.md) for naming, reset, parameter widths and review checks.

## 2. Interface

![FIFO with producer and consumer handshakes, word storage and queue control](figures/fifo-ports.svg)

Arrows show port direction. Blue signals enter the module and green signals leave it. W is the number of bits per word. The producer sees input ready and the consumer sees output valid. The internal boxes group related functions. Implementers may combine or partition them freely.

Use module name `sync_fifo`. Declare both parameters as signed integers fixed at elaboration. Reject values below one at elaboration or with a fatal diagnostic at time zero, before any traffic.

| Parameter | Default | Meaning |
|---|---:|---|
| `DATA_WIDTH` | 32 | Bits in one word |
| `DEPTH` | 4 | Exact number of words that fit, including the output word |

All ports are unsigned. A width of one denotes a scalar handshake or clock signal. Data ports use packed vectors `[DATA_WIDTH-1:0]`.

| Port | Direction | Bits | Meaning |
|---|---|---:|---|
| `clk_i` | Input | 1 | Rising-edge clock |
| `rst_ni` | Input | 1 | Active-low reset, synchronous state clear |
| `in_valid_i` | Input | 1 | Producer offers a word |
| `in_ready_o` | Output | 1 | FIFO can accept that word at this edge |
| `in_data_i` | Input | DATA_WIDTH | Offered word |
| `out_valid_o` | Output | 1 | FIFO presents a stored word |
| `out_ready_i` | Input | 1 | Consumer can accept a word at this edge |
| `out_data_o` | Output | DATA_WIDTH | Oldest stored word when valid |

## 3. Required behavior

**FIFO-01 · Sampling and reset.** Sample inputs on each rising edge. Apply reset for at least one edge before use. At any edge with `rst_ni = 0`, discard the queue and count neither transfer. Drive both handshake outputs low while reset is asserted. The first active cycle starts empty. State clears only at a rising edge. The low level of reset masks both handshake outputs combinationally. Deassertion removes the mask without an extra idle cycle. Whenever `out_valid_o = 0`, `out_data_o` is unspecified and consumers must ignore it.

**FIFO-02 · Flow control.** In an active cycle, let `count` denote the number of words stored before the edge. The following equations specify observable behavior. They leave the internal representation of occupancy open.

```text
out_valid_o = (count > 0)
pop         = out_valid_o && out_ready_i
in_ready_o  = (count < DEPTH) || pop
push        = in_valid_i && in_ready_o
```

The producer must offer data independently of ready and hold valid and data until acceptance or reset. The consumer may change ready every cycle. The full-queue rule creates a path that propagates output ready to input ready combinationally when full. Integration must avoid a combinational loop.

**FIFO-03 · State transitions.** Deliver the pre-edge head on a pop. Append the offered word on a push. The updated queue is visible in the following cycle.

| Push | Pop | Queue after edge | Next count |
|---:|---:|---|---|
| 0 | 0 | Same sequence | count |
| 1 | 0 | Append input | count + 1 |
| 0 | 1 | Remove head | count − 1 |
| 1 | 1 | Remove old head, then append input | count |

**FIFO-04 · Empty and stalled output.** An empty FIFO accepts an offered word even if the consumer is stalled. The earliest possible pop of this word is the following rising edge. While `out_valid_o && !out_ready_i`, keep valid and the head data stable through the next sampling edge unless reset intervenes. Additional pushes may fill available space.

**FIFO-05 · Full and depth one.** When full, allow a push exactly when a pop occurs. With depth one and simultaneous transfers, deliver the old word and present the new word in the next cycle. The implementation must preserve this behavior for a read and write to the same storage location.

**FIFO-06 · Capacity and order.** Support every positive depth, including non-powers of two. Occupancy must stay within zero and DEPTH inclusive. Between resets, the sequence of popped words must always equal the corresponding prefix of the accepted sequence. Every accepted word remains queued until popped or reset.

**FIFO-07 · Environment.** All inputs are synchronous to `clk_i` and must meet setup and hold, including both reset transitions. Each reset assertion must span at least one rising edge. Reset cancels any pending producer offer. A word still offered on the first released edge counts as a new offer. Reset may interrupt any block operation in verification. System integration must coordinate the discard of live transactions.

During active cycles, handshake inputs must be known and offered data must be known whenever valid. With valid low, changes on input data have no effect. Holding ready high on an empty FIFO and presenting valid to a full FIFO are legal. Dropping valid or changing a blocked word before acceptance violates the producer contract. The testbench must flag the first violation and stop checking that sequence until reset. The block has no recovery or error signaling requirement for invalid inputs.

## 4. Timing examples

Read each dashed line at the numbered rising edge. Signal levels represent the values sampled at that edge. Transitions between samples are illustrative. The tables give the resulting state after each edge. Push and pop are derived handshake events. Amber highlights a stall, green highlights its release or a simultaneous transfer, and purple marks reset.

![Two-entry FIFO accepts A and B, stalls C at edge 3, then pops A while accepting C at edge 4](figures/fifo-flow.svg)

With `DEPTH = 2`, each row shows signals immediately before one rising edge and the resulting queue, oldest word first. A dash indicates invalid data. The input and output columns show the word whenever valid is high, including during stalls.

| Edge | Input | In ready | Output | Out ready | Transfers | Queue after edge |
|---:|---|---:|---|---:|---|---|
| 1 | A | 1 | — | 1 | Push A | A |
| 2 | B | 1 | A | 0 | Push B | A, B |
| 3 | C | 0 | A | 0 | None | A, B |
| 4 | C | 1 | A | 1 | Pop A, push C | B, C |
| 5 | — | 1 | B | 1 | Pop B | C |
| 6 | — | 1 | C | 1 | Pop C | Empty |
| 7 | — | 1 | — | 1 | None | Empty |

At edge 3 the producer must keep C pending. At edge 4 the consumer receives A while the FIFO accepts C without a bubble.

### 4.1 Reset and replacement at depth one

![Depth-one FIFO replaces A with B at edge 4, clears on reset and accepts D at edge 6](figures/fifo-reset.svg)

Each column represents the values sampled immediately before a rising edge. A dash denotes an ignored payload. From edge 3 to 4, B remains offered. At edge 5 reset overrides a possible simultaneous pop and push. At edge 6 the producer can immediately present a new word.

| Signal or event | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|
| `rst_ni` | 0 | 1 | 1 | 1 | 0 | 1 | 1 |
| `in_valid_i` | 1 | 1 | 1 | 1 | 1 | 1 | 0 |
| `in_data_i` | — | A | B | B | C | D | — |
| `in_ready_o` | 0 | 1 | 0 | 1 | 0 | 1 | 1 |
| `out_valid_o` | 0 | 0 | 1 | 1 | 0 | 0 | 1 |
| `out_data_o` | — | — | A | A | — | — | D |
| `out_ready_i` | 1 | 1 | 0 | 1 | 1 | 1 | 1 |
| Push | 0 | 1 | 0 | 1 | 0 | 1 | 0 |
| Pop | 0 | 0 | 0 | 1 | 0 | 0 | 1 |
| Stored after edge | Empty | A | A | B | Empty | D | Empty |

### 4.2 Boundary cases

| Pre-edge condition | Required result on an active edge |
|---|---|
| Empty, ready high, input invalid | Neither transfer. Occupancy stays zero. |
| Empty, valid high, either ready value | Accept once. First output becomes valid in the following cycle. |
| One word, valid and ready high | Deliver the old head. The new word becomes the next head at every depth. |
| Partially full, output blocked | Accept if offered. Keep the head stable even as the queue fills. |
| Full, ready low | Hold the entire sequence. Keep input ready low. |
| Full, ready high, input invalid | Deliver one word and expose one free slot. |
| Full, valid and ready high | Deliver the old head and append the new word. Occupancy stays full. |

## 5. Acceptance checks

Submit the module and a self-checking simulation with a reproducible run command. Compare against a queue of accepted words. At every active edge, check ready and valid against pre-edge occupancy, check the head whenever valid, then remove and append in that order. Clear the reference queue on reset.

| Check | Stimulus | Pass condition |
|---|---|---|
| F1 | Reset while full with both sides requesting transfer | Neither side transfers. Old words never reappear. |
| F2 | Empty queue, producer and consumer both active | Only a push occurs on the first edge. |
| F3 | Fill, stall for three cycles, then drain | Head stays stable and accepted data drains in order. |
| F4 | Start full and drive both sides for 2 × DEPTH + 3 edges | Every edge transfers both ways. Count stays full, including at depth one. |
| F5 | Random stalls and repeated wraparound, then drain | Every accepted word is delivered exactly once unless discarded by reset. |
| F6 | At every occupancy from 1 through DEPTH, offer and consume on the same edge | Old head transfers, count stays constant and the new tail drains last. |
| F7 | Drive at least three full rotations of distinct sequence numbers modulo the data width. Stall at the last and first positions of each rotation. | No skipped, repeated or reordered transfer at a wrap boundary. |
| F8 | Apply one-edge and multi-edge resets during a stall, while empty and during full replacement. Offer data on release. | Check both masked outputs during reset and immediate acceptance into an empty FIFO on release. |
| F9 | Toggle invalid input data. Separately withdraw a stalled offer or change its data. | Invalid data has no effect. Each deliberate violation trips the producer monitor. |

Run F1–F9 at (DATA_WIDTH, DEPTH) = (1, 1), (8, 2), (8, 3), (32, 4) and (17, 5). In separate negative runs set each parameter individually to 0 and −1. Record the expected diagnostics. Use repeated values as well as distinct words. Count transfers by edge even when adjacent payloads match.

## 6. Formal verification contract

Assume the reset and legal producer behavior in FIFO-01, FIFO-02 and FIFO-07. Leave consumer ready unconstrained for all safety checks. A verification-only sequence Q begins empty after reset. Compute expected transfers from Q and the inputs, independently of DUT outputs. Sample before updating Q. Check reset masking even on reset edges. Cancel outstanding temporal obligations on reset.

| ID | Property to prove for all legal input sequences |
|---|---|
| FP1 | Ready and valid equal the FIFO-02 equations every active cycle. After a reset edge Q is empty. |
| FP2 | Occupancy equals accepted pushes minus pops since reset and stays within [0, DEPTH]. A pop requires a pre-existing word. A push at capacity requires a simultaneous pop. |
| FP3 | Whenever Q is nonempty, output data equals its first word. Update Q by removing before appending, including at depth one. |
| FP4 | An active stalled output implies valid and identical data at the next active edge unless reset interrupted the stall. |
| FP5 | For any chosen push, let k be the number of older words remaining after that edge's pop. Its word must emerge on subsequent pop number k + 1, unless reset intervenes. Track the occurrence by position so equal payloads remain distinguishable in the reference. |

FP5 bounds the number of pops. Eventual delivery additionally assumes continued reset release and recurring consumer readiness while data is pending. Check reachability of full occupancy and simultaneous transfers before interpreting proof results.

## 7. Functional coverage and closure

Sample once per edge. Use pre-edge reference occupancy for all crosses.

- **FC1** Cross every occupancy 0…DEPTH with both input-valid values and both consumer-ready values. Require all 4 × (DEPTH + 1) active bins.
- **FC2** Cover stall lengths of 1, 2 and at least 3 edges followed by acceptance. Exercise stalls that reach full and stalls that start full.
- **FC3** Track accepted pushes and pops modulo DEPTH from reset. Cover each counter wrapping alone and both wrapping together during full replacement. At depth one every corresponding transfer wraps.
- **FC4** Cross reset entry with empty, partially full and full occupancy. Cover reset interrupting a stalled output and a blocked input. Exclude partial occupancy at depth one.

Report configurations, random seeds, check results and uncovered bins. Separate expected negative tests from legal traffic. Explain unreachable bins by parameter or invariant. Report each formal property as proved, bounded to a stated depth, failed or unrun. A passing simulation alone establishes simulation coverage only.
