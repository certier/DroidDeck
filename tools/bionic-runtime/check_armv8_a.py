#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Fail when any supplied AArch64 ELF/PE module contains ARM LSE atomics.

Mixed directories are supported: non-AArch64 objects (including AMD64 PE
files) are skipped rather than decoded as AArch64 instructions.

Usage:
  python3 tools/bionic-runtime/check_armv8_a.py --objdump llvm-objdump \
      path/to/files/lib/wine/aarch64-unix \
      path/to/files/lib/wine/aarch64-windows \
      path/to/files/lib/wine/aarch64-unix/libwow64fex.so
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path
from typing import Iterable

# LSE atomic mnemonics and their acquire/release / size aliases:
# CAS, CASP, SWP, LD{ADD,CLR,EOR,SET,SMAX,SMIN,UMAX,UMIN},
# and ST aliases of the same RMW families.
LSE_MNEMONIC = re.compile(
    r"^(?:cas|casp|swp|ld(?:add|clr|eor|set|smax|smin|umax|umin)|"
    r"st(?:add|clr|eor|set|smax|smin|umax|umin))[a-z0-9]*$",
    re.IGNORECASE,
)

# llvm-objdump normally prints one 32-bit word before the mnemonic for AArch64.
# Accept byte-oriented output too, while avoiding address/label lines.
DISASSEMBLY_LINE = re.compile(
    r"^\s*([0-9a-f]+):\s+(?:[0-9a-f]{2,8}\s+)+([a-z][a-z0-9.]*)\b",
    re.IGNORECASE,
)


def parse_lse_instructions(disassembly: str) -> list[tuple[int, str]]:
    """Return (line number, mnemonic) for LSE atomic instructions."""
    found: list[tuple[int, str]] = []
    for line_number, line in enumerate(disassembly.splitlines(), 1):
        match = DISASSEMBLY_LINE.match(line)
        if match and LSE_MNEMONIC.fullmatch(match.group(2)):
            found.append((line_number, match.group(2).lower()))
    return found


def is_binary(path: Path) -> bool:
    try:
        with path.open("rb") as stream:
            magic = stream.read(4)
    except OSError:
        return False
    return magic.startswith(b"\x7fELF") or magic[:2] == b"MZ"


def modules_from(paths: Iterable[Path]) -> list[Path]:
    modules: list[Path] = []
    seen: set[Path] = set()
    for supplied in paths:
        if supplied.is_dir():
            candidates = sorted(p for p in supplied.rglob("*") if p.is_file())
        elif supplied.is_file():
            candidates = [supplied]
        else:
            raise FileNotFoundError(f"input does not exist: {supplied}")
        for candidate in candidates:
            resolved = candidate.resolve()
            if resolved not in seen and is_binary(candidate):
                seen.add(resolved)
                modules.append(candidate)
    if not modules:
        raise ValueError("no ELF or PE modules found in the supplied paths")
    return modules


def architecture_from_header(header: str) -> str:
    """Return the architecture token reported by objdump -f."""
    for line in header.splitlines():
        key, separator, value = line.partition(":")
        if separator and key.strip().lower() == "architecture":
            token = value.strip().split(",", 1)[0].split()
            if token:
                return token[0].lower()
    raise ValueError("objdump -f did not report an architecture")


def is_aarch64_architecture(architecture: str) -> bool:
    """Recognize AArch64/ARM64 without matching filenames or x86-64 names."""
    return architecture == "aarch64" or architecture.startswith("aarch64:") or architecture == "arm64"


def is_aarch64_module(module: Path) -> bool:
    """Check the file's ELF e_machine / PE Machine field before trusting objdump.

    Some hybrid AMD64 PE images are reported by llvm-objdump as AArch64
    because of their ARM64EC metadata. The PE COFF Machine field is the
    authoritative discriminator for this scan: only 0xAA64 is ARM64.
    """
    with module.open("rb") as stream:
        header = stream.read(64)
        if header.startswith(b"\\x7fELF"):
            if len(header) < 20 or header[4] != 2 or header[5] != 1:
                return False
            return int.from_bytes(header[18:20], "little") == 183
        if header[:2] != b"MZ" or len(header) < 64:
            return False
        pe_offset = int.from_bytes(header[0x3C:0x40], "little")
        stream.seek(pe_offset)
        pe_header = stream.read(6)
        if len(pe_header) < 6 or pe_header[:4] != b"PE\\0\\0":
            raise ValueError(f"{module}: invalid or truncated PE header")
        machine = int.from_bytes(pe_header[4:6], "little")
        return machine == 0xAA64


def run_objdump(objdump: str, module: Path) -> tuple[str, str] | None:
    # Check the binary header first. In particular, do not trust llvm-objdump's
    # "architecture: aarch64" label for a PE whose Machine field is 0x8664.
    if not is_aarch64_module(module):
        return None
    header = subprocess.run(
        [objdump, "-f", str(module)], check=False, capture_output=True, text=True
    )
    if header.returncode:
        raise RuntimeError(f"{objdump} -f {module} failed: {header.stderr.strip()}")
    try:
        architecture = architecture_from_header(header.stdout)
    except ValueError as error:
        raise RuntimeError(f"{module}: {error}") from error
    if not is_aarch64_architecture(architecture):
        raise RuntimeError(
            f"{module}: file header identifies AArch64 but {objdump} reports {architecture}"
        )
    result = subprocess.run(
        [objdump, "-d", str(module)], check=False, capture_output=True, text=True
    )
    if result.returncode:
        raise RuntimeError(f"{objdump} -d {module} failed: {result.stderr.strip()}")
    return architecture, result.stdout


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--objdump", default="llvm-objdump", help="LLVM or GNU objdump executable")
    parser.add_argument("paths", nargs="+", type=Path, help="AArch64 module files or directories")
    args = parser.parse_args(argv)

    try:
        modules = modules_from(args.paths)
        failures: list[tuple[Path, int, str]] = []
        skipped_non_aarch64 = 0
        checked_aarch64 = 0
        for module in modules:
            disassembled = run_objdump(args.objdump, module)
            if disassembled is None:
                skipped_non_aarch64 += 1
                continue
            checked_aarch64 += 1
            _, disassembly = disassembled
            failures.extend((module, line, mnemonic)
                            for line, mnemonic in parse_lse_instructions(disassembly))
        if checked_aarch64 == 0:
            raise ValueError("no AArch64 ELF or PE modules found in the supplied paths")
    except (FileNotFoundError, OSError, RuntimeError, ValueError) as error:
        print(f"armv8.0-check: error: {error}", file=sys.stderr)
        return 2

    if failures:
        for module, line, mnemonic in failures:
            print(f"{module}: disassembly line {line}: forbidden {mnemonic}")
        print(f"armv8.0-check: FAILED ({len(failures)} LSE instruction(s))", file=sys.stderr)
        return 1

    print(
        "armv8.0-check: PASS "
        f"({checked_aarch64} AArch64 module(s), no LSE atomics found; "
        f"skipped {skipped_non_aarch64} non-AArch64 module(s))"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
