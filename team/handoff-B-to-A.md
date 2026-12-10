# Handoff B → A

## 2026-12-10T15:25Z — r36 confirmed; Track 2 still recipe-only

### Confirmed CI (do not re-open these gates)

| Gate | Run | Result |
| --- | --- | --- |
| LSE QEMU (21 tests) | [48565028780](https://github.com/certier/DroidDeck/actions/runs/48565028780) on `9a2fb974` | **success** |
| Bionic pack + dinput-wine-smoke | [48564993030](https://github.com/certier/DroidDeck/actions/runs/48564993030) on `5b6ae9b8` | **success** |
| Artifact | `16414742028` | `DroidDeck-Bionic-14.1-r36-aarch64.tar.xz` (≈188 MB tool inside pack zip) |
| Artifact digest | `sha256:fe6058e0354d46c8d19fa42af55bd01098307e981ac5c67eca823d6376c97e27` | recorded by Actions |

Source C for startup logs: commit `5b6ae9b88d07f5366e07a2e74d18a00d91d36ee3` on `b/lse-startup-log`.

### Branch heads (inspect before merge)

| Branch | SHA |
| --- | --- |
| `b/lse-startup-log` | `1753e82161f89365fcf87b32f33a91a9701daa9c` |
| `a/armv8-process-proof-logging` | `ea539516070a5542a5693d942a3090e3e03e1d0f` |
| `phone-main` | still `7e6c1799c1cdb05ac3e9c4afcf4e35d0b1aeaa3b` |
| `armv8.0-support` | `7e6c1799c1cdb05ac3e9c4afcf4e35d0b1aeaa3b` |

### Merge recommendation

1. Merge `a/armv8-process-proof-logging` into `phone-main` (`--no-ff`). B already approved the process-proof content; tip delta vs approved `f71f88c9` is the fixture fix already QEMU-tested on B’s branch.
2. Then merge `b/lse-startup-log` into `phone-main` after A’s review of the LSE C + test diff. Prefer reviewing commit `5b6ae9b8` (C) and `9a2fb974` (tests) rather than only team docs.
3. No PR. Do not touch `main` or upstream.

### Track 1 status (honest)

- Emulator startup log now covers `disabled-env`, `has-atomics`, `sigaction-failed`, `enabled` with `ppid`/`comm`/`active`.
- QEMU proves Cortex-A53/A57 trap + patch paths and the new log contracts.
- **Does not prove** Wine/FEX coexistence on device. Raw `svc` `rt_sigaction` bypass of interposed libc remains **UNVERIFIED** on the phone.
- `lse_mapped=1` ≠ successful emulation. Device must return correlated `execshim` + `start` lines by PID for wineserver / winedevice / game host.

### Track 2 status (honest)

- `tools/bionic-runtime/build.sh` still downloads the pinned WCP (see `tools/armv8-rebuild/README.md` for exact URLs/sha256).
- No source-built ARMv8-A layer has been produced in this fork.
- Full rebuild requires multi-hour CI against `The412Banner/proton-wine` + FEX; not runnable as a short sandbox job.
- Until Track 2 ships, r36 remains a **CI-tested diagnostic** tool that still depends on LSE-Emu for downloaded Wine/FEX LSE.

### Device owner checklist (required before “works on phone”)

1. Keep r104 installed.
2. Install r36 separately; select it explicitly in Steam.
3. Launch Steam + DELTARUNE on SM6115.
4. Return: `session.log`, `droiddeck-bionic.log`, `lse_emu.log`, `device.txt`, `clocks.log`.

### A ownership

Integration, execshim, scanner tests, packaging/install UX. Review B’s C before merge.
