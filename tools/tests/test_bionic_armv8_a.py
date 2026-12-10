import subprocess
import sys
import unittest
from unittest.mock import patch
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bionic-runtime"))
from check_armv8_a import (architecture_from_header, is_aarch64_architecture,
                           parse_lse_instructions, run_objdump)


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


    def test_run_objdump_skips_amd64_before_disassembly(self):
        header = "sample.dll: file format coff-x86-64\\narchitecture: i386:x86-64"
        completed = subprocess.CompletedProcess(
            ["llvm-objdump", "-f", "sample.dll"], 0, header, ""
        )
        with patch("check_armv8_a.subprocess.run", return_value=completed) as run:
            self.assertIsNone(run_objdump("llvm-objdump", Path("sample.dll")))
            self.assertEqual(run.call_count, 1)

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
