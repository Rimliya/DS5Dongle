"""Exercise the dual-profile image with real TinyUSB HID, audio and vendor classes."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
SDK = Path(os.environ.get("PICO_SDK_PATH", ROOT / ".deps/pico-sdk")).resolve()
USB = SDK / "lib/tinyusb/src"


class DualProfileTests(unittest.TestCase):
    def test_usb_switch(self):
        if not (USB / "device/usbd.c").is_file():
            self.skipTest("set PICO_SDK_PATH to the SDK with the pinned TinyUSB")
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            for name in ("bsp/board_api.h", "pico/sync.h", "pico/time.h", "pico/rand.h",
                         "pico/unique_id.h", "pico/cyw43_arch.h", "btstack_run_loop.h",
                         "btstack_util.h", "resample.h", "hardware/clocks.h",
                         "hardware/vreg.h", "hardware/watchdog.h", "pico/btstack_flash_bank.h",
                         "hardware/flash.h", "hardware/sync.h", "pico/flash.h"):
                path = work / name
                path.parent.mkdir(exist_ok=True)
                path.touch()
            (work / "pico/platform").mkdir()
            (work / "pico/platform/sections.h").write_text(
                "#define __not_in_flash_func(name) name\n#define __not_in_flash(name)\n")
            names = sorted(set(re.findall(r"case (HCI_\w+):", (SRC / "utils.h").read_text(encoding="utf8"))))
            (work / "hci_cmd.h").write_text("enum { " + ",".join(names) + " };\n")
            stage = int(os.environ.get("DS5_GIP_STAGE", "4"))
            shared = ["-O1", "-DDS5_GIP_M2=1", f"-DDS5_GIP_STAGE={stage}", "-DENABLE_WAKE_HID", "-DSYS_CLOCK_KHZ=150000",
                      "-DCFG_TUSB_MCU=OPT_MCU_NONE", "-DTUP_DCD_ENDPOINT_MAX=16",
                      "-DCFG_TUSB_OS=OPT_OS_NONE",
                      '-DPICO_PROGRAM_VERSION_STRING="test-gip-m2"',
                      "-I", str(work), "-I", str(SRC), "-isystem", str(USB)]
            objects = []
            for name in ("tusb.c", "common/tusb_fifo.c", "device/usbd.c", "class/hid/hid_device.c",
                         "class/vendor/vendor_device.c", "class/audio/audio_device.c"):
                obj = work / (Path(name).stem + ".o")
                subprocess.run(["gcc", "-std=c11", *shared, "-c", USB / name, "-o", obj], check=True)
                objects.append(obj)
            exe = work / "switch.exe"
            sources = [SRC / name for name in ("gip/mode.cpp", "gip/usb.cpp", "gip/protocol.cpp", "gip/rumble.cpp",
                       "gip/profiles.cpp", "gip/profile_flash.cpp", "gip/input.cpp",
                       "usb.cpp", "usb_descriptors.cpp", "wake.cpp", "cmd.cpp", "button_remap.cpp",
                       "button_utils.cpp", "button_shortcut.cpp", "touchpad_mouse.cpp")]
            subprocess.run(["g++", "-std=c++20", *shared, "-include", ROOT / "tests/m2_platform.h",
                            ROOT / "tests/gip_m2_test.cpp", *sources, *objects, "-o", exe], check=True)
            subprocess.run([exe], check=True, timeout=15)
            if os.environ.get("DS5_EXPORT_HOST") == "1":
                out = ROOT / "build/m4-work"
                out.mkdir(exist_ok=True, parents=True)
                shutil.copyfile(exe, out / f"stage{stage}-host.exe")


if __name__ == "__main__":
    unittest.main()
