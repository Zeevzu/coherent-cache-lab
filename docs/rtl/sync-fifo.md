# Parameterized synchronous FIFO

Coherent Cache Lab · RTL block specification · v0.1 · Draft for implementation

## 1. Assignment

Implement `rtl/common/sync_fifo.sv` in synthesizable SystemVerilog. The FIFO stores opaque words in arrival order. A word can carry a cache request, response or writeback record. The caller packs and unpacks the fields. Choose the storage and control implementation.

The block has one clock, one producer and one consumer. It can accept one word and deliver one word on the same rising edge. It has no combinational bypass from the input data to the output.

## 2. Interface

Use module name `sync_fifo`. Both parameters are integer constants fixed at elaboration. Reject values below one with a diagnostic.

| Parameter | Default | Meaning |
|---|---:|---|
| `DATA_WIDTH` | 32 | Bits in one word |
| `DEPTH` | 4 | Exact number of words that fit, including the output word |

All ports are unsigned. A width of one denotes a scalar handshake or clock signal. Data ports use packed vectors `[DATA_WIDTH-1:0]`.

| Port | Direction | Bits | Meaning |
|---|---|---:|---|
| `clk_i` | Input | 1 | Rising-edge clock |
| `rst_ni` | Input | 1 | Active-low synchronous reset |
| `in_valid_i` | Input | 1 | Producer offers a word |
| `in_ready_o` | Output | 1 | FIFO can accept that word at this edge |
| `in_data_i` | Input | DATA_WIDTH | Offered word |
| `out_valid_o` | Output | 1 | FIFO presents a stored word |
| `out_ready_i` | Input | 1 | Consumer can accept a word at this edge |
| `out_data_o` | Output | DATA_WIDTH | Oldest stored word when valid |

## 3. Required behavior

**FIFO-01 · Sampling and reset.** Sample inputs on each rising edge. Apply reset for at least one edge before use. At any edge with `rst_ni = 0`, discard the queue and count neither transfer. Drive both handshake outputs low while reset is asserted. The first active cycle starts empty. Payload storage may retain arbitrary bits while empty.

**FIFO-02 · Flow control.** In an active cycle, let `count` denote the number of words stored before the edge. The following equations specify observable behavior. They leave the internal representation of occupancy open.

```text
out_valid_o = (count > 0)
pop         = out_valid_o && out_ready_i
in_ready_o  = (count < DEPTH) || pop
push        = in_valid_i && in_ready_o
```

The producer must offer data independently of ready and hold valid and data until acceptance or reset. The consumer may change ready every cycle. The FIFO may propagate output ready to input ready combinationally when full. Integration must avoid a combinational loop.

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

## 4. Cycle example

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

## 5. Acceptance checks

Submit the module and a self-checking simulation with a reproducible run command. Compare against a queue of accepted words. At every active edge, check ready and valid against pre-edge occupancy, check the head whenever valid, then remove and append in that order. Clear the reference queue on reset.

| Check | Stimulus | Pass condition |
|---|---|---|
| F1 | Reset while full with both sides requesting transfer | Neither side transfers. Old words never reappear. |
| F2 | Empty queue, producer and consumer both active | Only a push occurs on the first edge. |
| F3 | Fill, stall for three cycles, then drain | Head stays stable and accepted data drains in order. |
| F4 | Start full and drive both sides for 2 × DEPTH + 3 edges | Every edge transfers both ways. Count stays full, including at depth one. |
| F5 | Random stalls and repeated wraparound, then drain | Every accepted word is delivered exactly once unless discarded by reset. |

Run F1–F5 at least at (DATA_WIDTH, DEPTH) = (1, 1), (8, 3) and (32, 4). Check that zero width and zero depth each produce a diagnostic.
