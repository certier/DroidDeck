# ARMv8.0 Proton / Wine / FEX rebuild (Track 2)

Owner: Agent B. Status: recipe only. No rebuilt WCP exists yet.

## Why a rebuild is a separate artifact

`tools/bionic-runtime/build.sh` does not compile Wine, FEX, DXVK, or
VKD3D. It downloads them:

- Proton/Wine layer: `The412Banner/proton-wine` release
  `build-bionic-layers-20261203-ogxbox`, file
  `DroidDeck-proton-11.0-14.1-arm64ec.wcp`, pinned sha256 in `build.sh`
  (`LAYER_SHA256`). That pin was verified by reading `build.sh` on
  `armv8.0-support` at `7e6c179`.
- FEX unix/windows libraries, DXVK, and VKD3D-Proton are copied from
  the other pinned URLs in the same script.

Changing `-march` in `build.sh` only affects the small bionic preload
objects (`liblse_emu.so`, execshim, gstag). It does not remove LSE from
`ntdll.so`, `wineserver`, or FEX.

## Flags to use when a source build is added

Preferred experiment, one binary for v8.0 and later:

- `-march=armv8-a -moutline-atomics` for Wine, FEX host code, and the
  bionic-side unix libraries.

Outline atomics emit a runtime check (HWCAP_ATOMICS) and a call to a
LL/SC helper on v8.0. That helper must itself be built without inline
LSE. compiler-rt's `lse.S` does this with an ifunc; a build that inlines
`cas`/`swp`/`ldadd` is still a failure.

Fallback experiment if outline helpers misbehave on bionic:

- `-march=armv8-a -mno-outline-atomics` (LL/SC only). Slower on CPUs that
  have LSE. Keep it selectable, not a silent replacement of r104.

Do not ship either until `scan_lse_text.py` plus an `llvm-objdump -d`
mnemonic gate are both clean on the new tree. `check_armv8_a.py` aborts
when objdump does not identify a file as AArch64, so it cannot be pointed
at a mixed WCP directory as written.

## CI shape (for Agent A to wire; this directory does not add a workflow)

1. Job `wine-armv8a`: configure the proton-wine tree that produced the
   current layer, with the flag set above. Cache `ccache` by the flag
   string and the upstream git sha. Time box: this job is expected to
   exceed a single short CI slot; split Wine then FEX rather than one
   monolithic job. UNVERIFIED against the actual proton-wine CI yaml
   (that tree is not vendored here).
2. Job `fex-armv8a`: same flags. The current r25 `libwow64fex.dll` is PE
   machine `0xAA64` and contains LSE. `libarm64ecfex.dll` in that same
   archive is PE machine `0x8664` (x86-64 under FEX). Do not run the
   AArch64 scanner on it.
3. Gate: `llvm-objdump -d` mnemonic reject, same regex already in
   `tools/bionic-runtime/build.sh`, on every AArch64 ELF and every PE
   `0xAA64` image. `scan_lse_text.py` is the second opinion for agents
   without a cross objdump. A mnemonic hit fails the job. An
   encoding-only hit must be triaged (literal pool vs real instruction)
   before it fails the job.
4. Package as a new compat-tool name. Do not replace
   `DroidDeck-Bionic-14.1-r104` or r25.

## What the r25 scan already proved

See `team/reviews/armv8.0-support-7e6c179.md`. Runtime preload remains
required for the downloaded layer. Track 2 does not retire Track 1.
