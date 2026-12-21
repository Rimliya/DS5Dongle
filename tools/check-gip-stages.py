"""Audit local Release images, not a device. Usage: python -B tools/check-gip-stages.py build/m4-work"""
from hashlib import sha256
from pathlib import Path
import re
import struct
import subprocess
import sys
import uuid

if not __debug__:
    raise SystemExit("Run this checker without -O.")


def metadata():
    guids = ["9776FF56-9BFD-4581-AD45-B645BBA526D6", "082E402C-07DF-45E1-A5AB-A3127AF197B5",
             "B8F31FE7-7386-40E9-A9F8-2F21263ACFB7", "7a34ce77-7de2-45c6-8ca4-0042c08bd94a"]

    def words(*v):
        return struct.pack("<"+"H"*len(v), *v)

    items = [b"\1"+words(1, 1), b"\0", bytes([4, 1, 2, 3, 4]), bytes([3, 1, 4, 5]),
             b"\1"+words(26)+b"Windows.Xbox.Input.Gamepad",
             b"\4"+b"".join(uuid.UUID(x).bytes_le for x in guids)]
    offsets = [22+len(b"".join(items[:i])) for i in range(len(items))]
    dev = words(22+sum(map(len, items)), *offsets, 0, 0, 0, 0)+b"".join(items)
    msg = b"\2"+b"".join(struct.pack("<HBHHB15x", 23, c, n, 1, f) for c, n, f in [(32,14,16),(9,9,8)])
    return words(16, 1, 0, 0, 0, 0, 0, 16+len(dev)+len(msg))+dev+msg


def check_uf2(uf2, raw):
    pages = (len(raw)+255)//256
    assert len(uf2) == 512*(pages+1)
    payload = bytearray()
    for i in range(pages+1):
        b = uf2[512*i:512*(i+1)]
        h = struct.unpack_from("<8I", b)
        assert h[:2] == (0x0a324655,0x9e5d5157) and struct.unpack_from("<I",b,508)[0] == 0x0ab16f30
        if not i:
            assert h[2:] == (0xa000,0x10ffff00,256,0,2,0xe48bff57)
            assert b[32:288] == bytes([239])*256 and struct.unpack_from("<I",b,288)[0] == 0x9957e304
        else:
            assert h[2:] == (0x2000,0x10000000+(i-1)*256,256,i-1,pages,0xe48bff59)
            payload.extend(b[32:288])
    assert payload == raw.ljust(pages*256,b"\0") and len(payload) <= 0x3fa000
    sp, reset = struct.unpack_from("<II", raw)
    assert sp == 0x20082000 and 0x10000000 < reset < 0x10000000+len(raw) and reset&1
    print(f"  PASS E10 prefix + {pages} ARM-S pages, BIN and vector table, padded end {0x10000000+len(payload):#x}")


def nm(*args):
    return subprocess.check_output(["arm-none-eabi-nm","-C",*args],text=True)


