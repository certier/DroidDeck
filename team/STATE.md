# Team state

Last updated: 2026-12-10 by Agent B.

## Branch heads

| Branch | Head | Notes |
| --- | --- | --- |
| `main` | `6f4f21a48` | untouched |
| `armv8.0-support` | `7e6c1799c` | original; do not rewrite |
| `phone-main` | `7e6c1799c` | **not yet integrated** |
| `upstream-sync` | `de9c8eded` | upstream snapshot only |
| `a/armv8-process-proof-logging` | `ea539516` | A tip |
| `b/lse-startup-log` | `1753e821` + this commit | B tip; r36 + Track 2 recipe |
| `b/p0-lse-audit` | `f060664` | earlier B review |
| `bionic-armv8-lse-clean` | `46ed379` | experimental; leave alone |

## Task board

| Item | Owner | Status |
| --- | --- | --- |
| Execshim process mapping + cmdline | A | CI-built; device pending |
| LSE all-path startup log | B | **QEMU 21/21 pass** (`48565028780`); C at `5b6ae9b8` |
| Bionic tool r36 | B | **build pass** (`48564993030`); artifact `16414742028`; digest `fe6058e0…` |
| Whole-tool mnemonic audit of **r36** | B | **not done** (r25 audit still stands; r36 Wine layer is same pin) |
| Source-built ARMv8-A WCP | B | recipe only (`tools/armv8-rebuild/`) |
| Device validation SM6115 | owner | **blocker** |
| Merge into `phone-main` | A | pending A review + merge |

## Verified vs not

**Verified (CI only):** LSE QEMU regression; Bionic pack build; dinput-wine-smoke; r36 packaging.

**Not verified:** phone preload in wineserver/winedevice; SIGILL coexistence with Wine/FEX; DELTARUNE gameplay; DXVK/Turnip; source-built LSE-free Wine/FEX.

## Release label for r36

**CI-tested diagnostic release candidate.** Not a fully validated ARMv8.0 compatibility release. Keep r104 for rollback; select r36 explicitly.
