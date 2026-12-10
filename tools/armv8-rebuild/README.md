# ARMv8.0 Proton / Wine / FEX rebuild (Track 2)

Owner: Agent B. Status: **recipe + pins recorded**. No rebuilt WCP exists in this fork yet.

## Why a rebuild is a separate artifact

`tools/bionic-runtime/build.sh` does not compile Wine, FEX, DXVK, or
VKD3D. It downloads them (pins verified on `b/lse-startup-log`):

| Component | Pin |
| --- | --- |
| Proton/Wine layer | `The412Banner/proton-wine` release `build-bionic-layers-20261203-ogxbox`, file `DroidDeck-proton-11.0-14.1-arm64ec.wcp`, sha256 `a779747c880c64bacc0171cf26822f3398eaf32f0b214bca3448a95bf4127a90` |
| FEX | `The412Banner/Nightlies` `FEXCore-2611.1-unix.wcp`, sha256 `caca997e5e077feb5d9b7cf0f2c680cd93b442278903e3f3e7b1bd9cd544770c` |
| DXVK | `dxvk-gplasync-2.4.1-1-pre-reg-linux.wcp` (sha in `build.sh`) |
| VKD3D-Proton | `DD-vkd3d-proton-arm64ec-3.1.wcp` from DroidDeck-Components |

Changing `-march` in `build.sh` only affects the small bionic preload
objects (`liblse_emu.so`, execshim, gstag). It does not remove LSE from
`ntdll.so`, `wineserver`, or FEX.

## Source trees to rebuild

1. **Wine / DroidDeck-Proton layer**: `The412Banner/proton-wine` branch that produced the layer above (release notes list `proton_11.14.1-DroidDeck` / related). Build system: Android NDK + llvm-mingw arm64ec scripts under that tree’s CI (`.github/workflows` on the upstream build). Inject flags via Wine’s `aarch64_CFLAGS` / `arm64ec_CFLAGS` (configure.ac) or the NDK toolchain file used by that workflow.
2. **FEX**: source behind `FEXCore-2611.1` nightlies; CMake `TUNE_ARCH` / `TUNE_CPU` (A57 baseline reference builds exist). Must rebuild both unix `.so` and PE `0xAA64` windows modules (`libwow64fex.dll`). Skip PE `0x8664` modules (`libarm64ecfex.dll`) for AArch64 LSE gates.
3. **DXVK / VKD3D**: only if audit shows LSE in their native AArch64 pieces; typically they are x86 under FEX or pure HLSL — verify before a full rebuild.

## Flags

Preferred experiment, one binary for v8.0 and later:

- `-march=armv8-a -moutline-atomics` for Wine, FEX host code, and bionic-side unix libraries.

Outline atomics emit a runtime check (HWCAP_ATOMICS) and a call to a
LL/SC helper on v8.0. That helper must itself be built without inline
LSE. compiler-rt’s `lse.S` does this with an ifunc; a build that inlines
`cas`/`swp`/`ldadd` is still a failure.

Fallback if outline helpers misbehave on bionic:

- `-march=armv8-a -mno-outline-atomics` (LL/SC only). Slower on CPUs that
  have LSE. Keep it selectable; never a silent replacement of r104.

## CI shape

1. Job `wine-armv8a`: configure the proton-wine tree that produced the
   current layer, with the flag set above. Cache `ccache` by the flag
   string and the upstream git sha. Expect multi-hour runtime; split
   Wine then FEX rather than one monolithic job.
2. Job `fex-armv8a`: same flags for unix + `0xAA64` PE modules.
3. Gate every AArch64 ELF and PE `0xAA64` image with:
   - `python3 tools/bionic-runtime/check_armv8_a.py --objdump llvm-objdump <tree>`
   - optional second opinion: `python3 tools/armv8-rebuild/scan_lse_text.py <tree>`
4. Package as a **new** compat-tool name (e.g. `DroidDeck-Bionic-14.1-armv8a-rN`).
   Do not replace `DroidDeck-Bionic-14.1-r104` or diagnostic r36.

## What remains true without Track 2

Runtime preload (Track 1) remains required for the downloaded layer.
See r25 mnemonic audit: confirmed LSE in `ntdll.so`, `winebus.so`,
`libwow64fex.dll`. Track 2 does not retire Track 1.