def check(base, label, stage):
    directory = base/label
    raw = (directory/"ds5-bridge.bin").read_bytes()
    uf2 = (directory/"ds5-bridge.uf2").read_bytes()
    print(f"{label}: {len(raw)} bytes BIN / {len(uf2)} bytes UF2\n  SHA256 {sha256(uf2).hexdigest()}")
    check_uf2(uf2,raw)
    table = nm("--defined-only",directory/"ds5-bridge.elf")
    symbols = {m[2]:int(m[1],16) for m in re.finditer(r"^([0-9a-f]+) [a-zA-Z] (.+)$",table,re.M)}
    assert symbols["__flash_binary_end"] == 0x10000000+len(raw)
    assert ("gip::" in table) == bool(stage)
    assert ("profiles::" in table) == (stage >= 2)
    if stage:
        assert len(metadata()) == 194 and raw.count(metadata()) == 1
    if stage < 2:
        control = base/("base-"+label)/"ds5-bridge.uf2"
        if control.exists():
            assert control.read_bytes() == uf2, "Unexpected difference from same-day baseline"
            print("  PASS byte-identical to same-day pre-change build")
        if not stage:
            baseline = "76f51025a3020f1821d8e99c2731db051b9dfb6cfcfcec0292e73d6f2c6061f1"
            old = Path("build/standard/ds5-bridge.uf2")
            if old.exists() and sha256(old.read_bytes()).hexdigest()==baseline:
                archived = old.read_bytes()
                # Only the SDK build date may differ. Other embedded dates
                # (including the wireless firmware's) must match exactly.
                date = b"Dec 18 2026\x00"
                offset = archived.index(date)
                end = offset + len(date)
                assert re.fullmatch(rb"(Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec) [ 0-9]\d 20\d\d\x00",
                                    uf2[offset:end])
                assert uf2[:offset]+date+uf2[end:]==archived
                print("  PASS archived standard image matches except SDK date")
        print("  PASS target separation")
        return

    assert raw.count(bytes((18,1,0,2,255,71,208,64,9,18,14,0,2,1,1,2,3,1))) == 1
    assert raw.count(b"Pico 2 W GIP M2\0")==1 and raw.count(b"XGIP10\0\0")==1
    assert ("3c43774-gip-m2-"+label).encode() in raw
    assert not re.search(rb"[a-zA-Z]:/[^\0\n]*/lib/opus/",raw)
    ninja = (directory/"build.ninja").read_text(encoding="utf8")
    opts = [s for s in ninja.splitlines() if "SYS_CLOCK_KHZ" in s and "DEFINES" in s]
    must = ["-DSYS_CLOCK_KHZ=150000","-DCYW43_PIO_CLOCK_DIV_INT=2","-DENABLE_SERIAL=0","-DENABLE_WAKE_HID",
            "-DPICO_FLASH_ASSUME_CORE1_SAFE=0","-DDISABLE_SPEAKER_PROC=0","-DDS5_GIP_M2=1",f"-DDS5_GIP_STAGE={stage}"]
    assert opts and all(all(x in line for x in must) for line in opts)
    objects = list((directory/"CMakeFiles/ds5-bridge.dir/src/gip").glob("*.cpp.obj"))
    assert len(objects) >= 8
    for obj in objects:
        assert not re.search(r"operator new|operator delete| (malloc|calloc|realloc|free|sleep_ms|sleep_us|busy_wait_us|queue_add_blocking|queue_remove_blocking)\b",nm("-u",obj)), obj
    print(f"  PASS 194-byte metadata, XGIP10, {label}, 150 MHz, PIO div 2, no direct blocking or allocation imports")
    hot = """audio_loop core1_entry on_bt_data interrupt_loop mic_elastic_read mic_elastic_write
        l2cap_packet_handler bt_write WDL_Resampler::ResampleOut audiod_xfer_isr cyw43_arch_poll hci_run
        dcd_edpt_xfer tud_task_ext tud_hid_n_report tud_hid_n_ready tud_audio_n_read tud_audio_n_write
        usbd_edpt_xfer hidd_xfer_cb opus_encode_float opus_decode memcpy memset queue_try_add queue_try_remove
        m2::input profiles::frame profiles::current gip::encode_state gip::submit gip::rumble::position""".split()
    if stage>=3:
        hot += """profiles::MotionState::update profiles::Gesture::sample profiles::Input::apply
            profiles::remap profiles::stick profiles::process profiles::map_keys""".split()
    for name in hot:
        matches = [v for k,v in symbols.items() if k==name or k.startswith(name+"(")]
        assert matches and all(0x20000000<=v<0x20082000 for v in matches), (name,matches)
    span = symbols["__HeapLimit"]-symbols["__end__"]
    assert span>=96000 and symbols["__StackTop"]-symbols["__StackBottom"]==4096
    stack = (directory/"CMakeFiles/ds5-bridge.dir/src/bt.cpp.su").read_text(encoding="utf8")
    match = re.search(r"l2cap_packet_handler\(.*?\)\s+(\d+)\s+static",stack)
    assert match and int(match[1])<=256
    print(f"  PASS {len(hot)} SRAM paths, heap span {span} before allocations, core 0 stack 4096, L2CAP callback {match[1]} static bytes")


if __name__ == "__main__":
    for index, name in enumerate(("standard","m1","r4","m3","m4")):
        check(Path(sys.argv[1]),name,index)
    print("PASS image audit. Physical performance and device behavior require hardware.")
