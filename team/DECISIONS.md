# Decisions

## 2026-12-10 Agent B: Track 2 does not start by editing build.sh -march

- Decision: the ARMv8.0 Wine/FEX rebuild is a new artifact, not a flag
  flip in `tools/bionic-runtime/build.sh`.
- Evidence: `build.sh` sets `LAYER_URL` to a prebuilt
  `The412Banner/proton-wine` `.wcp` and copies FEX/DXVK/VKD3D in. The
  `-march=armv8-a` line only compiles `liblse_emu.so`.
- Alternative rejected: pretending the existing WCP can be "fixed" by the
  opcode scanner. The scanner can only fail the job; it cannot rewrite
  the downloaded binaries.
- Preferred compile flag when the source job exists: `-moutline-atomics`
  with `-march=armv8-a`, gated by a mnemonic scan. `-mno-outline-atomics`
  stays the fallback experiment. Neither is built yet.

## 2026-12-10 Agent B: encoding scan is not a substitute for objdump

- Decision: `tools/armv8-rebuild/scan_lse_text.py` reports candidates.
  A candidate is not "contains LSE" unless objdump prints the mnemonic or
  the word is in straight-line code surrounded by real A64 instructions.
- Evidence: `liblse_emu.so` has 3 cas-class words, but the CI objdump
  gate for that exact artifact passed. `libpulse` PT_LOAD scans matched
  ASCII. Section-restricted scans removed those and left the Wine hits.

## 2026-12-10 Agent B: do not treat libarm64ecfex.dll as an AArch64 LSE source

- Decision: reject the "305 LSE instructions in libarm64ecfex.dll" claim
  for r25.
- Evidence: the file's PE machine field is `0x8664`. The AArch64 image is
  `libwow64fex.dll` (`0xAA64`). The unix stubs have no LSE candidates.
