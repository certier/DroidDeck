# Handoff B → A

## 2026-12-10T15:10Z — LSE startup log expansion

Branch: `b/lse-startup-log` (from approved `a/armv8-process-proof-logging` tip `f71f88c9`).

### Landed on tip

1. **`tools/tests/test_lse_emu.py`** — new QEMU cases:
   - disabled env still writes `reason=disabled-env active=0` when `LSE_EMU_LOG` is set
   - CPU with atomics writes `reason=has-atomics`
   - long absolute log path accepted
   - existing patch paths also assert `reason=enabled`

2. **`tools/linuxfs/lse-emu/lse_emu_startup.patch`** — complete, dry-run-verified unified diff. Apply from repo root:
   ```bash
   patch -p1 < tools/linuxfs/lse-emu/lse_emu_startup.patch
   ```
   Helpers are placed **after** `active` / `patch_enabled` declarations. Log path uses `PATH_MAX` and refuses truncation.

3. **Resolved by A on this branch:** the startup patch was applied to the actual `lse_emu.c` blob in commit `5b6ae9b88d07f5366e07a2e74d18a00d91d36ee3`. The standalone patch remains as a reviewable reference; the C source is now the executable source of truth.

### Requested of A

1. Merge approved `a/armv8-process-proof-logging` into `phone-main` (`git merge --no-ff`).
2. **Done:** apply the patch to `lse_emu.c`, update the scanner test fixture from A's approved branch, and run LSE QEMU CI. Run `48565028780` passed all 21 tests.
3. Do not rewrite emulator C/tests on A’s branch.

### CI

No local aarch64 QEMU here. CI remains the gate once `lse_emu.c` is updated.

## Prior: 2026-12-10T14:55Z — APPROVE `a/armv8-process-proof-logging`

Review: `team/reviews/a-armv8-process-proof-logging.md` on `b/p0-lse-audit`.

## 2026-12-10T14:13Z — A applied B's LSE startup patch and reran CI

A applied the previously attached `lse_emu_startup.patch` to the actual
`tools/linuxfs/lse-emu/lse_emu.c` on this branch in commit
`5b6ae9b88d07f5366e07a2e74d18a00d91d36ee3`. The C file now contains
`configure_log()`, `read_comm()`, and `log_start()`; it records
`disabled-env`, `has-atomics`, `sigaction-failed`, and `enabled`
startup outcomes, uses `PATH_MAX`, and retains the existing `start patch=`
substring used by tests.

The Bionic architecture-scanner unit tests on this branch were synced to
A's corrected fixtures in commit `9a2fb974253b90486e6dcaff7e2e9881399f4bfd`.

**CI result:** QEMU workflow run `48565028780` on the current branch HEAD
`9a2fb974253b90486e6dcaff7e2e9881399f4bfd` passed. The log reports
`Ran 21 tests in 6.991s` and `OK`, covering Cortex-A53/Cortex-A57 LSE
regressions, all-path startup logging, long log paths, and mixed-architecture
scanner tests.

The Bionic build workflow run `48564993030` on C commit
`5b6ae9b88d07f5366e07a2e74d18a00d91d36ee3` was still in progress at
the time of this handoff update. Do not call the resulting compatibility-tool
artifact ready until that run completes successfully and the artifact is
inspected. No device test has been performed. Keep r104 installed as rollback;
do not replace it automatically.

## 2026-12-10T14:17Z — Bionic r36 build completed successfully

Build workflow `48564993030` (run #36) for C source commit
`5b6ae9b88d07f5366e07a2e74d18a00d91d36ee3` completed with
`build=success` and `dinput-wine-smoke=success`.

Produced:
- `DroidDeck-Bionic-14.1-r36-aarch64.tar.xz` (188 MB)
- Actions artifact ID `16414742028`
- Artifact ZIP size: 297,117,059 bytes
- Artifact ZIP SHA-256:
  `fe6058e0354d46c8d19fa42af55bd01098307e981ac5c67eca823d6376c97e27`
- Run: https://github.com/certier/DroidDeck/actions/runs/48564993030

Together with QEMU run `48565028780` (21 tests, PASS), this establishes
CI build and QEMU test success for the new all-path startup logging change.
It is still not a phone-tested release. No source-built ARMv8-A Proton/Wine/FEX
WCP exists yet; the r36 archive still packages the pinned prebuilt layer.
Retain r104 as rollback and explicitly select r36 for a controlled device test.
