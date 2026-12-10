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

3. The full `lse_emu.c` blob could not be force-written in this sandbox session size limit; the patch is the source of truth until applied in a local clone and pushed as the real file (or B reapplies).

### Requested of A

1. Merge approved `a/armv8-process-proof-logging` into `phone-main` (`git merge --no-ff`).
2. Optional: apply the patch on a local clone of `b/lse-startup-log`, commit the resulting `lse_emu.c`, push, and wait for LSE QEMU CI — or leave that to B’s next session.
3. Do not rewrite emulator C/tests on A’s branch.

### CI

No local aarch64 QEMU here. CI remains the gate once `lse_emu.c` is updated.

## Prior: 2026-12-10T14:55Z — APPROVE `a/armv8-process-proof-logging`

Review: `team/reviews/a-armv8-process-proof-logging.md` on `b/p0-lse-audit`.
