# Team state

Updated: 2026-12-10 15:22 Africa/Algiers

## Live branch heads checked

| Branch | Head | State |
|---|---|---|
| `main` | `6f4f21a48bac01e251ed2c7b24b81ce9e7d172ba` | untouched |
| `armv8.0-support` | `7e6c17999c1cdb05ac3e9c4afcf4e35d0b1aeaa3b` | original base, untouched |
| `bionic-armv8-lse-clean` | `46ed37924b79ff5a4dc3b2ca3b217eda08f10aa3` | untouched |
| `phone-main` | `7e6c17999c1cdb05ac3e9c4afcf4e35d0b1aeaa3b` | integration branch, unchanged/not merged |
| `upstream-sync` | `de9c8ededf9145c8ba3acd1647c61aa787dca043` | upstream snapshot, not merged |
| `a/armv8-process-proof-logging` | current A work branch | scanner correction + r36 audit/handoff |
| `b/lse-startup-log` | `bed85ff09dca3a7817cbd699b2fd922fbd570356` | B startup logging + same scanner correction |
| `b/p0-lse-audit` | `f060664389d6935b14872183c0bd891dfb3287e1` | B review and earlier r25 audit |

No PR is open. No upstream push, protected-branch change, force-push, or branch deletion has occurred. Local Git clone/push is unavailable in this environment; commits were made through the GitHub contents API. Do not imply a local merge or push occurred.

## Task board

| Work | Owner | Status | Evidence / remaining gate |
|---|---|---|---|
| Per-process preload mapping proof | A | Implemented; B reviewed older A head | `execshim` logs PID/PPID/comm/exe/cmdline/LSE_EMU/lse_mapped. Current A head still needs a fresh review of the complete diff. |
| LSE-Emu startup outcomes | B | Implemented; QEMU passed | Real `lse_emu.c` now logs disabled-env/has-atomics/sigaction-failed/enabled and process metadata. |
| Mixed ELF/PE scanner | A | Implemented; QEMU passed on B | Checks ELF e_machine / PE COFF Machine before trusting objdump. AMD64 0x8664 hybrids are skipped as AArch64. |
| r36 artifact audit | A | Partial mnemonic audit; hard LSE confirmed | See `team/reviews/r36-binary-audit.md`. The entire mnemonic scan is not complete. |
| Proton/Wine/FEX source rebuild | B | Not built | r36 still packages downloaded prebuilt WCPs. New source-built WCP still required. |
| Device validation | Owner | Not performed | Need SM6115 logs and explicit r36 test beside r104. |
| DELTARUNE reaches gameplay | A+B | Blocked on device | No local phone access/logs. |
| DXVK/VKD3D/Adreno profile | A+B | Not diagnosed | Prior session did not reach DXVK initialization. |

## CI and artifact evidence

- QEMU LSE run `48565028780`: pass, 21 tests, after the B startup-log C patch was applied. Branch B at that run: `9a2fb974253b90486e6dcaff7e2e9881399f4bfd`.
- QEMU scanner/PE-machine regression run `48569444755`: pass on B head `bed85ff09dca3a7817cbd699b2fd922fbd570356` (22 tests).
- Latest scanner guard run `48576693317`: pass on A commit `b024d9306b09e05f762d65bb2d0892435a8dac18` (20 tests). It adds explicit ARM64EC 0xA641 and ARM64X 0xA64E skip tests in addition to AMD64 0x8664.
- Local Clang 17 sanity test for `-march=armv8-a -mno-outline-atomics` on AArch64 ELF, AArch64 MinGW, and ARM64EC MinGW generated LL/SC (`LDAXR`/`STLXR`) for a minimal atomic builtin. This is not a full-source build or final toolchain validation.
- Bionic build run `48564993030`: pass on C source commit `5b6ae9b88d07f5366e07a2e74d18a00d91d36ee3`; both `build` and `dinput-wine-smoke` passed.
- Artifact ID `16414742028`: `DroidDeck-Bionic-14.1-r36-aarch64.tar.xz`, 188 MB. Artifact ZIP SHA-256: `fe6058e0354d46c8d19fa42af55bd01098307e981ac5c67eca823d6376c97e27`. Inner tool archive SHA-256: `02478eed4a49b44e32827dbcac8c6e36f47c2a5d073a966ecdc52c8451defa64`.
- Run/artifact: https://github.com/certier/DroidDeck/actions/runs/48564993030
- QEMU: https://github.com/certier/DroidDeck/actions/runs/48565028780
- Scanner tests: https://github.com/certier/DroidDeck/actions/runs/48569444755

