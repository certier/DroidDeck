# r36 binary audit — partial mnemonic confirmation, not release clearance

Date: 2026-12-10
Auditor: Agent A
Artifact: DroidDeck-Bionic-14.1-r36-aarch64.tar.xz
Build commit: 5b6ae9b88d07f5366e07a2e74d18a00d91d36ee3
Actions run: https://github.com/certier/DroidDeck/actions/runs/48564993030
Artifact ID: 16414742028
Artifact ZIP SHA-256: fe6058e0354d46c8d19fa42af55bd01098307e981ac5c67eca823d6376c97e27
Inner tool archive SHA-256: 02478eed4a49b44e32827dbcac8c6e36f47c2a5d073a966ecdc52c8451defa64

## What was inspected

The exact Actions artifact ZIP was downloaded and unpacked. The tool version
file says: 1796912098 DroidDeck-Bionic-14.1-r36. Its SOURCES.txt pins:

- Proton/Wine: DroidDeck-proton-11.0-14.1-arm64ec.wcp, SHA-256
  a779747c880c64bacc0171cf26822f3398eaf32f0b214bca3448a95bf4127a90.
- FEX: FEXCore-2611.1-unix.wcp, SHA-256
  caca997e5e077feb5d9b7cf0f2c680cd93b442278903e3f3e7b1bd9cd544770c.
- DXVK and VKD3D are also pinned in that file; neither is implicated by the
  native LSE findings below.

Binary headers in the expanded tool:

| Format | Machine | Count |
|---|---:|---:|
| ELF64 little-endian AArch64 | EM_AARCH64=183 | 381 |
| PE ARM64 | 0xAA64 | 855 |
| PE AMD64 | 0x8664 | 11 |
| PE i386 | 0x014c | 849 |

The scan's ARM64 target set was therefore 1,236 AArch64 ELF/ARM64 PE paths.
The 11 AMD64 PEs are not ARM64 binaries and must not be disassembled as AArch64.

## Encoding-only screen

A separate executable-section encoding screen covered the ARM64 target set.
It found 279 paths with candidate encodings, representing 237 unique SHA-256
payloads after deduplication. Those paths contain 776 atomic-memory-operation
(amo) words and 1,977 CAS-class words (2,753 candidate words total).

These are encoding candidates, not confirmed instructions. Executable sections
can contain literal pools, jump tables, or mixed-ISA ARM64EC data. The counts
are useful to prioritize disassembly, not to declare 2,753 real LSE
instructions.

## Mnemonic disassembly results and limits

The section-level LLVM disassembly pass completed 453 of 476 candidate
executable sections. Those completed sections produced 271 LSE mnemonic hits.
The remaining 23 sections were not fully classified by that pass: 21 timed out
and 2 returned output that the first parser could not decode as UTF-8. Some
ARM64X/ARM64EC PE sections contain interleaved x86-64 code; their instruction
ranges must be distinguished before assigning every byte sequence to AArch64.

A separate complete .text disassembly of the ARM64 FEX DLL
files/lib/wine/aarch64-windows/libwow64fex.dll completed successfully and
reported 305 LSE mnemonic hits. One directly confirmed example is:

    ; file: libwow64fex.dll (PE machine 0xAA64)
    ; .text virtual address: 0x180003578
    180003570: add      x8, x22, #0x8
    180003574: mov      w9, #-1
    180003578: ldaddal  w9, w8, [x8]
    18000357c: cbnz     w8, 0x1800035e0

This instruction appears in an ordinary executable code path, with no local
HWCAP dispatch/LL-SC fallback around that instruction. It is a real LSE
instruction in the shipped FEX host DLL and is a potential SIGILL site on a
CPU without FEAT_LSE. The complete caller path was not proven here, so a higher-
level guard is not ruled out. Until that is demonstrated or the DLL is rebuilt
and rescanned, keep runtime LSE emulation enabled.

Other notable .text mnemonic counts in completed sections:

