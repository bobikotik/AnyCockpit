"""Reads Xbox controllers through XInput, as a game does, and prints changes.

python tools/xbox_probe.py [seconds]
"""
import ctypes
import sys
import time


class State(ctypes.Structure):
    _fields_ = [("packet", ctypes.c_uint32), ("buttons", ctypes.c_uint16), ("lt", ctypes.c_uint8), ("rt", ctypes.c_uint8),
                ("lx", ctypes.c_int16), ("ly", ctypes.c_int16), ("rx", ctypes.c_int16), ("ry", ctypes.c_int16)]


xinput, last = ctypes.windll.xinput1_4, {}
start = time.time()
end = start + (float(sys.argv[1]) if len(sys.argv) > 1 else 30)
while time.time() < end:
    for i in range(4):
        s = State()
        now = None
        if xinput.XInputGetState(i, ctypes.byref(s)) == 0:
            now = tuple(round(v / 32767, 1) for v in (s.lx, s.ly, s.rx, s.ry)) + (round(s.lt / 255, 1), round(s.rt / 255, 1), s.buttons)
        if now != last.get(i):
            text = "disconnected" if now is None else "LX {:+.1f} LY {:+.1f} RX {:+.1f} RY {:+.1f} LT {:.1f} RT {:.1f} buttons {:04x}".format(*now)
            print(f"{time.time() - start:5.2f}s pad {i}: {text}", flush=True)
            last[i] = now
    time.sleep(0.01)
