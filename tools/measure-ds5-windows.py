# SPDX-License-Identifier: MIT
"""Bounded, read-only HID timing check on Windows. No writes to the controller."""
import argparse
import ctypes as c
from ctypes import wintypes as w
from datetime import datetime
import re
import sys
import time
import uuid


def measure(seconds):
    if sys.platform != "win32" or not 1 <= seconds <= 60:
        raise SystemExit("Use Windows with --seconds 1..60")
    cm = c.WinDLL("cfgmgr32", use_last_error=True)
    k = c.WinDLL("kernel32", use_last_error=True)
    guid = (c.c_ubyte * 16).from_buffer_copy(uuid.UUID("4d1e55b2-f16f-11cf-88cb-001111000030").bytes_le)
    n = w.ULONG()
    if cm.CM_Get_Device_Interface_List_SizeW(c.byref(n), guid, None, 0):
        raise SystemExit("Cannot query HID interface list")
    paths = c.create_unicode_buffer(n.value)
    if cm.CM_Get_Device_Interface_ListW(guid, None, paths, n.value, 0):
        raise SystemExit("HID list changed or inaccessible")
    devices = [s for s in paths[:].split("\0")
               if re.search(r"(?i)#vid_054c&pid_(0ce6|0df2)&mi_03(?:&col01)?#", s)]
    if len(devices) != 1:
        raise SystemExit(f"Expected one native DS5/Edge gamepad at MI_03. Found {len(devices)}.")

    class Overlapped(c.Structure):
        _fields_ = [("internal", c.c_size_t), ("length", c.c_size_t), ("offset", w.DWORD),
                    ("high", w.DWORD), ("event", w.HANDLE)]

    ptr = c.c_void_p
    k.CreateFileW.argtypes = (w.LPCWSTR, w.DWORD, w.DWORD, ptr, w.DWORD, w.DWORD, w.HANDLE)
    k.CreateFileW.restype = w.HANDLE
    k.CloseHandle.argtypes = (w.HANDLE,)
    k.ReadFile.argtypes = (w.HANDLE, ptr, w.DWORD, ptr, ptr)
    k.GetOverlappedResultEx.argtypes = (w.HANDLE, ptr, ptr, w.DWORD, w.BOOL)
    k.CancelIoEx.argtypes = (w.HANDLE, ptr)
    # One outstanding read on a dedicated file handle, so no separate event.
    h = k.CreateFileW(devices[0], 0x80000000, 3, None, 3, 0x40000000, None)
    if h == ptr(-1).value:
        raise c.WinError(c.get_last_error())
    print(datetime.now().astimezone().isoformat(), "Native MI_03 interrupt IN / user-mode delivery")
    buf = (c.c_ubyte * 64)()
    op = Overlapped()
    size = w.DWORD()
    times = []
    sensor_changes = 0
    previous = None
    try:
        warm = time.perf_counter_ns() + 500_000_000
        finish = warm + seconds * 1_000_000_000
        while True:
            if not k.ReadFile(h, buf, len(buf), None, c.byref(op)) and c.get_last_error() != 997:
                raise c.WinError(c.get_last_error())
            if not k.GetOverlappedResultEx(h, c.byref(op), c.byref(size), 500, False):
                err = c.get_last_error()
                k.CancelIoEx(h, c.byref(op))
                k.GetOverlappedResultEx(h, c.byref(op), c.byref(size), 500, False)
                raise c.WinError(err)
            now = time.perf_counter_ns()
            if size.value != 64 or buf[0] != 1:
                raise SystemExit("Unexpected HID report size or ID")
            if now < warm:
                continue
            stamp = int.from_bytes(buf[28:32], "little")
            if previous is not None and previous != stamp:
                sensor_changes += 1
            previous = stamp
            times.append(now)
            if now >= finish:
                break
    finally:
        k.CloseHandle(h)
    if len(times) < 2:
        raise SystemExit("Insufficient samples")
    duration = (times[-1] - times[0]) / 1e9
    gaps = sorted((b - a) / 1e6 for a, b in zip(times, times[1:]))
    print(f"64-byte ID 01 reports {len(times)} over {duration:.4f} s = {len(gaps)/duration:.2f} Hz")
    print(f"SensorTimestamp changes {sensor_changes} = {sensor_changes/duration:.2f} Hz")
    print("Read gaps in ms", " ".join(f"p{p}={gaps[round((len(gaps)-1)*p/100)]:.3f}"
                                      for p in (50, 95, 99, 100)))
    print("Includes Windows scheduling and buffering. Neither a USB bus trace nor a latency measurement.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seconds", default=10, type=int)
    measure(parser.parse_args().seconds)
