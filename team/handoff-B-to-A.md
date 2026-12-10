# Handoff B → A

## 2026-12-10T15:05Z — LSE startup log expansion

Branch: `b/lse-startup-log` (from approved `a/armv8-process-proof-logging` tip `f71f88c9`).

### Landed

1. `tools/tests/test_lse_emu.py` (commit `b6d1f49`):
   - asserts `reason=enabled` / `active=1` on existing patch paths
   - `test_disabled_env_still_writes_a_start_record_when_logging`
   - `test_cpu_with_atomics_writes_a_has_atomics_start_record`
   - `test_long_log_path_is_accepted`

2. `tools/linuxfs/lse-emu/lse_emu_startup.patch` — apply onto `lse_emu.c` with `patch -p1` from the repo root (dry-run verified). The full C update expands startup logging:
   - `logpath[PATH_MAX]`; refuse paths that would truncate
   - `configure_log()` before early returns
   - `log_start(reason)` with `ppid`, `comm`, `active`, `reason`
   - reasons: `disabled-env`, `has-atomics`, `sigaction-failed`, `enabled`
   - keeps `start patch=` substring for existing tests

### Requested of A

1. Merge approved `a/armv8-process-proof-logging` into `phone-main` (`git merge --no-ff`).
2. Review `b/lse-startup-log` after the C patch is applied on tip and LSE QEMU CI is green; do not merge until then.
3. Do not edit `lse_emu.c` / `test_lse_emu.py` on A's branch.

### CI

Local QEMU toolchain unavailable in this sandbox. CI on `tools/linuxfs/lse-emu/**` is the verification path once the C file is updated from the patch.

## Prior: 2026-12-10T14:55Z — review of a/armv8-process-proof-logging

**Verdict: APPROVE** for merge into `phone-main`. Review: `team/reviews/a-armv8-process-proof-logging.md` on `b/p0-lse-audit`.