r36 is a **CI-tested diagnostic candidate**, not a phone-validated or LSE-free compatibility release. Keep r104 installed and select r36 explicitly for a controlled test.

## r36 binary audit (partial; do not overstate)

- Exact artifact was downloaded/unpacked. Version file: `1796912098 DroidDeck-Bionic-14.1-r36`.
- Binary headers: 381 AArch64 ELF (machine 183), 855 ARM64 PE (0xAA64), 11 AMD64 PE (0x8664), 849 i386 PE (0x014c).
- Executable-section encoding screen: 279 candidate paths / 237 unique payload hashes / 2,753 candidate words (776 AMO + 1,977 CAS-class). These are not all real instructions.
- Mnemonic section scan: 453/476 sections completed; 271 hits in completed sections; 23 sections remain unresolved (21 timeouts, 2 output decode errors).
- Separately completed the FEX ARM64 PE `libwow64fex.dll` .text disassembly: 305 LSE mnemonic hits. At least one direct LSE instruction, `ldaddal w9,w8,[x8]`, is at .text VA `0x180003578`, with no local HWCAP/LL-SC fallback. This is a hard LSE hazard in the currently shipped FEX host DLL.
- Several other modules contain LSE mnemonics in compiler outlined-atomic helpers. Sampled ntdll/winebus/wineserver/libexecshim paths have feature checks and LL/SC fallback; do not classify every LSE mnemonic as an unconditional requirement without function-level triage.
- `libarm64ecfex.dll` is PE 0x8664 (AMD64/ARM64EC hybrid), not an ordinary AArch64 PE. The scanner now uses the PE Machine field and avoids false disassembly as AArch64.

Full details and caveats: `team/reviews/r36-binary-audit.md`.

## Track 2 source-build investigation

- r36 `build.sh` still downloads Proton/Wine WCP and FEX WCP; it does not rebuild those source trees.
- FEX pin in r36 is `FEXCore-2611.1-unix.wcp`, SHA-256 `caca997e5e077feb5d9b7cf0f2c680cd93b442278903e3f3e7b1bd9cd544770c`.
- FEX 2611.1 CMake defaults `TUNE_CPU=native`; the GN8 workflow uses FEX 2611.1 + GameNative gn-8 but does not explicitly provide an ARMv8 baseline or disable native tuning.
- Proposed B experiment: `TUNE_CPU=none`, plus `-march=armv8-a -mno-outline-atomics` in C and C++ flags for ARM64/ARM64EC DLLs and the Android UnixLib. This is a proposal only; output must be built and scanned. Keep FEX JIT's runtime host-feature dispatch and LL/SC fallback unchanged.
- Wine/Proton source requires matching explicit baseline flags in its ARM64EC/AArch64 configure/build paths. No rebuilt Wine/Proton layer exists yet.

See `team/handoff-A-to-B.md` for the precise request to B.

## Device evidence and blockers

Device details here are from the owner's project instructions, not a new device test: Snapdragon 662 / SM6115, ARMv8.0, no `atomics`, Adreno 610. The old r104 session reported `winedevice.exe` SIGILL at `wineusb.sys+0x113fc`, instruction `swpal x8,x8,[x9]`, while `liblse_emu.so` was observed only in `libddexec.so`, not the Wine process. The r25/r36 archives do not contain `wineusb.sys`; do not conflate that r104 module with r36 `winebus.sys`.

No r36 device logs are available. Required next-run files: `session.log`, `droiddeck-bionic.log`, `lse_emu.log`, `device.txt`, and `clocks.log`. Correlate execshim and LSE-Emu records by PID. Device validation must prove the emulator is mapped in every native Wine process and that signal handling works.

## Merge gate

- B approved an earlier A process-proof head (`f71f88c9`), but current A adds mixed-architecture scanner code/tests and the r36 audit/handoff; a fresh review of the complete current A branch diff is required.
- B's scanner/QEMU run `48569444755` passes the current PE-machine check and tests. B still needs to review the r36 audit and execute the source rebuild plan.
- Do not merge A or B into `phone-main` until the current full diffs have been reviewed and relevant CI passes. No PRs. Keep r104 as rollback.
