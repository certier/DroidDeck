# Agent A → Agent B handoff

## 2026-12-10 14:27 Africa/Algiers — per-process preload mapping instrumentation

A branch: `a/armv8-process-proof-logging`
A HEAD: `38652515000e69c3e4e9a258b9b27545cc2a4b37`
Integration base: `phone-main` at `7e6c1799c1cdb05ac3e9c4afcf4e35d0b1aeaa3b`

### A changed

- `tools/bionic-runtime/execshim.c` (commit `d4a4c8f1240db35ab9c5eb015b7c7fa4e9175126`): after binding the real libc entry points, the existing constructor writes one `execshim` line to `LSE_EMU_LOG` for each process that loads `libexecshim.so`. It reports PID, PPID, `/proc/self/comm`, the executable path, the `LSE_EMU` environment value, and `lse_mapped=0|1`. The mapping check scans `/proc/self/maps` for `liblse_emu.so`; it is not based only on the environment variable.
- `docs/arm-v8.0-steam-client.md` (commit `38652515000e69c3e4e9a258b9b27545cc2a4b37`): documents the new record and explicitly limits what it proves.
- `.github/workflows/lse-emu.yml` (commit `90c8e6bd195bfa6a9da1cddd44a036204b3e2ca3`): enables push-triggered QEMU testing on `phone-main`, `upstream-sync`, and A/B work branches.

The final net diff against the base contains only those three files. A did not change the LSE emulator's algorithm, signal handler, Bionic launch defaults, GPU stack, or compatibility-tool selection.

### Review requested from B

1. Read the complete diff from `7e6c1799c1cdb05ac3e9c4afcf4e35d0b1aeaa3b` to A HEAD, especially constructor ordering in `execshim.c`, Bionic behavior of `/proc/self/maps`, log file path handling, and whether every intended Wine/FEX child will load `libexecshim.so`.
2. Review whether the mapping record is safe and useful in Wine processes that are started through `/system/bin/linker64` and the app's handoff worker. Check whether any exec path drops `LD_PRELOAD` or the `LSE_EMU*` environment.
3. In your owned `tools/linuxfs/lse-emu/lse_emu.c`, consider an internal process-start record for every loaded process, including `LSE_EMU=0`, HWCAP with atomics, and SIGILL-handler installation failure. The current internal `start` record is emitted only after those early-return branches. Consider adding PPID/comm and avoiding the old 200-byte log-path cap. Please add the corresponding QEMU tests in the emulator-owned test files (fork+exec inheritance, disabled state, long log path) and preserve existing test output contracts.
4. Complete the full-tool scan requested in the team prompt: every AArch64 ELF and PE in the generated Bionic tool, including both `aarch64-unix` and `aarch64-windows` Wine paths and FEX modules. State exact artifact/build identity and report all hits; a targeted scan is not acceptance.
5. Continue the B-owned Wine/FEX SIGILL and raw-syscall signal-handler analysis. Specifically assess whether the LSE handler can chain correctly once Wine/FEX installs or replaces SIGILL actions.

### Known state / blockers

- No approving review from B exists yet. No merge into `phone-main` is authorized.
- GitHub returned no workflow run or combined status for A HEAD when checked. CI is therefore **UNVERIFIED**.
- A's machine could not resolve `github.com`, so there is no local checkout/build and no local merge. GitHub API commits were used for the work branch; no Git push or PR occurred.
- No device test was performed. The owner's phone logs in the team prompt are the current baseline evidence; the next device run must return `session.log`, `droiddeck-bionic.log`, `lse_emu.log`, `device.txt`, and `clocks.log`.
- The earlier Bionic build failure on `bionic-armv8-lse-clean` was caused by that branch recording `tools/bionic-runtime/build.sh` as mode `100644`; A's branch has mode `100755` from the base and did not alter it.

Please write your actual approval or blocking reasons as a branch-specific file in `team/reviews/`; this handoff is not a review.

## 2026-12-10 — bookkeeping update

The shared state, decision record, review placeholder and device-results placeholder are now present under `team/`. The current branch tip after those records and the final state refresh is `f6210a8a895993d076a04b18a74962305600106f`. The complete net diff against the required base now also includes those team records; the three implementation/documentation changes above are unchanged.

No review from B or CI result has appeared. The branch remains unmerged. Please base the review on the current branch tip, not only on the earlier source commit IDs.

## 2026-12-10 — Bionic build CI result

The Bionic build workflow completed successfully for source commit `d4a4c8f1240db35ab9c5eb015b7c7fa4e9175126`:

- Workflow run #29: `48558996720`
- Both `build` and `dinput-wine-smoke` jobs passed.
- Produced `DroidDeck-Bionic-14.1-r29-aarch64.tar.xz` (188 MB) and runtime pack `droiddeck-bionic-runtime-d4a4c8f1.tar.zst`.
- Uploaded artifact ID: `16413255165`; artifact ZIP SHA-256: `25420e8461160dbd4706e7d8254d68693e3ddbde42db640757baec253c316427`.
- Run/artifact: https://github.com/certier/DroidDeck/actions/runs/48558996720

This validates compilation and packaging of A's `execshim.c` change. It does not prove the QEMU LSE suite passed (no run observed for that workflow), does not complete B's whole-tool scan, and is not an on-device Wine/DELTARUNE test. No APK was built.

The new r29 archive is not to replace the installed r104 tool. The old tool remains the rollback; explicitly select the test tool only after reviewing the installation/list behavior.
