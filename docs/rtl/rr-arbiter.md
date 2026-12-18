# Round-robin arbiter

Coherent Cache Lab · RTL block specification · v0.3 · Implementation and verification contract

## 1. Assignment

Implement `rtl/common/rr_arbiter.sv` in synthesizable SystemVerilog. Select one of several equal-priority sources offering work to one consumer. A typical use is choosing a CPU queue within a single traffic class. Each successful handshake accepts one complete request for dispatch. The surrounding logic handles payload multiplexing, traffic-class weights and multi-cycle bus ownership.

Choose the internal priority and selection logic. The interface exposes a one-hot selection so the same signal can drive a payload mux and identify which source may advance.

Put the self-checking testbench in `tests/rtl/rr_arbiter/tb_rr_arbiter.sv` and the run command in that directory's `README.md`. See the [RTL implementation guide](README.md) for branch setup and submission.

Follow the [SystemVerilog RTL coding guidelines](coding-style.md) for naming, reset, parameter widths and review checks.

## 2. Interface

![Arbiter with a request vector, one-hot grant, consumer handshake and arbitration state](figures/arbiter-ports.svg)

Arrows show port direction. Blue signals enter the module and green signals leave it. N is the number of sources. The grant selects a source even while the consumer stalls. The external payload mux uses this same selection. The internal boxes group related functions. Implementers may combine or partition them freely.

Use module name `rr_arbiter`. Signed integer parameter `NUM_REQ` defaults to 4. Support every positive value, including 1 and non-powers of two. Reject values below one at elaboration or with a fatal diagnostic at time zero, before any traffic. Vectors are unsigned and packed as `[NUM_REQ-1:0]`. Bit 0 corresponds to source 0.

| Port | Direction | Bits | Meaning |
|---|---|---:|---|
| `clk_i` | Input | 1 | Rising-edge clock |
| `rst_ni` | Input | 1 | Active-low reset, synchronous state clear |
| `req_i` | Input | NUM_REQ | Each asserted bit offers one eligible request |
| `ready_i` | Input | 1 | Consumer can accept the selected request |
| `grant_o` | Output | NUM_REQ | One-hot selected source, or zero when idle |
| `valid_o` | Output | 1 | A selection is present |

**Source contract.** Sources must present eligible work independently of ready and grant. Once asserted, the source must hold its request and associated payload until its own acceptance or reset, including while another source wins. After acceptance it may keep the bit high to offer the next request. Eligibility checks that could withdraw an offer must finish before presentation or be backed by a reservation.

**Consumer contract.** The consumer may stall for any number of cycles. In an active cycle, the transfer and individual source acceptance conditions are

```text
transfer  = valid_o && ready_i
accept[i] = grant_o[i] && ready_i
```

Only the accepted source may remove its offered item. For a bank of per-source FIFOs, connect each FIFO's output valid to its request bit and drive its output ready with `accept[i]`. A grant alone leaves the FIFO head in place.

## 3. Required behavior

**RR-01 · Reset.** Apply reset for at least one rising edge before use. Drive both outputs to zero while reset is asserted. A reset edge cancels any held selection, suppresses transfers and restores source 0 to first priority. State clears only on a rising edge. Reset low masks both outputs combinationally. Deassertion removes the mask and enables same-cycle selection, including acceptance at the first released edge. Any request high on that edge represents a fresh offer.

**RR-02 · Selection.** When no stalled selection is pending, examine the current requests in cyclic order starting at the first-priority source. Visit increasing indices and wrap from NUM_REQ − 1 to 0. Select the first asserted bit in that order in the same cycle, independently of ready. If no source requests service, drive both outputs to zero and preserve priority.

**RR-03 · Mutual exclusion.** At most one grant bit may be high. Every granted bit must correspond to an asserted request. `valid_o` equals the reduction OR of `grant_o`. In an active cycle with any request present, valid must be high.

**RR-04 · Backpressure.** If valid is high and ready is low at a rising edge, retain exactly that selection through every subsequent stalled edge and the eventual acceptance edge, unless reset intervenes. Newly arriving requests cannot displace the selected source. The priority for the next arbitration stays unchanged during a stall.

