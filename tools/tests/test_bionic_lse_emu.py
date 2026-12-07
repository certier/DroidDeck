import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "tools/bionic-runtime/build.sh"
LAUNCH = ROOT / "tools/bionic-runtime/tool/launch.sh"


class BionicLseEmulatorTest(unittest.TestCase):
    def test_bionic_runtime_builds_a_baseline_android_library(self):
        build = BUILD.read_text()
        self.assertIn('aarch64-linux-android', build)
        self.assertIn('-march=armv8-a -mno-outline-atomics', build)
        self.assertIn('"$ROOT/tools/linuxfs/lse-emu/lse_emu.c"', build)
        self.assertIn('"$PACK/preload/liblse_emu.so"', build)
        self.assertIn('"$TC/llvm-objdump" -d "$PACK/preload/liblse_emu.so"', build)
        self.assertIn('Bionic liblse_emu.so itself contains LSE instructions', build)
        self.assertIn('"$CC" -O2 -Wall "$HERE/gstag.c" -o "$PACK/bin/gstag"', build)

    def test_bionic_wine_preloads_the_emulator_before_other_hooks(self):
        launch = LAUNCH.read_text()
        self.assertIn('export LSE_EMU=1 LSE_EMU_PATCH=0 LSE_EMU_LOG=$LOG', launch)
        preload = next(line for line in launch.splitlines() if line.startswith('PRELOAD='))
        entries = preload.removeprefix('PRELOAD=').split(':')
        self.assertEqual('$PACK/preload/liblse_emu.so', entries[0])
        self.assertEqual('$PACK/preload/libexecshim.so', entries[1])
        self.assertIn('LSE emulator: enabled (trap-only)', launch)


if __name__ == "__main__":
    unittest.main()
