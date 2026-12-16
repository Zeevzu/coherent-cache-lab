# Round-robin arbiter

Coherent Cache Lab · RTL block specification · v0.1 · Draft for implementation

## 1. Assignment

Implement `rtl/common/rr_arbiter.sv` in synthesizable SystemVerilog. Select one of several equal-priority sources offering work to one consumer. A typical use is choosing a CPU queue within a single traffic class. Each successful handshake accepts one complete request for dispatch. The surrounding logic handles payload multiplexing, traffic-class weights and multi-cycle bus ownership.

Choose the internal priority and selection logic. The interface exposes a one-hot selection so the same signal can drive a payload mux and identify which source may advance.

## 2. Interface

Use module name `rr_arbiter`. Integer parameter `NUM_REQ` defaults to 4. Support every positive value, including 1 and non-powers of two. Reject values below one with a diagnostic. Vectors are unsigned and packed as `[NUM_REQ-1:0]`. Bit 0 corresponds to source 0.

| Port | Direction | Bits | Meaning |
|---|---|---:|---|
| `clk_i` | Input | 1 | Rising-edge clock |
| `rst_ni` | Input | 1 | Active-low synchronous reset |
| `req_i` | Input | NUM_REQ | Each asserted bit offers one eligible request |
| `ready_i` | Input | 1 | Consumer can accept the selected request |
| `grant_o` | Output | NUM_REQ | One-hot selected source, or zero when idle |
| `valid_o` | Output | 1 | A selection is present |

**Source contract.** A source may assert a request independently of ready. Once asserted, the source must hold its request and associated payload until its own acceptance or reset, including while another source wins. After acceptance it may keep the bit high to offer the next request. Eligibility checks that could withdraw an offer must finish before presentation or be backed by a reservation.

**Consumer contract.** The consumer may stall for any number of cycles. In an active cycle, the transfer and individual source acceptance conditions are

```text
transfer  = valid_o && ready_i
accept[i] = grant_o[i] && ready_i
```

Only the accepted source may remove its offered item. For a bank of per-source FIFOs, connect each FIFO's output valid to its request bit and drive its output ready with `accept[i]`. A grant alone leaves the FIFO head in place.

## 3. Required behavior

**RR-01 · Reset.** Apply reset for at least one rising edge before use. Drive both outputs to zero while reset is asserted. A reset edge cancels any held selection, suppresses transfers and restores source 0 to first priority. Selection resumes in the first active cycle.

**RR-02 · Selection.** When no stalled selection is pending, examine the current requests in cyclic order starting at the first-priority source. Visit increasing indices and wrap from NUM_REQ − 1 to 0. Select the first asserted bit in that order in the same cycle, independently of ready. If no source requests service, drive both outputs to zero and preserve priority.

**RR-03 · Mutual exclusion.** At most one grant bit may be high. Every granted bit must correspond to an asserted request. `valid_o` equals the reduction OR of `grant_o`. In an active cycle with any request present, valid must be high.

**RR-04 · Backpressure.** If valid is high and ready is low at a rising edge, retain exactly that selection through every subsequent stalled edge and the eventual acceptance edge, unless reset intervenes. Newly arriving requests cannot displace the selected source. The priority for the next arbitration stays unchanged during a stall.

**RR-05 · Rotation.** On acceptance of source i, start the following cycle's search at (i + 1) modulo NUM_REQ. Rotate relative to the winner even if the search skipped idle sources. Consecutive active cycles may each accept one request. A lone requester may win repeatedly.

**RR-06 · Fairness.** Starting at any active sampling edge where a source asserts a request and keeps it asserted until acceptance, at most NUM_REQ − 1 other transfers may precede its acceptance, provided reset stays inactive. Eventual service requires the consumer to keep providing acceptance opportunities. Count successful transfers for this bound. An arbitrary stall can add arbitrarily many clock cycles.

## 4. Cycle example

For three sources, the leftmost vector bit is source 2. Each row shows signals immediately before a rising edge. Priority is the starting index for a fresh search. A held grant takes precedence.

| Edge | Priority | req_i | ready_i | grant_o | valid_o | Accepted source | Next priority |
|---:|---:|---|---:|---|---:|---|---:|
| 1 | 0 | 000 | 1 | 000 | 0 | — | 0 |
| 2 | 0 | 100 | 0 | 100 | 1 | — | 0 |
| 3 | 0 | 101 | 0 | 100 | 1 | — | 0 |
| 4 | 0 | 111 | 1 | 100 | 1 | 2 | 0 |
| 5 | 0 | 111 | 1 | 001 | 1 | 0 | 1 |
| 6 | 1 | 111 | 1 | 010 | 1 | 1 | 2 |
| 7 | 2 | 001 | 1 | 001 | 1 | 0 | 1 |
| 8 | 1 | 000 | 1 | 000 | 0 | — | 1 |
| 9 | 1 | 111 | 1 | 010 | 1 | 1 | 2 |

At edge 3, source 0 arrives during a stall. Source 2 retains its grant through edge 4. Edge 7 skips idle source 2 and wraps to 0. The idle cycle at edge 8 preserves source 1's priority.

## 5. Acceptance checks

Submit the module and a self-checking simulation with a reproducible run command. On every active cycle, check one-hot-or-zero grants, grant membership in the request mask, valid consistency and selection stability across stalls.

| Check | Stimulus | Pass condition |
|---|---|---|
| R1 | All request continuously with ready high | Starting after reset, accept 0 through NUM_REQ − 1 in order for at least three rounds, one per cycle. |
| R2 | Only the highest index requests continuously | Accept it on every ready cycle, including NUM_REQ = 1. |
| R3 | Stall a selected source, then add contenders | Hold the original grant until accepted. Reproduce edges 2–4 above at NUM_REQ = 3. |
| R4 | Insert idle cycles and vary the requesting subset | Preserve priority across idle periods, skip gaps and wrap at the actual source count. |
| R5 | Reset during a stalled grant, then assert all requests | Discard the old selection. Source 0 wins first. |
| R6 | Random legal request arrivals and stalls | For each continuously pending request, count other acceptances. Fail if the count reaches NUM_REQ. Drain pending work with ready high. |

Run the applicable checks at NUM_REQ = 1, 3 and 4. Use multiple contenders for R3 when available. Check that NUM_REQ = 0 produces a diagnostic.