**RR-05 · Rotation.** On acceptance of source i, start the following cycle's search at (i + 1) modulo NUM_REQ. Rotate relative to the winner even if the search skipped idle sources. Consecutive active cycles may each accept one request. A lone requester may win repeatedly.

**RR-06 · Fairness.** Starting at any active sampling edge where a source asserts a request and keeps it asserted until acceptance, at most NUM_REQ − 1 other transfers may precede its acceptance, provided reset stays inactive. Eventual service requires the consumer to keep providing acceptance opportunities. Count successful transfers for this bound. An arbitrary stall can add arbitrarily many clock cycles.

**RR-07 · Environment.** Inputs are synchronous to `clk_i`. Both reset transitions must meet setup and hold. Each reset assertion spans at least one rising edge. During active cycles, request bits and ready must be known. Each source must retain any unaccepted request, including an unselected request. Ready may vary independently every cycle. Integrators must avoid a combinational path from the grant back to the requests.

A withdrawal before acceptance, a change to a pending payload or an unknown active control input violates the interface. The testbench must flag the violation at the first offending edge and suspend functional checking until reset. A selected source cannot cancel by dropping its request. The arbiter has no payload ports, so payload stability is checked at integration. Recovery from invalid inputs is outside the block contract.

## 4. Timing examples

Read each dashed line at the numbered rising edge. Signal levels represent the values sampled at that edge. Transitions between samples are illustrative. The tables give the resulting state after each edge. The accepted ID is the index of the granted source when valid and ready are both high. Amber highlights a stall, green highlights its release or a simultaneous transfer, and purple marks reset.

![Source 2 retains the grant through a stall, followed by consecutive transfers and a gap in requests](figures/arbiter-flow.svg)

For three sources, the leftmost vector bit is source 2. Each row shows signals immediately before a rising edge. Priority is the starting index for a fresh search. A held grant takes precedence.

| Edge | Priority | req_i | ready_i | grant_o | valid_o | Accepted source | Next priority |
|---:|---:|---|---:|---|---:|---|---:|
| 1 | 0 | 000 | 1 | 000 | 0 | — | 0 |
| 2 | 0 | 100 | 0 | 100 | 1 | — | 0 |
| 3 | 0 | 101 | 0 | 100 | 1 | — | 0 |
| 4 | 0 | 111 | 1 | 100 | 1 | 2 | 0 |
| 5 | 0 | 011 | 1 | 001 | 1 | 0 | 1 |
| 6 | 1 | 011 | 1 | 010 | 1 | 1 | 2 |
| 7 | 2 | 001 | 1 | 001 | 1 | 0 | 1 |
| 8 | 1 | 000 | 1 | 000 | 0 | — | 1 |
| 9 | 1 | 111 | 1 | 010 | 1 | 1 | 2 |

At edge 3, source 0 arrives during a stall. Source 2 retains its grant through acceptance at edge 4, then drops its request. Sources 0 and 1 remain pending at edge 5. Edge 7 skips idle source 2 and wraps to 0. The idle cycle at edge 8 preserves source 1's priority.

### 4.1 Reset, a late arrival and a held grant

![A held grant survives a late arrival, reset cancels the next stall and source 0 wins on release](figures/arbiter-reset.svg)

Each column shows values sampled immediately before one rising edge for NUM_REQ = 3. Source 1 first requests at edge 3, when the consumer accepts the held source 2. At edge 5 reset interrupts a stall. Edge 7 resets priority immediately after a successful transfer.

| Signal or event | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| `rst_ni` | 0 | 1 | 1 | 1 | 0 | 1 | 0 | 1 |
| `req_i` | 111 | 100 | 110 | 010 | 111 | 111 | 111 | 111 |
| `ready_i` | 1 | 0 | 1 | 0 | 1 | 1 | 1 | 1 |
| `grant_o` | 000 | 100 | 100 | 010 | 000 | 001 | 000 | 001 |
| `valid_o` | 0 | 1 | 1 | 1 | 0 | 1 | 0 | 1 |
| Accepted source | — | — | 2 | — | — | 0 | — | 0 |
| Next priority | 0 | 0 | 0 | 0 | 0 | 1 | 0 | 1 |

### 4.2 Boundary cases

