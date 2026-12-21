"""Host tests for the real, hardware-independent Pico input path."""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class InputTests(unittest.TestCase):
    def test_axes_and_remap(self):
        with tempfile.TemporaryDirectory() as tmp:
            test = Path(tmp) / "input.exe"
            subprocess.run(["g++", "-std=c++20", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", ROOT/"src", ROOT/"tests/gip_input_test.cpp",
                            ROOT/"src/gip/input.cpp", "-o", test], check=True)
            subprocess.run([test], timeout=10, check=True)


if __name__ == "__main__":
    unittest.main()
