# RTL implementation guide

Start with the FIFO, then implement the arbiter. Each assignment stands on its own. The specifications define the interfaces, waveforms and corner cases. You choose the internal logic.

Read the [SystemVerilog RTL coding guidelines](coding-style.md) before implementation. Use the review checklist there before opening a pull request.

## File locations

All paths start at the repository root. Create the directories as needed.

| Assignment | Synthesizable module | Self-checking testbench | Run instructions |
|---|---|---|---|
| [1. Synchronous FIFO](sync-fifo.md) | `rtl/common/sync_fifo.sv` | `tests/rtl/sync_fifo/tb_sync_fifo.sv` | `tests/rtl/sync_fifo/README.md` |
| [2. Round-robin arbiter](rr-arbiter.md) | `rtl/common/rr_arbiter.sv` | `tests/rtl/rr_arbiter/tb_rr_arbiter.sv` | `tests/rtl/rr_arbiter/README.md` |

Use the filename stem as the SystemVerilog module name. Put any simulation helpers next to the testbench. Keep specifications and diagrams in `docs/rtl/`. Use `build/` for generated binaries, logs and waveform dumps.

## Start a working branch

The specs live on **`feat/simple-cpp-simulator`**. Use this branch as the starting point and pull request base for both assignments. These commands use Git Bash, macOS or Linux.

```sh
git clone --branch feat/simple-cpp-simulator https://github.com/Zeevzu/coherent-cache-lab.git
cd coherent-cache-lab
git switch -c rtl/sync-fifo
mkdir -p rtl/common tests/rtl/sync_fifo
```

If you already have a clone with `origin` pointing at Zeevzu's repository, start in the repository root with a clean working tree. Run `git fetch origin`, then `git switch -c rtl/sync-fifo origin/feat/simple-cpp-simulator` and create the directories above.

## Implement and check

1. Read sections 2–4 of the selected spec before coding. Match the port names, parameter defaults and reset behavior exactly.
2. Use section 5 for the self-checking testbench. Start with the timing examples and then run the listed parameter combinations. Keep intentional input violations separate from passing traffic.
3. In the test's README, give the simulator name and version, exact compile and run commands from the repository root, and how to reproduce a failing seed. The root `make test` runs the simulator tests. Give the RTL test its own run command.
4. Report the checks run, any missed coverage and the status of the formal properties in sections 6–7. Mark unrun checks explicitly.

## Submit for review

After running the FIFO checks, review the staged changes and commit the source and tests.

```sh
git add rtl/common/sync_fifo.sv tests/rtl/sync_fifo/
git diff --cached --stat
git commit -m "Implement synchronous FIFO and self-checking tests"
```

**With collaborator access**, push the working branch using `git push -u origin HEAD`.

**With a fork**, [create a fork](https://github.com/Zeevzu/coherent-cache-lab/fork) under your account. The clone above already has the base branch. Substitute your GitHub username for `YOUR_USERNAME` and add your fork once.

```sh
git remote add fork https://github.com/YOUR_USERNAME/coherent-cache-lab.git
git push -u fork HEAD
```

Open [a pull request](https://github.com/Zeevzu/coherent-cache-lab/compare) with base repository **Zeevzu/coherent-cache-lab**, base branch **`feat/simple-cpp-simulator`** and compare branch **`rtl/sync-fifo`**. For a fork, choose **compare across forks** and select your fork as the head repository. Include the run command and results. Check the changed files before submitting.

## Start the arbiter separately

From a clean working tree, start from the latest project branch so the second review contains only arbiter changes.

```sh
git fetch origin
git switch -c rtl/rr-arbiter origin/feat/simple-cpp-simulator
mkdir -p rtl/common tests/rtl/rr_arbiter
```

After implementing and testing, stage `rtl/common/rr_arbiter.sv` and `tests/rtl/rr_arbiter/`, commit and push using the same remote as before. Open a separate pull request from `rtl/rr-arbiter` to `feat/simple-cpp-simulator`.
