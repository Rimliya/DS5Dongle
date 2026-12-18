"""Exercise the M1 code with the SDK's TinyUSB device core and a memory-only DCD."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SDK = Path(os.environ.get("PICO_SDK_PATH", ROOT / ".deps" / "pico-sdk")).resolve()
USB = SDK / "lib" / "tinyusb" / "src"


class GIPTests(unittest.TestCase):
    def test_usb(self):
        if not (USB / "device" / "usbd.c").is_file():
            self.skipTest("set PICO_SDK_PATH to the SDK with upstream's pinned TinyUSB")
        with tempfile.TemporaryDirectory() as tmp:
            shared = ["-O2", "-DCFG_TUSB_MCU=OPT_MCU_NONE", "-DTUP_DCD_ENDPOINT_MAX=16",
                      "-DCFG_TUSB_OS=OPT_OS_NONE", "-I", str(ROOT / "src" / "gip"),
                      "-isystem", str(USB)]
            objects = []
            for name in ("tusb.c", "common/tusb_fifo.c", "device/usbd.c"):
                obj = Path(tmp) / (Path(name).stem + ".o")
                subprocess.run(["gcc", "-std=c11", *shared, "-c", USB / name, "-o", obj], check=True)
                objects.append(obj)
            exe = Path(tmp) / "gip-test.exe"
            subprocess.run(["g++", "-std=c++20", *shared, "-Wall", "-Wextra", "-Werror",
                            ROOT / "tests" / "gip_test.cpp", ROOT / "src/gip/usb.cpp",
                            ROOT / "src/gip/protocol.cpp", *objects, "-o", exe], check=True)
            subprocess.run([exe], check=True, timeout=15)


if __name__ == "__main__":
    unittest.main()
