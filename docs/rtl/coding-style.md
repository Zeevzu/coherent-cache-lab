# SystemVerilog RTL coding guidelines

Use these conventions for synthesizable code under `rtl/`. The [FIFO](sync-fifo.md) and [round-robin arbiter](rr-arbiter.md) specifications define observable behavior. If a style preference conflicts with a block requirement, follow the requirement and flag the conflict in review.

## 1. Files and names

Use one public module per `.sv` file. Match the file stem to the module name. Put a short comment at the top describing the block, its clock domain and the relevant specification. Keep parameters and ports in the module header. Use explicit directions, types and widths, and connect instances by name.

| Item | Convention | Example |
|---|---|---|
| Module, file stem, instance | Lower snake case, prefix instances with `u_` | `sync_fifo`, `u_request_fifo` |
| Inputs and outputs | `_i` and `_o` suffixes | `req_i`, `grant_o` |
| Active-low signal | Put `n` before the direction suffix | `rst_ni` |
| Registered value and next value | `_q` and `_d` when using separate next-state logic | `count_q`, `count_d` |
| Parameters and local constants | Upper snake case | `DATA_WIDTH`, `PTR_WIDTH` |
| Types and state labels | `_t` suffix for types, upper snake case for labels | `state_t`, `WAIT_ACK` |
| Handshake events | Name the action that actually occurs | `push`, `pop`, `accept` |

Indent with two spaces and aim for 100 columns. Use one declaration or port per line, explicit `begin` and `end` around procedural branches, and named generate blocks. Comment the reason for priorities, unusual timing paths and corner cases. Avoid comments that just repeat the assignment.

## 2. Logic and state

- Give each signal one driver. Declare internal signals explicitly using `logic` for single-driver values. Use `assign` for simple combinational expressions.
- Use `always_comb` with blocking assignments (`=`) for multi-step combinational logic. Assign every result on every path. Default next-state values to their current state when holding is intentional. Assign temporaries before reading them.
- Use `always_ff @(posedge clk_i)` and nonblocking assignments (`<=`) for state in these blocks. Make reset priority explicit. Use clock enables inside the process. Keep fabric logic out of the clock path.
- Use typed enums for state machines. Give each `case` a defined default behavior and check illegal states in verification. Avoid `casex`, synthesis-only priority hints and assignments of `'x` to hide unspecified behavior.
- Keep loop bounds finite and known at elaboration for synthesized searches. Make the winning condition explicit when several entries match. Review the resulting priority chain for large parameter values.

The following fragment illustrates a one-bit pending flag. A new event takes priority over clearing the old event on the same edge. This priority is specific to the example.

```systemverilog
logic pending_q;
logic pending_d;

always_comb begin
  pending_d = pending_q;
  if (new_event_i) begin
    pending_d = 1'b1;
  end else if (consume_i) begin
    pending_d = 1'b0;
  end
end

always_ff @(posedge clk_i) begin
  if (!rst_ni) begin
    pending_q <= 1'b0;
  end else begin
    pending_q <= pending_d;
  end
end

assign pending_o = rst_ni && pending_q;
```

A simple enabled register can use a single sequential process. Separate next-state logic is useful when several events compete to update the same state.

## 3. Parameters and arithmetic

Declare the assignment parameters as `parameter int signed` so negative values remain detectable. Reject illegal configurations as required by each spec. Keep derived widths local. Use explicit packed ranges and signedness. Size constants and casts to the destination, and extend operands before arithmetic when a carry matters. Use `'0` for a context-sized clear.

```systemverilog
// DEPTH is a positive signed parameter in legal configurations.
localparam int unsigned PTR_WIDTH = (DEPTH > 1) ? $clog2(DEPTH) : 1;
localparam int unsigned COUNT_WIDTH = (DEPTH > 0) ? $clog2(DEPTH + 1) : 1;
```

An index represents 0 through DEPTH − 1. An occupancy counter must also represent DEPTH. At depth four this requires two index bits and three count bits. Keep at least one bit for a single entry or requester. Wrap explicitly at the last legal index for arbitrary sizes. With three requesters, index 2 advances to 0. Review comparisons between packed indices and signed parameter expressions for implicit extension or truncation.

## 4. Reset and handshakes

For both assignments, `rst_ni` clears state synchronously at a rising edge. Mask the specified control outputs combinationally whenever reset is low. The first released edge can transfer. Reset state that affects validity, selection or ordering. FIFO payload memory may retain old bits while invalid.

Define each transfer once from the relevant valid and ready signals. Use that event for all state changes caused by acceptance. Keep the offer stable under backpressure. Check combinational paths across module boundaries for loops.

| Review point | Required behavior |
|---|---|
| FIFO at full occupancy | A simultaneous pop permits a push. The consumer samples the old head, including at depth one. Verify any inferred RAM's read-during-write behavior. |
| FIFO when empty | A push becomes visible in the next cycle. Ignore output payload while invalid. |
| Arbiter under stall | Preserve the selected grant through the acceptance edge. The source holds its request and payload. |
| Arbiter priority | Advance after a transfer from the actual winner. Preserve priority during stalls and idle cycles. |

## 5. Verification and review

Keep delays, stimulus, file I/O, randomization and scoreboards in the testbench. Parameter diagnostics may run at elaboration or time zero. Keep verification-only assertions in a checker or a clearly isolated verification section. Sample transfers at the specified edge and compare pre-edge outputs before updating the reference model.

Before submitting a change, use the [implementation guide](README.md) and check the following.

- [ ] File, module, ports and parameters match the assignment. Every signal has one driver.
- [ ] Check for inferred latches, width or signedness mistakes, out-of-range indices, undriven signals and combinational loops. Explain any local lint waiver and its scope.
- [ ] Exercise the minimum size, a non-power-of-two size and the default configuration, plus the full matrix in the block spec.
- [ ] Check reset during a stall and the first active edge after reset. Run the published timing examples and simultaneous-event tests.
- [ ] Include reproducible commands, tool versions, seeds and results. Distinguish simulation results, lint findings, coverage gaps and formal proof status.
