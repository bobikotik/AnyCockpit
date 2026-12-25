"""Reads vJoy devices as HID devices, as games do, and prints changes.

python tools/vjoy_probe.py [seconds]
"""
import ctypes
import sys
import threading
import time
from ctypes import wintypes as w

AXES = {0x30: "X", 0x31: "Y", 0x32: "Z", 0x33: "RX", 0x34: "RY", 0x35: "RZ", 0x36: "SL0", 0x37: "SL1"}
user, kernel, hid = ctypes.windll.user32, ctypes.windll.kernel32, ctypes.windll.hid
kernel.CreateFileW.restype = w.HANDLE
kernel.CreateFileW.argtypes = [w.LPCWSTR, w.DWORD, w.DWORD, w.LPVOID, w.DWORD, w.DWORD, w.HANDLE]
kernel.ReadFile.argtypes = [w.HANDLE, w.LPVOID, w.DWORD, w.LPVOID, w.LPVOID]
hid.HidD_GetPreparsedData.argtypes = [w.HANDLE, w.LPVOID]
hid.HidP_GetCaps.argtypes = [w.LPVOID, w.LPVOID]
hid.HidP_GetUsageValue.argtypes = [ctypes.c_int, w.USHORT, w.USHORT, w.USHORT, w.LPVOID, w.LPVOID, w.LPVOID, w.ULONG]
hid.HidP_GetUsages.argtypes = [ctypes.c_int, w.USHORT, w.USHORT, w.LPVOID, w.LPVOID, w.LPVOID, w.LPVOID, w.ULONG]
OK = 0x00110000


class RawDevice(ctypes.Structure):
    _fields_ = [("handle", w.HANDLE), ("type", w.DWORD)]


def paths():
    n = w.UINT()
    user.GetRawInputDeviceList(None, ctypes.byref(n), ctypes.sizeof(RawDevice))
    devices = (RawDevice * n.value)()
    user.GetRawInputDeviceList(devices, ctypes.byref(n), ctypes.sizeof(RawDevice))
    for d in devices:
        info, size = (ctypes.c_uint32 * 8)(32), w.UINT(32)
        user.GetRawInputDeviceInfoW(w.HANDLE(d.handle), 0x2000000B, info, ctypes.byref(size))
        if d.type == 2 and (info[2], info[3]) == (0x1234, 0xBEAD):
            name, size = ctypes.create_unicode_buffer(512), w.UINT(512)
            user.GetRawInputDeviceInfoW(w.HANDLE(d.handle), 0x20000007, name, ctypes.byref(size))
            yield name.value


def watch(path, number, start):
    file = kernel.CreateFileW(path, 0x80000000, 3, None, 3, 0, None)
    data, caps = w.LPVOID(), (w.USHORT * 64)()
    if not hid.HidD_GetPreparsedData(file, ctypes.byref(data)):
        return print(f"vJoy {number}: cannot be opened")
    hid.HidP_GetCaps(data, caps)
    report, last = ctypes.create_string_buffer(caps[2]), None
    while kernel.ReadFile(file, report, caps[2], ctypes.byref(w.DWORD()), None):
        text = []
        for usage, name in AXES.items():
            value = w.ULONG()
            if hid.HidP_GetUsageValue(0, 1, 0, usage, ctypes.byref(value), data, report, caps[2]) == OK:
                text.append(f"{name} {round((value.value - 1) / 16383.5 - 1, 1) + 0.0:+.1f}")
        usages, count = (w.USHORT * 128)(), w.ULONG(128)
        hid.HidP_GetUsages(0, 9, 0, usages, ctypes.byref(count), data, report, caps[2])
        now = "  ".join(text) + f"  buttons {sorted(usages[:count.value])}"
        if now != last:
            print(f"{time.time() - start:5.2f}s vJoy {number}: {now}", flush=True)
            last = now


found = sorted(paths(), key=str.lower)
if not found:
    sys.exit("vJoy is not visible to Windows")
for i, p in enumerate(found):
    threading.Thread(target=watch, args=(p, i + 1, time.time()), daemon=True).start()
time.sleep(float(sys.argv[1]) if len(sys.argv) > 1 else 30)
