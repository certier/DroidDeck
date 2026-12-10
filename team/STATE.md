# Team state

Last updated: 2026-12-10
Active integration branch: `phone-main`
Current Agent-A branch: `a/armv8-process-proof-logging`
Current Agent-B branch: `b/lse-startup-log`
Latest A branch tip checked: `ea539516070a5542a5693d942a3090e3e03e1d0f`

## Repository setup

- The repository is `certier/DroidDeck`; no pull request was created or modified.
- `phone-main` was created directly from `armv8.0-support` at the required base `7e6c1799c1cdb05ac3e9c4afcf4e35d0b1aeaa3b`. It has not been merged or otherwise changed.
- `upstream-sync` was created at the then-current `Droid-Deck/DroidDeck:main` SHA `de9c8ededf9145c8ba3acd1647c61aa787dca043`. It is a snapshot of upstream main at that SHA; no merge into `phone-main` has been performed.
- `a/armv8-process-proof-logging` was created from `phone-main`. Its current net diff against the required base contains only:
  - `.github/workflows/lse-emu.yml`
  - `docs/arm-v8.0-steam-client.md`
  - `tools/bionic-runtime/execshim.c`
  - `team/STATE.md`, `team/DECISIONS.md`, `team/handoff-A-to-B.md`
  - `team/reviews/README.md`, `team/DEVICE_RESULTS/README.md`
- `team/` did not exist on the initial `armv8.0-support` tree. This file establishes the shared state for this work.
- A local clone could not be obtained because the execution environment could not resolve `github.com`. GitHub's repository API was used to create branches and commits. A temporary metadata-only Git repository was used to verify `git remote -v`: the upstream fetch URL was `https://github.com/Droid-Deck/DroidDeck.git` and its push URL was `DISABLED_NO_PUSH`. No Git push was made.
- `main`, `armv8.0-support`, and `bionic-armv8-lse-clean` were not modified. No force push, history rewrite, branch deletion, issue, comment, or PR was performed.

## Task board

| Priority | Owner | Status | Evidence / blocker |
| --- | --- | --- | --- |
| P0: establish fork-only workflow and branches | A | Done | Branches above; local clone unavailable, so local merge workflow is not yet available. |
| P0: review A work and scan every AArch64 ELF/PE in the whole generated tool | B | Pending | No B review or complete artifact scan has been added to `team/`. |
| P1 Track 1: log per-process Bionic preload presence | A | Implemented in source; CI and device verification pending | `execshim.c` logs PID/PPID, comm, executable and whether `liblse_emu.so` is mapped in `/proc/self/maps`. |
| P1 Track 1: harden LSE-Emu internal startup records | B | Implemented; QEMU verified | `b/lse-startup-log` applies `configure_log`, per-process `log_start(reason=...)`, `comm`, and PATH_MAX log paths; QEMU run `48565028780` passed 21 tests. |
| P1 Track 2: rebuild Proton/Wine/FEX for ARMv8-A and scan output | B | Pending | No source-built selectable WCP produced in this session. |
| P2: DELTARUNE reaches gameplay | A+B | Blocked on P1/device run | No phone is available to this agent. |
| P3: Steam UI profiling | A | Not started | Must wait for stable P1/P2 baseline. |
| P4: Adreno 610 Vulkan/DXVK/VKD3D profile | A+B | Not started | Existing user evidence does not include a DXVK initialization log. |
| P5: reliability, UX and upstream sync | A+B | Not started | Upstream snapshot exists; regular merges are deferred until review and passing CI. |

## Current source change

- Commit `d4a4c8f1240db35ab9c5eb015b7c7fa4e9175126` changes `tools/bionic-runtime/execshim.c`. The existing `bind_libc` constructor now also writes an `execshim` record to `LSE_EMU_LOG`. It checks `/proc/self/maps` for `liblse_emu.so`, so `lse_mapped=1` is evidence that the library is mapped in that process, not merely named in an environment variable. Later commit `81620afe454d8e20e4c97cad608f03ef1e409668` adds sanitized `/proc/self/cmdline` to distinguish Wine programs when `/proc/self/exe` shows linker64.
- Commit `38652515000e69c3e4e9a258b9b27545cc2a4b37` documents the meaning and limits of that record in `docs/arm-v8.0-steam-client.md`.
- Commit `90c8e6bd195bfa6a9da1cddd44a036204b3e2ca3` adds `phone-main`, `upstream-sync`, `a/**` and `b/**` to the LSE workflow's push branch filter.
- A temporary attempt by A to edit emulator-owned C/test files was reverted in subsequent commits to respect the hard ownership split. Their final blobs match the base branch; B owns future edits to those files.

## CI and build evidence

