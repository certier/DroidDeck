import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bionic-runtime"))
from check_armv8_a import (architecture_from_header, is_aarch64_architecture,
                           is_aarch64_module, parse_lse_instructions, run_objdump)


class Armv8BaselineOpcodeTest(unittest.TestCase):

    def test_aarch64_elf_and_arm64_pe_architectures_are_selected(self):
        elf = "sample.so: file format elf64-littleaarch64\narchitecture: aarch64"
        pe = "sample.dll: file format coff-arm64\narchitecture: arm64"
        self.assertEqual(architecture_from_header(elf), "aarch64")
        self.assertEqual(architecture_from_header(pe), "arm64")
        self.assertTrue(is_aarch64_architecture("aarch64"))
        self.assertTrue(is_aarch64_architecture("arm64"))

    def test_amd64_pe_and_x86_64_elf_are_skipped(self):
        amd64_pe = "sample.dll: file format coff-x86-64\narchitecture: i386:x86-64"
        x86_elf = "sample.so: file format elf64-x86-64\narchitecture: i386:x86-64"
        self.assertEqual(architecture_from_header(amd64_pe), "i386:x86-64")
        self.assertEqual(architecture_from_header(x86_elf), "i386:x86-64")
        self.assertFalse(is_aarch64_architecture("i386:x86-64"))


    @staticmethod
    def make_pe(path, machine):
        image = bytearray(0x86)
        image[:2] = b"MZ"
        struct.pack_into("<I", image, 0x3C, 0x80)
        image[0x80:0x84] = b"PE\0\0"
        struct.pack_into("<H", image, 0x84, machine)
        path.write_bytes(image)
        return path

    def test_pe_machine_field_is_authoritative_for_aarch64(self):
        with tempfile.TemporaryDirectory() as directory:
            amd64 = self.make_pe(Path(directory) / "arm64ec-hybrid.dll", 0x8664)
            arm64 = self.make_pe(Path(directory) / "arm64.dll", 0xAA64)
            self.assertFalse(is_aarch64_module(amd64))
            self.assertTrue(is_aarch64_module(arm64))

    def test_arm64ec_and_arm64x_pe_are_not_treated_as_pure_arm64(self):
        with tempfile.TemporaryDirectory() as directory:
            arm64ec = self.make_pe(Path(directory) / "arm64ec.dll", 0xA641)
            arm64x = self.make_pe(Path(directory) / "arm64x.dll", 0xA64E)
            self.assertFalse(is_aarch64_module(arm64ec))
            self.assertFalse(is_aarch64_module(arm64x))

    def test_run_objdump_skips_amd64_pe_before_trusting_llvm_label(self):
        # llvm-objdump 17 can label this class of 0x8664 hybrid PE as
        # architecture:aarch64 due to ARM64EC metadata. Never invoke it.
        with tempfile.TemporaryDirectory() as directory:
            amd64 = self.make_pe(Path(directory) / "libarm64ecfex.dll", 0x8664)
            with patch("check_armv8_a.subprocess.run") as run:
                self.assertIsNone(run_objdump("llvm-objdump", amd64))
                run.assert_not_called()

    def test_objdump_header_without_architecture_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "did not report an architecture"):
            architecture_from_header("sample.dll: file format coff-x86-64")

    def test_all_lse_atomic_families_and_aliases_are_rejected(self):
        mnemonics = [
            "cas", "casa", "casal", "casl", "casp", "caspa", "caspal", "caspl",
            "swp", "swpa", "swpal", "swpl",
            "ldadd", "ldadda", "ldaddal", "ldaddl",
            "ldclr", "ldeor", "ldset", "ldsmax", "ldsmin", "ldumax", "ldumin",
            "stadd", "staddl", "staddal", "stclr", "steor", "stset",
            "stsmax", "stsmin", "stumax", "stumin",
        ]
        disassembly = "\n".join(
            f"  {index * 4:08x}: c89ffc20  {mnemonic} x0, x1, [x2]"
            for index, mnemonic in enumerate(mnemonics)
        )
        found = parse_lse_instructions(disassembly)
        self.assertEqual([mnemonic for _, mnemonic in found], mnemonics)

    def test_non_lse_instructions_are_accepted(self):
        disassembly = """\
00000000:  aa0103e0  mov x0, x1
00000004:  885f7c20  ldxr w0, [x1]
00000008:  88027c20  stxr w2, w0, [x1]
0000000c:  d65f03c0  ret
"""
        self.assertEqual(parse_lse_instructions(disassembly), [])

    def test_byte_oriented_objdump_output_is_parsed(self):
        disassembly = "00000010: 20 fc 9f c8  ldaddal x0, x1, [x2]"
        self.assertEqual(parse_lse_instructions(disassembly), [(1, "ldaddal")])


if __name__ == "__main__":
    unittest.main()
