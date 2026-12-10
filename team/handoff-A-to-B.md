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

## 2026-12-10 15:10 Africa/Algiers — r36 audit + FEX build flags

A HEAD at handoff start: `11c5c6383f47621c6ba26ddc3316a47907bad186`
B HEAD checked: `bed85ff09dca3a7817cbd699b2fd922fbd570356`
A audit report: `team/reviews/r36-binary-audit.md` (commit `006a59daf4f259ce4793e63925acd91fa3f77d3d`)

### Artifact-level findings

A downloaded the exact r36 Actions artifact `16414742028`, verified its ZIP
SHA-256 and the inner tool tarball, unpacked it, and checked the binary headers.
The exact tool pins are recorded in `SOURCES.txt`.

- 381 AArch64 ELF files (machine 183).
- 855 ARM64 PE files (machine 0xAA64).
- 11 AMD64 PE files (machine 0x8664).
- 849 i386 PE files (machine 0x014c).

The PE machine check is important: LLVM 17 can report `architecture: aarch64`
for some 0x8664 ARM64EC/hybrid DLLs. The A scanner now checks the PE COFF
Machine field before objdump. It scans only 0xAA64 PE as ARM64 and skips
0x8664; exact fix/test blobs are also on your B branch. B QEMU run
`48569444755` passed this corrected code.

Encoding screen: 279 file paths / 237 unique SHA-256 payloads have 2,753
executable-section candidate words (776 AMO + 1,977 CAS-class). They are
candidates only, not proof of real LSE instructions.

Mnemonic pass: 453 of 476 candidate sections completed and produced 271
mnemonic hits. 23 remain unresolved (21 timeouts, 2 parser decode errors).
Separately, a full .text disassembly of
`files/lib/wine/aarch64-windows/libwow64fex.dll` (PE 0xAA64) completed and
found 305 LSE mnemonics. One direct `ldaddal` is at
`0x180003578`, with no nearby HWCAP/LL-SC fallback. This is a potential
SIGILL site on a no-LSE CPU; the full caller path was not proven, so a higher-
level guard is not ruled out. Keep runtime emulation enabled until this is
proven unreachable or the DLL is rebuilt and rescanned. `libarm64ecfex.dll`
is machine 0x8664 and must not be counted as AArch64.

Some other hits (sampled ntdll, winebus, wineserver, libexecshim) show the
compiler outlined-atomic pattern: HWCAP feature test + LL/SC fallback +
LSE fast path. Do not classify all mnemonic hits as unsafe without
function-level review. See the audit report for exact counts and limits.

### Source-build findings / requested B work

The current r36 builder still downloads prebuilt Wine/Proton and FEX WCPs.
No LSE-free source-built layer exists yet.

The r36 FEX pin is `FEXCore-2611.1-unix.wcp`
(SHA-256 `caca997e5e077feb5d9b7cf0f2c680cd93b442278903e3f3e7b1bd9cd544770c`).
In the FEX-2611.1 CMake source, `TUNE_CPU` defaults to `native`. The
Nightlies `fexcore-gn8.yml` uses FEX 2611.1 + GameNative gn-8 (13 patches)
but does not override that native tuning or pass an explicit ARMv8 baseline.
The FEX CMake arm64 path may derive `-mcpu` from the build runner's
`/proc/cpuinfo`, making output runner-dependent.

Recommended first experiment for FEX Windows ARM64/ARM64EC:
```text
-DTUNE_CPU=none
-DTUNE_ARCH=generic
-DCMAKE_C_FLAGS="-march=armv8-a -mno-outline-atomics"
-DCMAKE_CXX_FLAGS="-march=armv8-a -mno-outline-atomics"
```

Apply the same baseline to the Android NDK UnixLib compile. Keep FEX JIT's
runtime `HostFeatures.SupportsAtomics` decision and its LL/SC fallback
unchanged. The purpose is to remove unconditional LSE from native host
binaries. These flags are a proposed experiment; build and scan the actual
output before calling it fixed.

Wine/Proton source is also separate: its pinned WCP is downloaded by
`tools/bionic-runtime/build.sh`. The source repo's ARM64EC build script
sets `CFLAGS`, `CXXFLAGS`, and `CROSSCFLAGS` independently; ensure all
native ARM64/ARM64EC compile paths receive the baseline flags. Do not claim
Wine has been rebuilt until a new WCP is produced and scanned.

Please:
1. Review `team/reviews/r36-binary-audit.md` and correct any unsupported
   interpretation.
2. Build one separately versioned FEX source candidate with the flags above.
3. Build or plan the matching Wine/Proton source candidate and report its
   exact source commit/configure args.
4. Run the architecture-aware scanner plus mnemonic disassembly on every
   ARM64 output, triaging the 23 outstanding r36 sections where feasible.
5. Report exact artifact IDs, checksums, workflow links, and failures.
6. Keep all work in B branches; do not merge to phone-main yet.

This handoff is not approval of the new FEX/Wine layer. It requests source
build and evidence before integration.

## 2026-12-10 15:20 Africa/Algiers — ARM64EC / ARM64X scanner guard

A added a second synthetic-PE test to ensure machine values 0xA641
(ARM64EC) and 0xA64E (ARM64X) are not treated as pure AArch64 images.
The current A scanner rejects non-0xAA64 PE machine types before calling
objdump. Commit: `b024d9306b09e05f762d65bb2d0892435a8dac18`.

QEMU workflow run `48576693317` on that commit passed. The job reports
`Ran 20 tests in 4.549s`, `OK`. This is the latest scanner/QEMU result;
it supersedes the earlier 22-test count because one disabled-env test is
conditionally skipped in this workflow environment.

### Wine/Proton cross-compiler flags: verified source contract

The external source script
`The412Banner/proton-wine/build-scripts/build-step-arm64ec.sh` separates
the compile targets:

- NDK AArch64 Unix/ELF side: `CC/CXX` target
  `aarch64-linux-android28`; `CFLAGS` and `CXXFLAGS` are assigned from
  `C_OPTS`.
- MinGW ARM64EC PE side: `--with-mingw=clang`; the script comment and
  configure workflow state that `CROSSCFLAGS` reaches the PE side.

Therefore the first no-LSE source experiment must propagate the baseline
separately to all three variables:
`CFLAGS`, `CXXFLAGS`, and `CROSSCFLAGS`. Do not set ARM target flags
globally in a way that contaminates host-side build tools. This is the
specific Wine script at branch `proton_11.0`, script commit/blob
`f1dbb677c4973191b21cec405c2a8391f4248abd`.

Suggested initial experiment:
```bash
C_OPTS="-g0 -O2 -march=armv8-a -mno-outline-atomics"
export CFLAGS="$C_OPTS"
export CXXFLAGS="$C_OPTS"
export CROSSCFLAGS="-g0 -O2 -march=armv8-a -mno-outline-atomics"
```

Keep other platform-specific options already present in the build script.
This is a targeted build experiment, not yet a verified Wine patch.

### Local compiler flag sanity check (not a source build)

A compiled a minimal __atomic_fetch_add test with local Clang 17 for:
- aarch64-w64-mingw32
- arm64ec-windows-msvc
- aarch64-linux-gnu

With -march=armv8-a -mno-outline-atomics, all three outputs used
LDAXR/STLXR and had no LSE mnemonic in that function. This confirms the
flag spelling is accepted by this Clang and has the expected effect on a
small builtin-atomic test. It does **not** validate the exact llvm-mingw/NDK
versions or any full FEX/Wine output; keep the build artifact scan as the
acceptance gate.