- The Bionic build workflow run `48558996720` (run #29, head commit `d4a4c8f1240db35ab9c5eb015b7c7fa4e9175126`) completed successfully. Both `build` and `dinput-wine-smoke` jobs passed. The build compiled `execshim.c` and produced `DroidDeck-Bionic-14.1-r29-aarch64.tar.xz` (188 MB), plus the runtime pack archive. Artifact ID `16413255165`; artifact ZIP digest `25420e8461160dbd4706e7d8254d68693e3ddbde42db640757baec253c316427`. The tool archive is available from the Actions run; it is not a device-tested release.
- Agent-A QEMU run `48563846533` on `a/armv8-process-proof-logging` passed. After B's startup-log patch was applied to the real `lse_emu.c`, QEMU run `48565028780` on `b/lse-startup-log` passed: `Ran 21 tests in 6.991s`, `OK`. This verifies the tested Cortex-A53/Cortex-A57 emulator paths and scanner unit tests, not Wine signal behavior on the phone.
- A separate branch, `bionic-armv8-lse-clean`, had a Bionic build failure in run `48419185966`: `tools/bionic-runtime/build.sh: Permission denied`, exit code 126. Its tree records that script as mode `100644`. The A branch inherits mode `100755` from `armv8.0-support`; this separate failure was not edited by A. Its `dinput-wine-smoke` job passed.
- The earlier Bionic tool artifact r29 was built in run `48558996720`. A new Bionic pack/tool build for the actual LSE startup-log C change ran as `48564993030` on commit `5b6ae9b88d07f5366e07a2e74d18a00d91d36ee3`; its status was still in progress when this state was updated. Wait for successful build + artifact inspection before distributing that new tool. No APK was built.

## Runtime and versioning facts

- The Bionic launcher currently prepends the LSE library to its preload list only on CPUs whose reported `Features:` lines include a core without `atomics`; it exports `LSE_EMU`, `LSE_EMU_PATCH`, `LSE_EMU_STATS` and `LSE_EMU_LOG` defaults. A did not change this behavior or the patch default.
- The existing emulator's own `start` log is emitted only after its constructor has passed early returns. This means its own log alone may not identify a process where the emulator was loaded but disabled or initialization failed. B should review an all-process startup record and corresponding tests in its owned C file.
- `tools/bionic-runtime/build.sh` names archives using `DroidDeck-Bionic-14.1-r${BUILD_NUMBER}` and writes a timestamp plus tool name to the tool's `version` file.
- The app reads the second token of that version file as the Proton version and enumerates compatibility-tool directories using a lexicographic directory-name sort. No numeric comparison of `r25`, `r27` and `r104` was found in the inspected app code. The newly built archive is r29, lower than the phone's r104 label; no numeric version sort was found in the inspected app code. Actual Steam selection/list order on the phone is **UNVERIFIED**; retain the existing r104 tool and select the test tool explicitly.

## Device evidence and blockers

Device facts below are from the owner's team prompt, not a new device test:
- Snapdragon 662 / SM6115, ARMv8.0, no `atomics` feature in `/proc/cpuinfo`; Adreno 610 (KGSL `Adreno610v1`).
- Prior Bionic session reported `winedevice.exe` SIGILL at `wineusb.sys+0x113fc`, instruction `swpal x8, x8, [x9]`; `liblse_emu.so` was observed only in `libddexec.so`, not a Wine process.
- The user prompt explicitly says DXVK was not reached; any DXVK 2.x diagnosis remains **UNDIAGNOSED**.

No raw phone archives were attached in this task and no phone test has been performed. Required files for the next device run: `session.log`, `droiddeck-bionic.log`, `lse_emu.log`, `device.txt`, and `clocks.log`.



## Latest B startup-log candidate (2026-12-10)

- Branch: `b/lse-startup-log`; latest HEAD is recorded in GitHub. Actual source C change: `5b6ae9b88d07f5366e07a2e74d18a00d91d36ee3`.
- QEMU LSE workflow: run `48565028780`, PASS; log says `Ran 21 tests in 6.991s`, `OK`.
- Bionic pack/tool workflow: run `48564993030`, PASS; both `build` and `dinput-wine-smoke` pass. Tool `DroidDeck-Bionic-14.1-r36-aarch64.tar.xz`, 188 MB; artifact `16414742028`.
- The earlier run `48563812807` failed because the tests had landed before the C patch was applied and because its copied scanner test fixture had escaped newlines. Those conditions were fixed; do not cite the old failure as the final result.
- No device test, full all-module disassembly audit, or source-built Proton/Wine/FEX WCP has completed. r104 stays installed for rollback.

## Merge gate

B approved A's process-proof branch at `f71f88c9` in `team/reviews/a-armv8-process-proof-logging.md`. A's current head `ea539516` differs from that approved head only by a one-line fixture correction in `test_bionic_armv8_a.py`; that exact corrected test file was copied into `b/lse-startup-log`, and its 21-test QEMU run passed. The B startup-logging changes are a separate increment and must not be merged until the Bionic build for the applied C source completes and B reviews the final branch diff. The branch is not merged. Never create a PR.
