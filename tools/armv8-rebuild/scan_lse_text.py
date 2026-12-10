#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Encoding scan of AArch64 executable sections for FEAT_LSE atomics.

This is an audit tool, not a mnemonic disassembler. It counts instruction
words in SHF_EXECINSTR (ELF) or IMAGE_SCN_MEM_EXECUTE (PE, machine 0xAA64)
whose encoding is in the allocated FEAT_LSE atomic or CAS/CASP space.

Limits, verified against the r25 WCP:
- Literal pools and jump tables inside an executable section are counted.
  A hit is not a mnemonic confirmation. CI still needs objdump -d for that.
- Non-AArch64 files are skipped, including PE machine 0x8664.
- v8.0 LDXR/STXR/LDAR/STLR are not counted.
- ARM64EC images mix x86-64 bytes into executable sections, so PE totals
  are an upper bound.

Reference encodings checked by --self-test:
  CAS  .inst 0x08a07c41 (compiler-rt lse.S)
  SWP  .inst 0x38208020 (compiler-rt lse.S)
  LDXR X0, [X1] = 0xc85f7c20 is not LSE
  LDAR X0, [X1] = 0xc8dffc20 is not LSE
"""
from __future__ import annotations

import argparse
import os
import struct
import sys
from pathlib import Path


def classify(word: int) -> str | None:
    # Atomic memory ops: bits[29:24]=0b111000, bit21=1, bits[11:10]=00.
    # o3:opc (bits 15:12) has all 16 values allocated (SWP is o3=1, opc=000).
    if ((word >> 24) & 0x3F) == 0x38 and ((word >> 21) & 1) == 1 and ((word >> 10) & 3) == 0:
        return "amo"
    # Exclusive group: bits[29:24]=0b001000.
    if ((word >> 24) & 0x3F) == 0x08:
        o2 = (word >> 23) & 1
        o1 = (word >> 21) & 1
        o0 = (word >> 15) & 1
        rs = (word >> 16) & 0x1F
        if o2 == 0 and o1 == 0:
            return None
        if o2 == 1 and o1 == 0 and o0 == 1 and rs == 31:
            return None
        if o1 == 1:
            return "cas"
    return None


def self_test() -> None:
    assert classify(0x08A07C41) == "cas"
    assert classify(0x38208020) == "amo"
    ldxr = (0b11 << 30) | (0b001000 << 24) | (1 << 22) | (31 << 16) | (31 << 10) | (1 << 5)
    assert classify(ldxr) is None and ldxr == 0xC85F7C20
    assert classify(0xC8DFFC20) is None
    swpal = 0x38208020 | (0b11 << 30) | (1 << 23) | (1 << 22) | (8 << 16) | (9 << 5) | 8
    assert classify(swpal) == "amo"


def elf_exec(data: bytes) -> list[tuple[int, int]] | None:
    if len(data) < 64 or data[:4] != b"\x7fELF" or data[4] != 2 or data[5] != 1:
        return None
    if struct.unpack_from("<H", data, 18)[0] != 183:
        return []
    shoff = struct.unpack_from("<Q", data, 40)[0]
    shentsize = struct.unpack_from("<H", data, 58)[0]
    shnum = struct.unpack_from("<H", data, 60)[0]
    ranges: list[tuple[int, int]] = []
    if shentsize < 64 or shnum == 0 or shoff + shnum * shentsize > len(data):
        return ranges
    for index in range(shnum):
        off = shoff + index * shentsize
        flags = struct.unpack_from("<Q", data, off + 8)[0]
        file_off = struct.unpack_from("<Q", data, off + 24)[0]
        size = struct.unpack_from("<Q", data, off + 32)[0]
        if (flags & 4) and size and file_off + size <= len(data):
            ranges.append((file_off, size))
    return ranges


def pe_exec(data: bytes) -> list[tuple[int, int]] | None:
    if len(data) < 0x80 or data[:2] != b"MZ":
        return None
    lfanew = struct.unpack_from("<I", data, 0x3C)[0]
    if lfanew + 24 > len(data) or data[lfanew:lfanew + 4] != b"PE\0\0":
        return None
    if struct.unpack_from("<H", data, lfanew + 4)[0] != 0xAA64:
        return []
    nsec = struct.unpack_from("<H", data, lfanew + 6)[0]
    opt = struct.unpack_from("<H", data, lfanew + 20)[0]
    sec = lfanew + 24 + opt
    ranges: list[tuple[int, int]] = []
    for index in range(nsec):
        off = sec + index * 40
        if off + 40 > len(data):
            break
        raw_size, raw = struct.unpack_from("<II", data, off + 16)
        chars = struct.unpack_from("<I", data, off + 36)[0]
        if (chars & 0x20000000) and raw_size and raw < len(data):
            ranges.append((raw, min(raw_size, len(data) - raw)))
    return ranges


def scan_file(path: Path) -> tuple[str, int, int] | None:
    data = path.read_bytes()
    kind = "elf"
    ranges = elf_exec(data)
    if ranges is None:
        kind = "pe"
        ranges = pe_exec(data)
    if not ranges:
        return None
    amo = cas = 0
    for start, size in ranges:
        pos = start + (4 - start % 4) % 4
        end = start + size
        while pos + 4 <= end:
            word = struct.unpack_from("<I", data, pos)[0]
            hit = classify(word)
            if hit == "amo":
                amo += 1
            elif hit == "cas":
                cas += 1
            pos += 4
    if amo or cas:
        return kind, amo, cas
    return None


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("paths", nargs="*", type=Path)
    args = parser.parse_args(argv)
    self_test()
    if args.self_test and not args.paths:
        print("self-test: PASS")
        return 0
    files: list[Path] = []
    for supplied in args.paths:
        if supplied.is_dir():
            for dirpath, _, names in os.walk(supplied):
                for name in names:
                    files.append(Path(dirpath) / name)
        elif supplied.is_file():
            files.append(supplied)
    hits = 0
    for path in files:
        try:
            result = scan_file(path)
        except OSError as error:
            print(f"error: {path}: {error}", file=sys.stderr)
            return 2
        if result:
            kind, amo, cas = result
            hits += 1
            print(f"{amo + cas:6} amo={amo:5} cas={cas:5} {kind} {path}")
    print(f"scan_lse_text: files_with_candidates={hits}")
    return 1 if hits else 0


if __name__ == "__main__":
    raise SystemExit(main())