| Module | Hits | Interpretation/status |
|---|---:|---|
| lsteamclient.so | 100 | Several sampled sequences look like compiler outlined-atomic helpers; all sites still need triage before calling them safe. |
| ntdll.so | 6 | Sampled sequences have a feature-byte check, a branch to LL/SC fallback, then the LSE helper path. |
| winebus.so | 3 | Sampled sequences have the outlined-helper pattern above. |
| wineserver | 4 | Sampled CAS helper pairs have an LL/SC fallback pattern; retain as mnemonic hits, not yet fully audited function-by-function. |
| libexecshim.so | 5 | Sampled sequences are compiler-generated outlined helpers with a runtime feature check and LL/SC fallback. |
| libfakeinput.so | 13 | Candidate helpers require the same call-site/feature-dispatch review. |
| libVkLayer_droiddeck_gpuload.so | 4 | Sampled outlined helper sequences. |
| libVkLayer_FROG_gamescope_wsi_aarch64.so | 5 | Sampled outlined helper sequences. |

Outlined helpers are not equivalent to an unconditional LSE requirement: a
correct helper tests runtime HWCAP and branches to LL/SC on a CPU without
FEAT_LSE. The presence of the mnemonic alone is not enough to fail such a
binary. Conversely, the direct FEX DLL site above is not cleared by evidence
from other modules' outlined helpers.

The emulator library files/runtime/preload/liblse_emu.so had no LSE mnemonics
in its .text; the Bionic build's dedicated disassembly gate also passed. That
only validates the emulator binary itself.

## ARM64EC / AMD64 classification correction

libarm64ecfex.dll is PE machine 0x8664 in r36. It is an AMD64/ARM64EC hybrid
image and must not be counted as an ordinary AArch64 PE. LLVM 17 may
nevertheless print architecture: aarch64 for some hybrid images, so the
scanner now checks the PE COFF Machine field before calling objdump:

- 0xAA64: scan as ARM64.
- 0x8664: skip as AMD64/ARM64EC hybrid for the AArch64 LSE pass.
- Other machine values: skip unless a separate architecture-aware policy is
  implemented.

The A scanner and test fixture were updated accordingly. The B branch contains
the same corrected files, and QEMU run
https://github.com/certier/DroidDeck/actions/runs/48569444755 passed on B
head bed85ff09dca3a7817cbd699b2fd922fbd570356.

## What this means for Track 2

The r36 build script still downloads the pinned Proton/Wine WCP and FEX WCP;
it does not rebuild those source trees. The r36 artifact is therefore not an
LSE-free Proton/FEX baseline. The direct FEX DLL finding above confirms that a
source-built FEX replacement must be tested before the runtime emulator can
be considered optional.

Relevant source-build findings for Agent B:

1. FEX source FEX-2611.1 has TUNE_CPU=native as its CMake default. Its arm64
   configure path can derive a CPU name from the build runner's /proc/cpuinfo;
   this makes the build configuration runner-dependent.
2. The existing Nightlies fexcore-gn8.yml pins FEX 2611.1 and GameNative gn-8,
   but its CMake invocation does not set an explicit ARMv8 baseline or disable
   native tuning.
3. The first source-build experiment should explicitly set TUNE_CPU=none and
   pass -march=armv8-a -mno-outline-atomics through both CMAKE_C_FLAGS and
   CMAKE_CXX_FLAGS for the FEX ARM64/ARM64EC builds. Apply the equivalent
   baseline to the Android NDK UnixLib build. This is a build experiment, not
   yet a proven final recipe.
4. Keep the FEX JIT's runtime HostFeatures.SupportsAtomics dispatch intact:
   its source has LSE JIT emission in the feature-true branch and LL/SC
   emission in the fallback branch. The goal is to remove unconditional LSE
   from the native FEX host binaries, not to remove correct runtime JIT
   feature dispatch.
5. Wine/Proton ARM64EC and AArch64 targets also need explicit baseline
   CFLAGS/CXXFLAGS/CROSSCFLAGS in their source-build configuration. The
   current pinned Wine WCP has not been rebuilt.

## Verdict

r36 is a CI-tested diagnostic candidate, not an LSE-free compatibility
release and not phone-validated. Keep r104 installed as rollback. Select r36
explicitly only for a controlled device test. Runtime LSE emulation remains
required until the FEX/Wine source-built outputs pass a complete architecture-
aware audit and the device confirms process-level preload and signal handling.

This audit is deliberately partial at the mnemonic level: do not advertise
the 271-section result or 305 FEX DLL hits as a completed full-tool
disassembly. The outstanding timeout/mixed-ISA sections still require an
architecture-aware second pass.
