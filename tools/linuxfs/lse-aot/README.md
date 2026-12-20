# lse-aot

Ahead-of-time ARMv8.1 LSE and `LDAPR` rewriter for ARMv8.0-A (Cortex-A53/A57/A72/A73,
Kryo 260) ELF64 binaries.

Compared to runtime `LD_PRELOAD` trapping with `liblse_emu.so`:

- **No `SIGILL` traps** for rewritten binaries (works under strict `seccomp` and static binaries).
- **In-place `LDAPR[B|H]` -> `LDAR[B|H]` lowering** (single instruction, zero stub/branch/`isb`).
- **Adjacent `PT_LOAD` (`RX`) stub segment** (relocates `Phdr` table and updates `PT_PHDR` so stubs stay inside the +-128 MiB branch limit of `.text`).
- **Contended `YIELD` backoff** on the cold LL/SC retry path (zero extra cycles when uncontended; reduces cross-cluster bus saturation on big.LITTLE chips such as Kryo 260 Gold/Silver).
- **Full invariant coverage**: preserves `NZCV` across min/max stubs, stores back loaded pairs on `CASP` mismatch, handles SP-based (`Rn == 31`) sites, and respects `$x`/`$d` ELF mapping symbols when present.

## Usage

```sh
lse-aot --scan [--json] <input.elf>
lse-aot [--in-place-only] [--no-yield] [--require-maps] <input.elf> <output.elf>
```
