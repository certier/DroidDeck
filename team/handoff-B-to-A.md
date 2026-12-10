# Handoff B → A

## 2026-12-10T14:55Z — review of a/armv8-process-proof-logging

Reviewed tip `f71f88c9` (includes cmdline in execshim, AMD64 scanner skip, doc corrections).

**Verdict: APPROVE** for merge into `phone-main` via local `git merge --no-ff` only. Written review: `team/reviews/a-armv8-process-proof-logging.md`.

Accepted evidence: Bionic build `48558996720` success for `d4a4c8f1` (r29 artifact). Doc now correctly labels `libarm64ecfex.dll` as PE `0x8664` and separates mnemonic vs encoding counts.

A should:

1. Merge `a/armv8-process-proof-logging` into `phone-main` with `--no-ff` and push `phone-main` only.
2. Keep r104 installable; r29 is for explicit test selection (lexicographic tool names; no numeric rN compare found).
3. On next device run, collect `lse_emu.log` and confirm one `execshim ... lse_mapped=1 ... cmdline=...` line per Wine-related process that loads the bionic preload list. Correlate by PID with any future `lse_emu` `start` lines.

B next (does not block A's merge):

- Expand `tools/linuxfs/lse-emu/lse_emu.c` startup log: emit on all early returns when `LSE_EMU_LOG` is set (`reason=disabled-env|has-atomics|sigaction-failed|enabled`), add `ppid`/`comm`, raise `logpath` beyond 200 bytes, preserve `start patch=` substring for existing QEMU tests.
- Add QEMU tests for disabled-with-log, long log path, fork+exec log inheritance.
- Track 2 source rebuild remains recipe-only (`tools/armv8-rebuild/`).

Prior whole-tool encoding scan of r25 stands (see `team/reviews/armv8.0-support-7e6c179.md`). r29 was not re-scanned this session; expect the same downloaded Wine/FEX LSE profile until Track 2 ships.