| Pre-edge condition | Required result |
|---|---|
| No pending selection and no requests | Both outputs zero for either ready value. Preserve priority. |
| Fresh search with several requests | All requests present at the sampling edge compete in cyclic order, including new arrivals. |
| Held grant and a new higher-priority arrival | Retain the held grant even on the edge where ready returns. The new arrival waits. |
| Winner keeps its bit asserted after acceptance | Its next offer competes immediately, starting the search after the previous winner. |
| Last source wins after skipping a gap | Restart the next search at index zero. |
| NUM_REQ = 1 | On active cycles grant and valid follow the sole request. Each ready edge with a request accepts one item. |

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
| R7 | For every starting priority and request mask, exercise both ready values with no held grant. | Compare the exact winner with the first requesting source in cyclic order. Check the empty mask too. |
| R8 | Introduce a new contender on the acceptance edge with and without a held grant. | Apply the two arrival rules in §4.2. |
| R9 | Apply single-edge and multi-edge reset, including directly after accepting source 0. | Both outputs stay zero in reset. All sources requesting on release yield source 0. |
| R10 | Deliberately withdraw a held winner and, separately, an unselected pending request. | The source monitor detects each violation. Reset before continuing. |

Run applicable checks at NUM_REQ = 1, 2, 3, 4 and 5. Run the three-source examples at size 3. Exclude multi-source scenarios for size 1. In separate negative runs check that 0 and −1 each produce a diagnostic.

For R7, start from reset and accept only the predecessor of the desired priority, wrapping 0's predecessor to the last source. Present the target mask on the next cycle. Reset between trials so pending offers never need to be withdrawn. This exercises all NUM_REQ × 2^NUM_REQ × 2 fresh-search combinations for each tested size.

## 6. Formal verification contract

Assume an initial reset edge and the legal source behavior of RR-07. Leave ready unconstrained for safety. Check the source assumptions as assertions at integration. A reference monitor tracks the last accepted index and any stalled winner using expected outcomes. It starts a fresh search at 0 after reset and otherwise immediately after the last accepted index. Reset cancels pending obligations and clears all wait counts.

| ID | Property to prove for all legal input sequences |
|---|---|
| RP1 | During reset the grant mask and valid are zero. The first active search starts at 0. |
| RP2 | Each active grant is one-hot or zero and a subset of requests. Valid equals both the OR of requests and the OR of grants. |
| RP3 | During a fresh search, the winner has the smallest cyclic distance from the starting priority among current requesters. This holds for either ready value. |
| RP4 | A stalled grant remains identical and valid at the following edge, including the acceptance edge, unless reset intervenes. |
| RP5 | A transfer advances priority to the accepted source's successor. Idle and stalled cycles preserve priority. Check against the next fresh decision even after a long idle period. |
| RP6 | For every pending source, at most NUM_REQ − 1 other acceptances occur before its own acceptance or reset. |

For RP6, start counting on the first edge of each offer, including another source's transfer on that edge. Clear the count on own acceptance or reset. A continuously high bit after acceptance starts a new offer next cycle. Fail on the NUM_REQ-th competing acceptance before counter wrap. Stalled cycles add zero. Eventual service additionally assumes continued reset release and recurring ready opportunities. Cover contention and the maximum legal wait to guard against vacuous proofs.

## 7. Functional coverage and closure

- **RC1** Cross fresh priority, full request mask and ready as in R7. Count the empty mask. Verify the exact grant for each bin.
- **RC2** Cover every ordered pair of consecutive accepted sources, including self-transitions. Ignore idle and stalled edges. Clear the previous source on reset. Require NUM_REQ² pairs.
- **RC3** For each winner cover 0, 1, 2 and at least 3 stalled edges before acceptance. For multiple sources cover a new contender during a stall and on its release edge.
- **RC4** Cross source index with 0 through NUM_REQ − 1 competing acceptances before service. For size 1 only zero is reachable.
- **RC5** Cover reset from idle, from a held grant and immediately following a transfer. Cover release with no requests and with all requests asserted.

Report configurations, random seeds, check results and uncovered bins. Separate negative tests from legal traffic. Explain unreachable bins by parameter or invariant. Report each formal property as proved, bounded to a stated depth, failed or unrun. A passing simulation alone establishes simulation coverage only.
