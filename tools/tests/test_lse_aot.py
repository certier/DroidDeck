import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


TOOLS = Path(__file__).resolve().parents[1]
SYSROOT = Path("/usr/aarch64-linux-gnu")


def toolchain():
    if not (shutil.which("aarch64-linux-gnu-gcc") and shutil.which("qemu-aarch64") and SYSROOT.is_dir()):
        if os.environ.get("CI"):
            raise AssertionError("CI must install gcc-aarch64-linux-gnu, libc6-dev-arm64-cross and qemu-user")
        raise unittest.SkipTest("needs aarch64-linux-gnu-gcc, libc6-dev-arm64-cross and qemu-user")


class LseAotTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        toolchain()
        cls.tmp = tempfile.TemporaryDirectory(prefix="droiddeck-lse-aot-")
        out = Path(cls.tmp.name)
        cls.aot_host = out / "lse-aot-host"
        subprocess.run(["bash", str(TOOLS / "linuxfs/lse-aot/build.sh"), "--host", str(cls.aot_host)], check=True)
        subprocess.run(["bash", str(TOOLS / "linuxfs/lse-aot/build.sh"), str(out)], check=True)
        cls.aot_aarch64 = out / "usr/local/bin/lse-aot"
        cls.orig = out / "lse-test-orig"
        subprocess.run(
            ["aarch64-linux-gnu-gcc", "-O1", "-march=armv8.1-a", "-Wall", "-Wextra", "-Werror", "-pthread",
             str(Path(__file__).with_name("lse_emu_test.c")), "-o", str(cls.orig)],
            check=True,
        )
        cls.rewritten = out / "lse-test-aot"
        cls.rewritten_noyield = out / "lse-test-aot-noyield"
        cls.inplace = out / "lse-test-inplace"
        subprocess.run([str(cls.aot_host), str(cls.orig), str(cls.rewritten)], check=True)
        subprocess.run([str(cls.aot_host), "--no-yield", str(cls.orig), str(cls.rewritten_noyield)], check=True)
        subprocess.run([str(cls.aot_host), "--in-place-only", str(cls.orig), str(cls.inplace)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_on(self, cpu, program, threads=4):
        return subprocess.run(
            ["qemu-aarch64", "-cpu", cpu, "-L", str(SYSROOT), str(program), str(threads)],
            capture_output=True, text=True, timeout=120,
        )

    def test_original_faults_on_armv8_0(self):
        result = self.run_on("cortex-a57", self.orig)
        self.assertEqual(result.returncode, -4, result.stdout + result.stderr)

    def test_scan_reports_all_families(self):
        res = subprocess.run([str(self.aot_host), "--scan", "--json", str(self.orig)],
                             capture_output=True, text=True, check=True)
        report = json.loads(res.stdout)
        self.assertGreater(report["ldapr"], 0)
        self.assertGreater(report["ldop"], 0)
        self.assertGreater(report["minmax"], 0)
        self.assertGreater(report["swp"], 0)
        self.assertGreater(report["cas"], 0)
        self.assertGreater(report["casp"], 0)
        self.assertEqual(report["in_place"], report["ldapr"])

    def test_rewritten_runs_without_preload_on_armv8_0_single_thread(self):
        result = self.run_on("cortex-a57", self.rewritten, threads=1)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("lse ok", result.stdout)

    def test_rewritten_runs_without_preload_on_armv8_0_multithread(self):
        result = self.run_on("cortex-a57", self.rewritten, threads=4)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("lse ok", result.stdout)

    def test_rewritten_no_yield_runs_on_armv8_0(self):
        result = self.run_on("cortex-a57", self.rewritten_noyield, threads=4)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("lse ok", result.stdout)

    def test_in_place_only_lowers_ldapr_without_growing_file(self):
        self.assertEqual(self.inplace.stat().st_size, self.orig.stat().st_size)
        scan = json.loads(subprocess.run(
            [str(self.aot_host), "--scan", "--json", str(self.inplace)],
            capture_output=True, text=True, check=True,
        ).stdout)
        self.assertEqual(scan["ldapr"], 0)
        self.assertGreater(scan["stubs"], 0)

    def test_aarch64_rewriter_runs_on_armv8_0_cpu(self):
        out_bin = Path(self.tmp.name) / "lse-test-by-arm80"
        res = subprocess.run(
            ["qemu-aarch64", "-cpu", "cortex-a57", "-L", str(SYSROOT),
             str(self.aot_aarch64), str(self.orig), str(out_bin)],
            capture_output=True, text=True, timeout=120,
        )
        self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
        run_res = self.run_on("cortex-a57", out_bin, threads=4)
        self.assertEqual(run_res.returncode, 0, run_res.stdout + run_res.stderr)
        self.assertIn("lse ok", run_res.stdout)


if __name__ == "__main__":
    unittest.main()
